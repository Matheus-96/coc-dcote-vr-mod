// meleeprobe.cpp - fase 12a: sonda do corpo a corpo. SO LOG: nao grava nada no jogo.
// Enderecos: docs/01-alvo-e-engenharia-reversa.md, secao "Corpo a corpo". Perguntas (rodada 16 de docs/04):
//  - tempos do golpe atual (evento tipo 1 = golpe/tiro, 11 = som, 18 = golpe com a arma 13) e duracao do estado -> recarga padrao;
//  - o que o teste de acerto devolve (impactos por Fire: alvo, material, poder) -> "um acerto por alvo" e vibracao;
//  - o registro 13 (ranged_melee) aparece em algum estado de pistola/revolver? (coronhada);
//  - golpe numa tabua/porta: empurrao (0x512a50) ou SetBreakStage (0x511cb0)?
//  - som e ruido do golpe: dentro do Fire (a chamada direta da 12b os mantem) ou depois (0x553900 -> 0x542140(0xb), a 12b tem de refazer)?
#include <windows.h>
#include <MinHook.h>
#include "meleeprobe.h"
#include "arms.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <intrin.h>

void Log(const char* fmt, ...);

namespace meleeprobe {
namespace {
int g_maxLines = 4000;     // [MeleeProbe] MaxLines
int g_lines = 0;
bool Budget() {
    if (g_lines < g_maxLines) { ++g_lines; return true; }
    if (g_lines == g_maxLines) { ++g_lines; Log("Golpe: limite de %d linhas (MaxLines), sonda calada", g_maxLines); }
    return false;
}
template <class T> T R(const void* p, int off) { return *(const T*)((const BYTE*)p + off); }
int Weapon() { int i; bool s; return arms::CurrentWeapon(&i, &s) ? i : -1; }

// ---------------------------------------------------------------- estados dos bracos (0x552d90: gerenciador de eventos = estado + 0x40)
const BYTE* g_state = nullptr; float g_elapsed = 0, g_dur = 0;     // estado sendo atualizado agora (para o log do evento)
struct Seen { const BYTE* p; float last; bool dumped; }; Seen g_seen[96]; int g_nSeen = 0;
Seen& Find(const BYTE* p, bool* fresh) {
    for (int i = 0; i < (g_nSeen < 96 ? g_nSeen : 96); ++i) if (g_seen[i].p == p) { *fresh = false; return g_seen[i]; }
    Seen& s = g_seen[g_nSeen++ % 96]; s = {}; s.p = p; s.last = 1e9f; *fresh = true; return s;
}
void LogState(const BYTE* st, const BYTE* mgr, float elapsed, float dur, bool fresh) {
    if (!Budget()) return;
    const BYTE* ev = R<const BYTE*>(mgr, 0); const int n = R<WORD>(mgr, 4);
    char e[400]; int k = 0; e[0] = 0;
    for (int i = 0; i < n && i < 16 && k < (int)sizeof e - 40; ++i) { const BYTE* x = ev + i * 0x1c; k += snprintf(e + k, sizeof e - k, " [%.3f t%d %d %d]", R<float>(x, 0), R<int>(x, 4), R<int>(x, 8), R<int>(x, 0xc)); }
    Log("Golpe: ESTADO %p arma=%d dur=%.3f s +14=%d +18=%d laco=%d decorrido=%.3f eventos=%d:%s", st, Weapon(), dur, R<int>(st, 0x14), R<int>(st, 0x18), R<BYTE>(st, 0x38), elapsed, n, e);
    if (fresh && Budget()) {                                        // 1a vez: bruto, para achar o ID da animacao
        char b[400]; int m = 0; for (int i = 0; i < 0x60 && m < (int)sizeof b - 12; i += 4) m += snprintf(b + m, sizeof b - m, " %x", R<DWORD>(st, i));
        Log("Golpe:   bruto %p:%s", st, b);
    }
}
typedef void(__fastcall* Upd_t)(void*, void*, float, float);
Upd_t o_Upd = nullptr;
void BeforeUpd(BYTE* mgr, float t, float dur) {
    const BYTE* st = mgr - 0x40; const float el = t - R<float>(mgr, 8);
    bool fresh; Seen& s = Find(st, &fresh);
    if (el < s.last) LogState(st, mgr, el, dur, !s.dumped);         // (re)comecou
    s.dumped = true; s.last = el; g_state = st; g_elapsed = el; g_dur = dur;
}
void __fastcall H_Upd(void* mgr, void* edx, float t, float dur) {
    __try { BeforeUpd((BYTE*)mgr, t, dur); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    o_Upd(mgr, edx, t, dur);
    g_state = nullptr;
}

// ---------------------------------------------------------------- evento disparado (0x553c30)
typedef void(__fastcall* Exec_t)(void*, void*);
Exec_t o_Exec = nullptr;
int g_evType = 0;                                                    // tipo do evento em curso (1/18 = golpe ou tiro)
void LogEvent(const BYTE* ev) {
    if (!Budget()) return;
    const int t = R<int>(ev, 4);
    const char* what = t == 1 ? "GOLPE/TIRO" : t == 18 ? "GOLPE arma 13" : t == 11 ? "SOM" : t == 8 ? "arma 4e6ef0" : "";
    Log("Golpe: EVENTO t%d %s em %.3f s (+8=%d +c=%d volta %d) estado %p decorrido=%.3f/%.3f arma=%d", t, what, R<float>(ev, 0), R<int>(ev, 8), R<int>(ev, 0xc), R<int>(ev, 0x14),
        g_state, g_elapsed, g_dur, Weapon());
}
void __fastcall H_Exec(void* ev, void* edx) {
    int prev = g_evType;
    __try { g_evType = R<int>(ev, 4); LogEvent((const BYTE*)ev); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    o_Exec(ev, edx);
    g_evType = prev;
}

// ---------------------------------------------------------------- teste de acerto (0x4e6db0 CoCWeapons::Fire(idx, req))
typedef DWORD(__fastcall* Fire_t)(void*, void*, int, BYTE*);
Fire_t o_Fire = nullptr;
int g_fireIdx = -1, g_hits = 0;
bool g_player = false;                                               // Fire dentro de um evento dos bracos do jogador (o resto e NPC/script: so conta)
unsigned g_otherFires = 0, g_otherHits = 0;
void LogFire(int idx, const BYTE* req, bool after) {
    if (!g_player) { if (after) { ++g_otherFires; g_otherHits += g_hits; } return; }
    if (!Budget()) return;
    const float* p = (const float*)(req + 4); const float* d = (const float*)(req + 0x10);
    if (!after) { Log("Golpe: FIRE idx=%d (evento t%d) origem=(%.1f %.1f %.1f) dir=(%.3f %.3f %.3f) atacante=%p +24..2b=%02x %02x %02x %02x %02x %02x %02x %02x", idx, g_evType,
        p[0], p[1], p[2], d[0], d[1], d[2], R<void*>(req, 0x20), req[0x24], req[0x25], req[0x26], req[0x27], req[0x28], req[0x29], req[0x2a], req[0x2b]); return; }
    const BYTE* rec = R<const BYTE*>(req, 0x1c); char r[96] = "";
    if (rec) snprintf(r, sizeof r, " registro %p: poder=%.2f alc1c=%.0f alc20=%.0f dano=%.1f", rec, R<float>(rec, 0x18), R<float>(rec, 0x1c), R<float>(rec, 0x20), R<float>(rec, 0x28));
    Log("Golpe: FIRE idx=%d fim: %d impactos%s (fora do jogador desde o ultimo: %u Fire, %u impactos)", idx, g_hits, r, g_otherFires, g_otherHits);
    g_otherFires = g_otherHits = 0;
}
DWORD __fastcall H_Fire(void* self, void* edx, int idx, BYTE* req) {   // o valor volta ao chamador (0x499a4b o devolve adiante)
    const int pi = g_fireIdx, ph = g_hits; const bool pp = g_player; g_fireIdx = idx; g_hits = 0; g_player = g_evType != 0;
    __try { LogFire(idx, req, false); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    const DWORD r = o_Fire(self, edx, idx, req);
    __try { LogFire(idx, req, true); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    g_fireIdx = pi; g_hits = ph; g_player = pp;
    return r;
}

// ---------------------------------------------------------------- impacto (0x5ef700, thiscall(seg, alvo, float* poder), devolve float)
typedef float(__fastcall* Imp_t)(void*, void*, BYTE*, BYTE*, float*);
Imp_t o_Imp = nullptr;
void LogImp(const BYTE* seg, const BYTE* hit, float pin, float pout, float ret) {
    ++g_hits; if (!g_player || !Budget()) return;
    const BYTE* mat = R<const BYTE*>(hit, 0xd4); const float* hp = (const float*)(hit + 0x3c); const float* o = (const float*)(seg + 0xc);
    const float dx = hp[0] - o[0], dy = hp[1] - o[1], dz = hp[2] - o[2];
    Log("Golpe:   IMPACTO (fire idx=%d) alvo %p vt=%x +7c=%p material=%d pos=(%.1f %.1f %.1f) a %.1f da origem; poder %.3f -> %.3f, devolve %.3f", g_fireIdx, hit, R<DWORD>(hit, 0), R<void*>(hit, 0x7c),
        mat ? R<int>(mat, 4) : -1, hp[0], hp[1], hp[2], std::sqrt(dx * dx + dy * dy + dz * dz), pin, pout, ret);
}
float __fastcall H_Imp(void* self, void* edx, BYTE* seg, BYTE* hit, float* power) {
    float pin = 0; __try { pin = *power; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    const float r = o_Imp(self, edx, seg, hit, power);
    __try { LogImp(seg, hit, pin, *power, r); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}

// ---------------------------------------------------------------- empurrao de objeto fisico (0x512a50) e quebra de porta (0x511cb0)
typedef DWORD(__fastcall* Push_t)(void*, void*, const float*, const float*, float, float, int);
Push_t o_Push = nullptr;
DWORD __fastcall H_Push(void* self, void* edx, const float* pos, const float* dir, float force, float k, int flag) {   // devolve bool em al
    __try { if (g_player && Budget()) Log("Golpe:   EMPURRAO objeto %p vt=%x forca=%.1f k=%.2f flag=%d pos=(%.1f %.1f %.1f) (fire idx=%d)", self, R<DWORD>(self, 0), force, k, flag, pos[0], pos[1], pos[2], g_fireIdx); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return o_Push(self, edx, pos, dir, force, k, flag);
}
typedef DWORD(__fastcall* Brk_t)(void*, void*, int);
Brk_t o_Brk = nullptr;
DWORD __fastcall H_Brk(void* self, void* edx, int stage) {
    __try { if (Budget()) Log("Golpe: QUEBRA porta %p vt=%x estagio %d (+224=%d) (fire idx=%d, evento t%d)", self, R<DWORD>(self, 0), (short)stage, R<short>(self, 0x224), g_fireIdx, g_evType); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return o_Brk(self, edx, stage);
}

// ---------------------------------------------------------------- som (0x4362e0) e ruido para NPCs (0x542140 em 0x7ab628), so dentro de evento do jogador
typedef DWORD(__fastcall* Snd_t)(void*, void*, void*, const int*, int, float, int, int);
Snd_t o_Snd = nullptr;
DWORD __fastcall H_Snd(void* self, void* edx, void* out, const int* cue, int a, float vol, int rate, int flag) {
    if (g_evType) __try { if (Budget()) Log("Golpe:   SOM cue=%d (%d vol %.2f %d %d) de 0x%x, evento t%d fire idx=%d", cue ? *cue : -1, a, vol, rate, flag, (DWORD)(uintptr_t)_ReturnAddress(), g_evType, g_fireIdx); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    return o_Snd(self, edx, out, cue, a, vol, rate, flag);
}
typedef void(__fastcall* Noise_t)(void*, void*, int);
Noise_t o_Noise = nullptr;
void __fastcall H_Noise(void* self, void* edx, int n) {
    if (g_evType || n == 0xb) __try { const BYTE* o = (const BYTE*)self; if (Budget()) Log("Golpe:   RUIDO tipo %d valor %.0f (ligado=%d, nivel %.0f) de 0x%x, evento t%d fire idx=%d", n, R<float>(o, 0x38 + n * 4), o[0x24], R<float>(o, 0x30), (DWORD)(uintptr_t)_ReturnAddress(), g_evType, g_fireIdx); }
    __except (EXCEPTION_EXECUTE_HANDLER) {}
    o_Noise(self, edx, n);
}

const BYTE kUpd[] = {0x51, 0xf3, 0x0f, 0x10, 0x4c, 0x24, 0x08, 0x53, 0x56, 0x57, 0x8b, 0xf9};
const BYTE kExec[] = {0x8b, 0x41, 0x04, 0x83, 0xc0, 0xff, 0x83, 0xf8, 0x1a, 0xc6, 0x41, 0x10, 0x01};
const BYTE kFire[] = {0x8b, 0x44, 0x24, 0x04, 0x83, 0xf8, 0x18, 0x57, 0x8b, 0xf9, 0x7c, 0x1b};
const BYTE kImp[] = {0x83, 0xec, 0x24, 0x56, 0x57, 0x8b, 0x7c, 0x24, 0x34, 0x8b, 0xf1, 0x8b, 0xcf};
const BYTE kPush[] = {0xf3, 0x0f, 0x10, 0x4c, 0x24, 0x0c, 0xf3, 0x0f, 0x10, 0x05, 0x48, 0xc7, 0x62, 0x00};
const BYTE kSnd[] = {0x8b, 0x44, 0x24, 0x18, 0x8b, 0x54, 0x24, 0x14, 0x8b, 0x49, 0x08, 0x56};
const BYTE kNoise[] = {0x80, 0x79, 0x24, 0x00, 0x8b, 0x44, 0x24, 0x04, 0xf3, 0x0f, 0x10, 0x44};
const BYTE kBrk[] = {0x55, 0x8b, 0x6c, 0x24, 0x08, 0x56, 0x8b, 0xf1, 0x66, 0x3b, 0xae, 0x24, 0x02, 0x00, 0x00};
}  // namespace

void Init(const char* ini, bool codeOk) {
    if (!GetPrivateProfileIntA("MeleeProbe", "Enable", 0, ini)) return;
    g_maxLines = (int)GetPrivateProfileIntA("MeleeProbe", "MaxLines", 4000, ini);
    Log("Sonda do corpo a corpo (so log, fase 12a): MaxLines=%d", g_maxLines);
    if (!codeOk) { Log("Golpe: exe nao confere, desligada"); return; }
    struct { DWORD va; const BYTE* p; size_t n; void* h; void** o; const char* name; } s[] = {
        {0x552d90, kUpd, sizeof kUpd, (void*)H_Upd, (void**)&o_Upd, "eventos do estado"},
        {0x553c30, kExec, sizeof kExec, (void*)H_Exec, (void**)&o_Exec, "evento disparado"},
        {0x4e6db0, kFire, sizeof kFire, (void*)H_Fire, (void**)&o_Fire, "CoCWeapons::Fire"},
        {0x5ef700, kImp, sizeof kImp, (void*)H_Imp, (void**)&o_Imp, "impacto"},
        {0x512a50, kPush, sizeof kPush, (void*)H_Push, (void**)&o_Push, "empurrao"},
        {0x511cb0, kBrk, sizeof kBrk, (void*)H_Brk, (void**)&o_Brk, "SetBreakStage"},
        {0x4362e0, kSnd, sizeof kSnd, (void*)H_Snd, (void**)&o_Snd, "tocar som"},
        {0x542140, kNoise, sizeof kNoise, (void*)H_Noise, (void**)&o_Noise, "ruido do jogador"},
    };
    for (auto& x : s) {
        MH_STATUS r = memcmp((void*)x.va, x.p, x.n) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)x.va, x.h, x.o);
        if (r == MH_OK) r = MH_EnableHook((void*)x.va);
        Log("Golpe: hook %s @0x%x -> %s", x.name, x.va, r == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(r));
    }
}
}  // namespace meleeprobe
