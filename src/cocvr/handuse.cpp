// handuse.cpp - fase 7d: interacao pela mao (decisoes: docs/04-decisoes.md, rodada 5; layout: docs/01, "Interacao e portas").
// O grip guarda o alvo e injeta um toque da acao "usar"; quando o jogo executa o "usar" (0x53dae0), a escolha pelo olhar (0x53d700)
// e trocada pelo alvo da mao. Som, chave, script, distancia do jogador e intervalo continuam sendo os do jogo.
#include <windows.h>
#include <MinHook.h>
#include "handuse.h"
#include "doorprobe.h"
#include "gamenodes.h"
#include "input.h"
#include "vr.h"

void Log(const char* fmt, ...);

namespace handuse {
namespace {
using namespace gn;
bool g_on = false, g_examine = false; float g_reach = 20, g_haptic = 0.6f;
const DWORD kExamine = 0x6907d8;                   // CoCDOBActionNode [hipotese: pontos de "examinar"]: ficam no botao A
const DWORD kPendMs = 500, kGapMs = 250;

struct Target { const BYTE *node, *door; float d; DWORD owner; };     // door = 0 se o ponto nao e de uma porta
struct Pending { bool on; Target t; int hand; DWORD t0; } g_pend{};
const BYTE* g_in[2] = {};                          // alvo (porta ou no) ao alcance de cada mao
unsigned g_press[2] = {}; bool g_havePress = false; DWORD g_lastFrame = 0;
bool g_accepted = false;                           // o ultimo alvo da mao foi aceito
bool g_override = false;                           // dentro do 0x53dae0 disparado pelo grip

const BYTE* Key(const Target& t) { return t.door ? t.door : t.node; }
float SegDist(const float* h, const float* a, const float* b) {
    float L2 = 0, t = 0, q[3]; for (int i = 0; i < 3; ++i) { L2 += (b[i] - a[i]) * (b[i] - a[i]); t += (h[i] - a[i]) * (b[i] - a[i]); }
    t = L2 > 1 ? t / L2 : 0; t = t < 0 ? 0 : t > 1 ? 1 : t; for (int i = 0; i < 3; ++i) q[i] = a[i] + t * (b[i] - a[i]);
    return Dist(h, q);
}
// Alvo mais proximo da mao. Porta de girar: distancia ate a linha entre os marcadores; o resto: ate o ponto. 'skipped' = o "examinar" mais perto.
bool Nearest(const float* h, Target& best, Target& skipped) {
    best = {}; skipped = {}; best.d = skipped.d = 1e9f;
    ForEachNode(kManager, [&](const BYTE* p, int) {
        float pos[3]; if (!LivePos(p, pos) || !(Dist(pos, h) < g_reach * 1.3f + 80)) return true;   // 80 > distancia entre os marcadores
        Node n; if (!ReadNode(p, n) || !n.on) return true;
        Target t{p, n.door, Dist(n.pos, h), n.owner}; Door d;
        if (n.door && ReadDoor(n.door, d) && d.kind == Swing && d.hasMark[0] && d.hasMark[1]) t.d = SegDist(h, d.mark[0], d.mark[1]);
        Target& o = n.owner == kExamine && !g_examine ? skipped : best; if (t.d < o.d) o = t;
        return true;
    });
    return best.node != nullptr;
}
int ListOf(const BYTE* node) { int r = -1; ForEachNode(kManager, [&](const BYTE* p, int s) { if (p == node) r = s; return r < 0; }); return r; }   // -1 = no destruido
bool Registered(const BYTE* node) { return ListOf(node) >= 0; }

void Grip(int h, const Target& t, bool in, const Target& skipped) {
    const char* who = h ? "direita" : "esquerda"; static int l = 0; const bool say = l++ < 300;
    if (!in) {
        if (say && t.node) Log("Mao: grip %s sem alvo; mais perto no %p dono=%x a %.1f", who, t.node, t.owner, t.d);
        if (say && skipped.node && skipped.d <= g_reach) Log("Mao: grip %s num ponto de examinar (no %p a %.1f): use o botao A", who, skipped.node, skipped.d);
        return;
    }
    g_pend = {true, t, h, GetTickCount()}; input::PulseUse();
    if (say) Log("Mao: grip %s -> no %p dono=%x porta=%p a %.1f", who, t.node, t.owner, t.door, t.d);
}

void Frame(const float hand[2][3], const bool ok[2], int gunHand, bool busy) {
    const DWORD now = GetTickCount(); const bool fresh = now - g_lastFrame > kGapMs; g_lastFrame = now;
    vr::Pad pad{}; bool grip[2] = {};
    if (vr::GetPad(&pad)) {
        const unsigned p[2] = {pad.presses[vr::BtnLGrip], pad.presses[vr::BtnRGrip]};
        for (int h = 0; h < 2; ++h) { grip[h] = g_havePress && !fresh && p[h] != g_press[h]; g_press[h] = p[h]; }   // apertos dados no painel nao contam
        g_havePress = true;
    }
    if (g_pend.on && now - g_pend.t0 > kPendMs) { g_pend.on = false; static int l = 0; if (l++ < 40) Log("Mao: pedido expirou (o jogo nao executou o usar em %lu ms)", kPendMs); }
    const bool menu = input::MenuActive();
    for (int h = 0; h < 2; ++h) {
        if (!ok[h] || h == gunHand || busy || menu) { g_in[h] = nullptr; continue; }
        Target t, skipped; Nearest(hand[h], t, skipped);
        const bool in = t.node && t.d <= (g_in[h] == Key(t) ? g_reach * 1.3f : g_reach);       // histerese
        if (in && g_in[h] != Key(t)) vr::Haptic(h, g_haptic * 0.5f, 0.03f);
        g_in[h] = in ? Key(t) : nullptr;
        if (grip[h]) Grip(h, t, in, skipped);
    }
}

// ---------------------------------------------------------------- hooks
typedef void*(__fastcall* Pick_t)(void*, void*, const float*, int, int, int, int);
typedef void(__fastcall* Act_t)(void*, void*, const float*, int);
Pick_t o_Pick = nullptr; Act_t o_Act = nullptr;

// O no guardado, se o jogo tambem o aceitaria; so o cone do olhar (0x53cd90) fica de fora. 'pos' = posicao do jogador usada pelo jogo.
// Porta: o lado mais perto do jogador, dos dois nos dela.
void* HandTarget(const float* pos, int sector) {
    const BYTE* cand[2] = {g_pend.t.node, nullptr};
    if (g_pend.t.door) {
        Door d; if (!Registered(cand[0]) || !ReadDoor(g_pend.t.door, d)) { Log("Mao: porta sumiu"); return nullptr; }
        float a = 1e9f, b = 1e9f, q[3]; const BYTE *x = d.action[0], *y = d.action[1];
        if (x && R<BYTE>(x, 4) && Registered(x) && LivePos(x, q)) a = Dist(q, pos); else x = nullptr;
        if (y && R<BYTE>(y, 4) && Registered(y) && LivePos(y, q)) b = Dist(q, pos); else y = nullptr;
        if (x || y) { cand[0] = a <= b ? x : y; cand[1] = a <= b ? y : x; }
    }
    for (const BYTE* c : cand) {
        if (!c || !Registered(c)) continue;
        BYTE* n = const_cast<BYTE*>(c); void** vt = *(void***)n;
        const float* p = ((float*(__fastcall*)(void*, void*))vt[4])(n, nullptr);              // +0x10: posicao (refaz o cache)
        const float dist = Dist(p, pos);
        ((void(__fastcall*)(void*, void*, float, int))vt[1])(n, nullptr, dist, 1);            // +0x04: recalcula a faixa, como em 0x53cd90
        const int band = *(int*)(n + 0x3c);
        const bool ready = ((char(__fastcall*)(void*, void*))0x53c450)(n, nullptr) != 0;      // ligado e fora do intervalo
        static int l = 0; if (l++ < 300) Log("Mao: usar no %p a %.0f do jogador, faixa=%d pronto=%d tipo=%d, %lu ms depois do grip | setor jogador=%d lista=%d extras=%d,%d livre=%d a4=%d", n, dist, band, ready,
            vt == (void**)0x695bf0 ? *(int*)(n + 0xd4) : -1, GetTickCount() - g_pend.t0, sector, ListOf(c), *(int*)(n + 0xc0), *(int*)(n + 0xc4), n[6], *(int*)(n + 0xa4));   // filtro por setor do jogo: nao aplicado, so log
        if (ready && (band == 1 || band == 2)) return n;
    }
    return nullptr;                                // recusado: o grip nunca age no alvo do olhar
}
void* SafeHandTarget(const float* pos, int sector) {
    __try { return HandTarget(pos, sector); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("Mao: excecao ao validar o alvo"); return nullptr; }
}
void* __fastcall H_Pick(void* self, void* edx, const float* pos, int sector, int itemMode, int item, int dbg) {
    void* r = o_Pick(self, edx, pos, sector, itemMode, item, dbg);       // sempre: refaz as listas por setor
    if (g_override && !(itemMode & 0xff)) r = SafeHandTarget(pos, sector), g_accepted = r != nullptr;
    doorprobe::OnPick(self, r, itemMode);
    return r;
}
bool StillLocked(const BYTE* door) { Door d; return door && ReadDoor(door, d) && d.locked == 1 && d.state == 0; }
void __fastcall H_Act(void* self, void* edx, const float* pos, int sector) {
    const Pending p = g_pend; g_accepted = false; g_override = g_on && p.on && GetTickCount() - p.t0 <= kPendMs;
    doorprobe::OnActBegin(); o_Act(self, edx, pos, sector); doorprobe::OnActEnd();
    if (!g_override) return;
    g_override = false; g_pend.on = false;
    if (g_accepted && StillLocked(p.t.door)) { vr::Haptic(p.hand, g_haptic, 0.18f); Log("Mao: porta %p trancada", p.t.door); }
}
const BYTE kPick[] = {0x83, 0xec, 0x24, 0x56, 0x8b, 0x74, 0x24, 0x30, 0x57, 0x8b, 0xf9, 0x3b, 0x77, 0x08, 0x0f, 0x8d};
const BYTE kAct[] = {0x8b, 0x44, 0x24, 0x08, 0x8b, 0x54, 0x24, 0x04, 0x6a, 0x00, 0x6a, 0x00, 0x6a, 0x00, 0x50, 0x52};
const BYTE kReady[] = {0x51, 0x56, 0x8b, 0xf1, 0x80, 0x7e, 0x04, 0x00};
}  // namespace

void Init(const char* ini, bool codeOk, bool vrOn) {
    g_on = vrOn && GetPrivateProfileIntA("HandUse", "Enable", 1, ini) != 0;
    g_reach = (float)GetPrivateProfileIntA("HandUse", "ReachCm", 20, ini);
    g_haptic = GetPrivateProfileIntA("HandUse", "HapticPct", 60, ini) / 100.0f;
    g_examine = GetPrivateProfileIntA("HandUse", "ExamineNodes", 0, ini) != 0;
    if (!g_on && !doorprobe::Enabled()) { Log("Interacao pela mao desligada"); return; }
    bool ok = codeOk && !memcmp((void*)0x53c450, kReady, sizeof kReady);
    struct { DWORD va; const BYTE* p; size_t n; void* h; void** o; const char* name; } s[] = {
        {0x53d700, kPick, sizeof kPick, (void*)H_Pick, (void**)&o_Pick, "escolha do alvo"},
        {0x53dae0, kAct, sizeof kAct, (void*)H_Act, (void**)&o_Act, "acao (usar)"},
    };
    for (auto& x : s) {
        if (!ok) break;
        MH_STATUS r = memcmp((void*)x.va, x.p, x.n) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)x.va, x.h, x.o);
        if (r == MH_OK) r = MH_EnableHook((void*)x.va);
        Log("Mao: hook %s @0x%x -> %s", x.name, x.va, r == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(r));
        ok = r == MH_OK;
    }
    if (!ok) g_on = false;
    Log("Interacao pela mao: %s ReachCm=%.0f HapticPct=%.0f ExamineNodes=%d", g_on ? "LIGADA" : "desligada", g_reach, g_haptic * 100, (int)g_examine);
}
bool Enabled() { return g_on; }
void Release() { g_pend.on = false; g_in[0] = g_in[1] = nullptr; }
void OnFrame(const float hand[2][3], const bool ok[2], int gunHand, bool busy) {
    if (!g_on) return;
    __try { Frame(hand, ok, gunHand, busy); } __except (EXCEPTION_EXECUTE_HANDLER) { static int e = 0; if (e++ < 5) Log("Mao: excecao em Frame"); }
}
}  // namespace handuse
