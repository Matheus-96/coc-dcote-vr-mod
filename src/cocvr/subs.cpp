// subs.cpp - fase 11: legendas. Enderecos: docs/01, secao "Legendas". O jogo grava o texto em 0x4c4120 e define a transparencia em
// 0x4c42c0 (0 = cheia, 1 = invisivel; ao exibir e a cada quadro do fade). Legendas desligadas no jogo: nada disso e chamado.
#include <windows.h>
#include <MinHook.h>
#include <cstring>
#include "subs.h"
#include "vr.h"

void Log(const char* fmt, ...);

namespace subs {
namespace {
bool g_on = false;            // [Subtitles] Probe: log
bool g_show = false;          // painel 3D ligado (Enable, VR e hooks ok)
bool g_panel = true;          // frame no painel curvo (ou antes do 1o frame): nao mexe na original
char g_who[64] = "", g_text[1100] = "";
float g_fade = 1;             // ultimo valor pedido pelo jogo a 0x4c42c0
float g_life = 0;             // tempo de gameplay que resta, rede de seguranca se o fim nao chegar
DWORD g_tick = 0;
bool Hide() { return g_show && !g_panel && vr::Active() && vr::SubtitleOk(); }   // sem painel 3D, a original fica
void Publish() { if (g_show) vr::SetSubtitle(g_who, g_text, g_life > 0 ? 1.0f - g_fade : 0.0f); }
int g_lines = 0;
const int kMaxLines = 3000;                        // teto: um campo que mude a cada quadro nao enche o log
bool Budget() {
    if (g_lines < kMaxLines) { ++g_lines; return true; }
    if (g_lines == kMaxLines) { ++g_lines; Log("Legenda: limite de %d linhas, sonda calada", kMaxLines); }
    return false;
}
int Cut() { __try { return *(const int*)0x7aadf4; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }   // > 0 = cutscene
const BYTE* g_obj = nullptr;                       // CoCSubtitles (this), visto nos hooks
struct State { int prio; BYTE panel; float t4, t8, tc; } g_last = {};

bool Read(State& s) {
    if (!g_obj) return false;
    __try {
        s.prio = *(const int*)(g_obj + 0x994); s.panel = g_obj[0x998];
        s.t4 = *(const float*)(g_obj + 4); s.t8 = *(const float*)(g_obj + 8); s.tc = *(const float*)(g_obj + 0xc);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
// copia segura para o log (o ponteiro e do jogo)
void Copy(const char* src, char* dst, size_t n) {
    __try {
        if (!src) { strcpy_s(dst, n, "(nulo)"); return; }
        size_t i = 0; for (; i + 1 < n && src[i]; ++i) dst[i] = (unsigned char)src[i] < 32 ? '|' : src[i];
        dst[i] = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { strcpy_s(dst, n, "(ilegivel)"); }
}

typedef void(__fastcall* Say_t)(void*, void*, const char*, const char*, float, int, int, int, int);
typedef void(__fastcall* Show_t)(void*, void*, const char*, const char*, float, int);
typedef void(__fastcall* Set_t)(void*, void*, const char*, const char*);
typedef void(__fastcall* Fade_t)(void*, void*, float);
Say_t o_Say; Show_t o_Show; Set_t o_Set; Fade_t o_Fade;

void __fastcall H_Fade(void* self, void* edx, float t) {
    g_obj = (const BYTE*)self; g_fade = t; Publish();
    o_Fade(self, edx, Hide() ? 1.0f : t);
}

// entrada: flag == 0 -> vale a opcao de legendas do jogo; senao vale "force"
void __fastcall H_Say(void* self, void* edx, const char* text, const char* who, float dur, int kind, int b, int flag, int force) {
    char t[512], w[64]; Copy(text, t, sizeof t); Copy(who, w, sizeof w);
    if (g_on && Budget()) Log("Legenda/pedido: [%s] \"%s\" dur=%.2f tipo=%d,%d flag=%d,%d cutscene=%d", w, t, dur, kind, b, flag & 0xff, force & 0xff, Cut());
    o_Say(self, edx, text, who, dur, kind, b, flag, force);      // recusada ou desligada: nada muda
}
void __fastcall H_Show(void* self, void* edx, const char* text, const char* who, float dur, int prio) {
    g_obj = (const BYTE*)self;
    State a{}, b{}; Read(a);
    if (prio > a.prio) g_life = dur + 3.0f;                   // antes do original, que ja chama 0x4c4120 e 0x4c42c0
    o_Show(self, edx, text, who, dur, prio);
    Read(b); g_last = b;
    if (g_on && Budget()) Log("Legenda/exibir: dur=%.2f prio=%d (antes %d) %s | t=%.2f %.2f %.2f painel=%d", dur, prio, a.prio,
        prio > a.prio ? "ACEITA" : "recusada", b.t4, b.t8, b.tc, b.panel);
}
void __fastcall H_Set(void* self, void* edx, const char* text, const char* who) {
    g_obj = (const BYTE*)self;
    char t[512], w[64]; Copy(text, t, sizeof t); Copy(who, w, sizeof w);
    __try {
        if (!text) g_text[0] = 0;
        else { strncpy_s(g_text, text, _TRUNCATE); strncpy_s(g_who, who ? who : "", _TRUNCATE); }
    } __except (EXCEPTION_EXECUTE_HANDLER) { g_text[0] = 0; }
    Publish();
    if (g_on && Budget()) Log("Legenda/texto: [%s] \"%s\" (%u bytes)", w, t, text ? (unsigned)strnlen(t, sizeof t) : 0);
    o_Set(self, edx, text, who);
}

const BYTE kSay[] = {0x80, 0x7c, 0x24, 0x18, 0x00, 0x56, 0x8b, 0xf1, 0x74, 0x07, 0x80, 0x7c, 0x24, 0x20, 0x00, 0xeb};
const BYTE kShow[] = {0x56, 0x57, 0x8b, 0x7c, 0x24, 0x18, 0x8b, 0xf1, 0x3b, 0xbe, 0x94, 0x09, 0x00, 0x00, 0x0f, 0x8e};
const BYTE kFade[] = {0x83, 0xec, 0x08, 0xf3, 0x0f, 0x10, 0x05, 0xa8, 0x96, 0x62, 0x00, 0xf3, 0x0f, 0x5c, 0x44, 0x24};
const BYTE kSet[] = {0x55, 0x8b, 0x6c, 0x24, 0x08, 0x85, 0xed, 0x56, 0x8b, 0xf1, 0xc7, 0x86, 0x74, 0x05, 0x00, 0x00};
}  // namespace

void Init(const char* ini, bool codeOk, bool vrOn) {
    g_on = GetPrivateProfileIntA("Subtitles", "Probe", 0, ini) != 0;
    const bool want = vrOn && GetPrivateProfileIntA("Subtitles", "Enable", 1, ini) != 0;
    if (!g_on && !want) return;
    if (!codeOk) { Log("Legenda: exe nao confere, desligada"); g_on = false; return; }
    struct { DWORD va; const BYTE* p; size_t n; void* h; void** o; const char* name; } s[] = {
        {0x4c4960, kSay, sizeof kSay, (void*)H_Say, (void**)&o_Say, "pedido"},
        {0x4c44c0, kShow, sizeof kShow, (void*)H_Show, (void**)&o_Show, "exibir"},
        {0x4c4120, kSet, sizeof kSet, (void*)H_Set, (void**)&o_Set, "texto"},
        {0x4c42c0, kFade, sizeof kFade, (void*)H_Fade, (void**)&o_Fade, "fade"},
    };
    int ok = 0;
    for (auto& x : s) {
        MH_STATUS r = memcmp((void*)x.va, x.p, x.n) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)x.va, x.h, x.o);
        if (r == MH_OK) r = MH_EnableHook((void*)x.va);
        Log("Legenda: hook %s @0x%x -> %s", x.name, x.va, r == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(r));
        if (r == MH_OK) ++ok;
    }
    g_show = want && ok == 4;                   // sem todos os hooks a original nunca e escondida
}

void OnFrame(bool panel) {
    const DWORD now = GetTickCount(); const float dt = g_tick ? (now - g_tick) / 1000.0f : 0; g_tick = now;
    if (!panel && g_life > 0 && (g_life -= dt) <= 0) Publish();   // o relogio do jogo para no menu; este tambem
    if (panel != g_panel) {                                       // entrou/saiu de menu ou cutscene no meio de uma fala
        g_panel = panel;
        if (g_show && g_obj && g_fade < 1) __try { o_Fade((void*)g_obj, nullptr, Hide() ? 1.0f : g_fade); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
    // sonda: prioridade, painel ou tempo final mudaram fora dos hooks = a legenda saiu ou foi reiniciada
    State s{};
    if (!g_on || !Read(s)) return;
    if (s.prio != g_last.prio || s.panel != g_last.panel || s.tc != g_last.tc && Budget())
        Log("Legenda/estado: prio %d->%d painel %d->%d | t=%.2f %.2f %.2f", g_last.prio, s.prio, g_last.panel, s.panel, s.t4, s.t8, s.tc);
    g_last = s;
}
}  // namespace subs
