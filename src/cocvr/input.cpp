// input.cpp - fase 5: controles Touch -> DirectInput8 do jogo.
// O jogo cria um IDirectInput8 por device: teclado (GetDeviceState, NONEXCLUSIVE|BACKGROUND) e mouse (EXCLUSIVE|FOREGROUND).
// Os hooks somam ao que o device real devolveu: teclas apertadas, botoes e deslocamento do mouse. Teclado/mouse reais continuam valendo.
// Acoes do jogo: tabela de teclas 0x79f0f0 (29 x 17 bytes: id, device 1=teclado/0=mouse, codigo, flags, mensagem). docs/01.
#define DIRECTINPUT_VERSION 0x0800
#include <windows.h>
#include <dinput.h>
#include <MinHook.h>
#include "input.h"
#include "vr.h"
#include "arms.h"
#include "wheel.h"
#include "melee.h"
#include "holdmath.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>

void Log(const char* fmt, ...);
bool PatchIat(const char* dll, const char* func, void* hook, void** orig);   // cocvr.cpp
bool CutsceneNow();

namespace input {
namespace {
const GUID kGuidKeyboard = {0x6F1D2B61, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const GUID kGuidMouse = {0x6F1D2B60, 0xD5A0, 0x11CF, {0xBF, 0xC7, 0x44, 0x45, 0x53, 0x54, 0x00, 0x00}};
const DWORD kBindTable = 0x79f0f0; const int kBindCount = 29, kBindStride = 17;

// ---- configuracao
enum TType { TNone, TBind, TKey, TMouse };
struct Target { TType t; int v; };
Target g_map[vr::BtnCount];
bool g_table = false; int g_dz = 30; int g_turnMode = 0; float g_turnSpeed = 120, g_snapDeg = 30, g_cpd = 5.0f, g_cursorSpeed = 900;
int g_vignette = 0, g_vigMove = 0; int g_calibOn = 1;

Target Parse(const char* s) {
    while (*s == ' ') ++s;
    if (!*s) return {TNone, 0};
    char c = (char)tolower(*s); int v = (int)strtol(s + 1, nullptr, c == 'k' ? 16 : 10);
    if (c == 'b') return {TBind, v}; if (c == 'k') return {TKey, v}; if (c == 'm') return {TMouse, v};
    return {TNone, 0};
}
float IniF(const char* ini, const char* k, float def) { char b[32]; GetPrivateProfileStringA("Controls", k, "", b, sizeof b, ini); return *b ? (float)atof(b) : def; }

// ---- tabela de teclas do jogo
struct Bind { int dev, code; };
bool LookupBind(int id, Bind* out) {
    if (!g_table) return false;
    __try {
        for (int i = 0; i < kBindCount; ++i) {
            const BYTE* e = (const BYTE*)(kBindTable + i * kBindStride);
            if (*(const int*)e != id) continue;
            out->dev = e[4]; out->code = *(const int*)(e + 5); return out->code != -1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return false;
}
void LogTable() {
    if (!g_table) return;
    char line[1200]; int o = 0;
    __try {
        for (int i = 0; i < kBindCount && o < 1150; ++i) {
            const BYTE* e = (const BYTE*)(kBindTable + i * kBindStride);
            o += snprintf(line + o, sizeof line - o, "%d:%s%02x>%03x ", *(const int*)e, e[4] ? "k" : "m", *(const int*)(e + 5) & 0xff, *(const unsigned short*)(e + 13));
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { o += snprintf(line + o, sizeof line - o, "(falha lendo)"); }
    Log("Controles: tabela de teclas do jogo (id:device codigo>mensagem): %s", line);
}

// ---- estado compartilhado (thread do jogo)
volatile bool g_gameplay = false;
// Menu com cursor ativo: o gerenciador de mouse dos menus 0x417e90 grava o byte 0x6c7ffc (cursor visivel) via 0x4016b0,
// mas so roda enquanto ha menu; no jogo o byte fica com o ultimo valor (1). Menu = 0x417e90 rodou ha pouco E ligou o cursor.
// Pausa/opcoes rodam com a camera do jogador ainda atualizando: sem isto o modo continuaria "gameplay".
typedef void(__fastcall* MouseMgr_t)(void*, void*); MouseMgr_t o_MouseMgr = nullptr;
double g_mmT = 0; bool g_mmCursor = false; unsigned g_mmCalls = 0;
void __fastcall H_MouseMgr(void* ecx, void* edx) {
    o_MouseMgr(ecx, edx);
    bool v = false; __try { v = *(volatile BYTE*)0x6c7ffc != 0; } __except (EXCEPTION_EXECUTE_HANDLER) {}
    ++g_mmCalls; g_mmCursor = v; g_mmT = (double)GetTickCount64() / 1000.0;
}
bool CursorVisible() {
    if (!o_MouseMgr) return false;
    bool v = g_mmCursor && (double)GetTickCount64() / 1000.0 - g_mmT < 0.15;

    return v;
}
// Cursor pelo controle (docs/01, "Cursor dos menus"): por quadro, 0x4b30f0 soma o mouse em device+0x240, limita em 0x4016d0 (cdecl, int* x, int* y),
// grava de volta (0x40c9f0) e passa o par a 0x417cd0. Trocar o par depois do original leva o ponto do raio a todos eles.
bool Gameplay();
typedef void(__cdecl* Clamp_t)(int*, int*); Clamp_t o_Clamp = nullptr;
int g_point = 1, g_pointAlpha = 60; volatile bool g_pointing = false;
void __cdecl H_Clamp(int* x, int* y) {
    o_Clamp(x, y);
    static bool was = false; static float su = 0, sv = 0; static unsigned n = 0;
    bool on = false;
    if (g_point && vr::Active() && !Gameplay()) {
        float u, v; int pw = 0, ph = 0; const int pref = arms::LeftHanded() ? 0 : 1;
        if (vr::PanelPoint(pref, &u, &v, &pw, &ph) || vr::PanelPoint(1 - pref, &u, &v, &pw, &ph)) {
            int vx = 0, vy = 0, vw = 0, vh = 0;
            __try { DWORD d = *(volatile DWORD*)0x6c7ff0; if (d) { vx = *(int*)(d + 0x890); vy = *(int*)(d + 0x894); vw = *(int*)(d + 0x898); vh = *(int*)(d + 0x89c); } } __except (EXCEPTION_EXECUTE_HANDLER) {}
            if (vw > 0 && vh > 0) {
                const float a = g_pointAlpha / 100.0f;
                if (!was) { su = u; sv = v; } else { su += (u - su) * a; sv += (v - sv) * a; }
                // o cursor do jogo esta em pixels do backbuffer, limitado ao viewport; a imagem do painel e o backbuffer inteiro
                int px = pw > 0 ? (int)(su * (pw - 1) + 0.5f) : vx + (int)(su * (vw - 1) + 0.5f), py = ph > 0 ? (int)(sv * (ph - 1) + 0.5f) : vy + (int)(sv * (vh - 1) + 0.5f);
                px = px < vx ? vx : px > vx + vw ? vx + vw : px; py = py < vy ? vy : py > vy + vh ? vy + vh : py;
                *x = px; *y = py; *(volatile int*)0x6c8004 = px; *(volatile int*)0x6c8008 = py;
                on = true;
                if (!was || (++n % 600) == 0) { static int l = 0; if (l++ < 80) Log("Cursor: raio do controle u=%.3f v=%.3f -> pixel %d,%d (imagem %dx%d, viewport %d,%d %dx%d)", u, v, px, py, pw, ph, vx, vy, vw, vh); }
            }
        }
    }
    was = on; g_pointing = on;
}
// Modo do analogico direito: menu (cursor) ou jogo (giro + pular/agachar). O cursor do jogo pisca por 1-2 frames durante o jogo
// (avisos/telas 2D): o modo so troca depois de 0,15 s estavel.
double NowS() { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return (double)t.QuadPart / f.QuadPart; }
bool Gameplay() {
    bool raw = g_gameplay && !CursorVisible();
    static bool st = false; static double since = 0; double t = NowS();
    if (raw == st) since = t;
    else if (t - since >= 0.15) { st = raw; since = t; static int l = 0; if (l++ < 60) Log("Controles: analogico direito em modo %s", st ? "JOGO" : "MENU (cursor)"); }
    return st;
}
LARGE_INTEGER g_qpf;
double Now() { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (double)t.QuadPart / g_qpf.QuadPart; }

// Menu: toque curto = Esc, segurar 0,8 s = recentrar
double g_menuT0 = 0; bool g_menuDown = false, g_menuFired = false; unsigned g_menuPresses = 0, g_escCount = 0, g_useCount = 0;
// Giro: modo degraus (rearma quando o analogico volta ao centro)
bool g_snapArmed = true; int g_snapPending = 0;     // contagens pendentes do proximo degrau
// Analogico direito na vertical: cima/baixo disparam uma acao (padrao pular/agachar) uma vez por movimento; rearma no centro
Target g_stickUp, g_stickDown; bool g_vertArmed = true; unsigned g_upCount = 0, g_downCount = 0;
float g_turnRate = 0;                               // graus/s do giro suave neste momento (para a vinheta)
// Pulsos (roda de armas, toque e segurar): cada destino fica apertado por 120 ms, para todos os caminhos de leitura verem
struct Pulse { Target tg; double t; };
Pulse g_pulse[8] = {}; unsigned g_pulseN = 0;
void AddPulse(const Target& tg, double t) { if (tg.t != TNone) g_pulse[g_pulseN++ % 8] = {tg, t}; }
// Fase 9b: botao com acao de segurar (<botao>_Hold). No jogo o toque dispara ao soltar e o segurar uma vez, aos HoldMs.
Target g_hold[vr::BtnCount]; double g_holdS = 1.5;
holdmath::State g_hs[vr::BtnCount]; bool g_holdOwned[vr::BtnCount]; unsigned g_holdSeen[vr::BtnCount]; bool g_holdInit = false;
void TickHold(const vr::Pad& p, bool playing, double t) {
    for (int i = 0; i < vr::BtnCount; ++i) {
        if (g_hold[i].t == TNone) continue;
        const bool pressed = g_holdInit && p.presses[i] != g_holdSeen[i]; g_holdSeen[i] = p.presses[i];
        if (!p.focused) { g_hs[i].down = false; continue; }
        const bool held = p.btn[i];
        if (!g_hs[i].down && (held || pressed)) g_holdOwned[i] = playing;   // em cena/menu vale o destino normal ate soltar
        if (!g_holdOwned[i]) { g_hs[i].down = held; g_hs[i].fired = true; continue; }
        const holdmath::Event e = holdmath::Step(g_hs[i], held, pressed, t, g_holdS);
        if (e == holdmath::None) continue;
        AddPulse(e == holdmath::Hold ? g_hold[i] : g_map[i], t);
        if (e == holdmath::Hold) vr::Haptic(i == vr::BtnX || i == vr::BtnY || i == vr::BtnLStick ? 0 : 1, 0.6f, 0.08f);
        static int l = 0; if (l++ < 40) Log("Controles: botao %d %s", i, e == holdmath::Hold ? "SEGURADO" : "toque");
    }
    g_holdInit = true;
}

const char* kBtnName[vr::BtnCount] = {"A", "B", "X", "Y", "Menu", "LStick", "RStick", "LTrig", "RTrig", "LGrip", "RGrip"};
void Tick(const vr::Pad& p) {
    double t = Now(); const bool gp = Gameplay();
    { static bool prev[vr::BtnCount]; static int logs = 0;
      for (int i = 0; i < vr::BtnCount; ++i) if (p.btn[i] != prev[i]) {
          prev[i] = p.btn[i];
          if (logs < 80) { ++logs; Bind b; const Target& tg = g_map[i]; char d[48] = "";
              if (tg.t == TBind && LookupBind(tg.v, &b)) snprintf(d, sizeof d, " (acao %d = %s %02x)", tg.v, b.dev ? "tecla" : "mouse", b.code & 0xff);
              Log("Controles: %s %s%s [%s]", kBtnName[i], p.btn[i] ? "apertou" : "soltou", d, gp ? "gameplay" : "menu"); }
      } }
    { int acts[2]; const int n = wheel::Update(p, gp && !CutsceneNow(), t, acts); for (int i = 0; i < n; ++i) AddPulse({TBind, acts[i]}, t); }
    TickHold(p, gp && !CutsceneNow(), t);
    bool m = p.btn[vr::BtnMenu];
    if (m && !g_menuDown) { g_menuDown = true; g_menuT0 = t; g_menuFired = false; }
    if (m && !g_menuFired && t - g_menuT0 >= 0.8) { g_menuFired = true; vr::Recenter(); Log("Controles: recentrar (menu segurado)"); }
    if (!m && g_menuDown) { g_menuDown = false; if (!g_menuFired) ++g_escCount; }
    else if (!m && p.presses[vr::BtnMenu] != g_menuPresses && !g_menuDown) ++g_escCount;   // toque mais curto que um frame do headset
    g_menuPresses = p.presses[vr::BtnMenu];
    // giro
    float dz = g_dz / 100.0f; g_turnRate = 0;
    bool vertical = std::fabs(p.ry) > std::fabs(p.rx);   // analogico mais na vertical: nao gira
    if (gp && p.focused) {
        if (std::fabs(p.ry) < dz && std::fabs(p.rx) < dz) g_vertArmed = true;
        else if (g_vertArmed && vertical && std::fabs(p.ry) > 0.7f) {
            g_vertArmed = false; if (p.ry > 0) ++g_upCount; else ++g_downCount;
            static int l = 0; if (l++ < 40) Log("Controles: analogico direito para %s", p.ry > 0 ? "cima" : "baixo");
        }
        if (vertical && std::fabs(p.ry) > dz) {}       // sem giro enquanto o analogico estiver na vertical
        else if (g_turnMode == 1) {
            if (std::fabs(p.rx) < dz) g_snapArmed = true;
            else if (g_snapArmed && std::fabs(p.rx) > 0.7f) { g_snapArmed = false; g_snapPending += (int)std::lround((p.rx > 0 ? 1 : -1) * g_snapDeg * g_cpd); }
        } else if (std::fabs(p.rx) > dz) {
            float a = (std::fabs(p.rx) - dz) / (1 - dz); g_turnRate = (p.rx > 0 ? 1 : -1) * a * a * g_turnSpeed;
        }
    }
    float vig = 0;
    if (g_vignette > 0 && gp) {
        if (g_turnRate != 0) vig = std::fmin(1.0f, std::fabs(g_turnRate) / g_turnSpeed + 0.4f);
        if (g_vigMove && (std::fabs(p.lx) > dz || std::fabs(p.ly) > dz)) vig = std::fmax(vig, 0.6f);
        vig *= g_vignette / 100.0f;
    }
    vr::SetVignette(vig);
}

// Estado desejado de uma leitura
struct Want { BYTE keys[256]; bool mbtn[4]; float dx, dy; };
// Cada caminho de leitura (device x GetDeviceState/GetDeviceData) consome os toques e o tempo por conta propria.
struct Path { unsigned consumed[vr::BtnCount]; bool was[vr::BtnCount + 4], latchGp[vr::BtnCount + 4]; unsigned esc, up, down, use; double lastT; float fx, fy; BYTE sentKeys[256]; bool sentBtn[4]; bool init; };

void Apply(Want& w, const Target& tg, bool mouseDev) {
    if (tg.t == TBind && tg.v == 14 && melee::BlockFire()) return;                             // fase 12b: faca/pe de cabra atacam pelo gesto
    Target t = tg; Bind b;
    if (t.t == TBind) { if (!LookupBind(t.v, &b)) return; t = b.dev ? Target{TKey, b.code} : Target{TMouse, b.code >= 6 ? b.code - 6 : -1}; }
    if (t.t == TKey && !mouseDev && t.v > 0 && t.v < 256) w.keys[t.v] = 0x80;
    if (t.t == TMouse && mouseDev && t.v >= 0 && t.v < 4) w.mbtn[t.v] = true;
}
void Compute(Path& ps, bool mouseDev, bool turnHere, Want& w) {
    memset(&w, 0, sizeof w); const bool gp = Gameplay();
    double t = Now(); float dt = ps.lastT > 0 ? (float)std::fmin(0.1, t - ps.lastT) : 0; ps.lastT = t;
    vr::Pad p; if (!vr::Active() || !vr::GetPad(&p)) return;
    Tick(p);
    bool act[vr::BtnCount];
    for (int i = 0; i < vr::BtnCount; ++i) { act[i] = p.focused && (p.btn[i] || p.presses[i] != ps.consumed[i]); ps.consumed[i] = p.presses[i]; }
    bool esc = g_escCount != ps.esc; ps.esc = g_escCount;
    const unsigned upPrev = ps.up, downPrev = ps.down; ps.up = g_upCount; ps.down = g_downCount;
    const bool use = g_useCount != ps.use; ps.use = g_useCount;
    if (!p.focused) return;
    float dz = g_dz / 100.0f;
    if (esc && !mouseDev) { w.keys[DIK_ESCAPE] = 0x80; static int l = 0; if (l++ < 30) Log("Controles: Esc injetado [%s]", gp ? "jogo" : "menu"); }
    // Cada botao (e cada direcao do analogico esquerdo) guarda o modo do momento em que foi apertado ate ser solto:
    // o modo pode piscar no meio de um toque e trocar o destino geraria toque duplo.
    auto latch = [&](int i, bool on) { if (on && !ps.was[i]) ps.latchGp[i] = gp; ps.was[i] = on; return on; };
    const bool dir[4] = {p.ly > dz, p.ly < -dz, p.lx < -dz, p.lx > dz};
    static const BYTE arrows[4] = {DIK_UP, DIK_DOWN, DIK_LEFT, DIK_RIGHT};
    for (int d = 0; d < 4; ++d) {
        int i = vr::BtnCount + d;
        if (!latch(i, dir[d])) continue;
        if (ps.latchGp[i]) Apply(w, {TBind, d}, mouseDev);
        else if (!mouseDev && std::fabs(d < 2 ? p.ly : p.lx) > 0.5f) w.keys[arrows[d]] = 0x80;
    }
    for (int i = 0; i < vr::BtnCount; ++i) {
        if (i == vr::BtnMenu || !latch(i, act[i])) continue;
        if (i == wheel::Button() && wheel::Owns()) continue;                                       // aperto da roda de armas (pulsos abaixo)
        if (g_hold[i].t != TNone && g_holdOwned[i]) continue;                                      // toque/segurar (pulsos abaixo)
        if (!ps.latchGp[i] && i == vr::BtnA) { if (!mouseDev) w.keys[DIK_RETURN] = 0x80; }      // menus: A = Enter
        else if (!ps.latchGp[i] && i == vr::BtnB) { if (!mouseDev) w.keys[DIK_ESCAPE] = 0x80; } // menus: B = Esc
        else if (!ps.latchGp[i] && i == (arms::LeftHanded() ? vr::BtnLTrig : vr::BtnRTrig)) Apply(w, {TMouse, 0}, mouseDev);   // menus: gatilho da arma = clique, mesmo com "atirar" em outro botao
        else Apply(w, g_map[i], mouseDev);
    }
    if (gp) {
        if (use) Apply(w, {TBind, 4}, mouseDev);       // grip da mao num alvo (handuse.cpp)
        for (const Pulse& pl : g_pulse) if (pl.tg.t != TNone && t - pl.t < 0.12) Apply(w, pl.tg, mouseDev);
        if (g_upCount != upPrev) Apply(w, g_stickUp, mouseDev);
        if (g_downCount != downPrev) Apply(w, g_stickDown, mouseDev);
        if (mouseDev && turnHere) {
            ps.fx += g_turnRate * dt * g_cpd;
            if (g_snapPending) { ps.fx += (float)g_snapPending; g_snapPending = 0; }
            w.dx = std::trunc(ps.fx); ps.fx -= w.dx;
        }
    } else if (mouseDev && turnHere && !g_pointing) {
        auto curve = [&](float v) { float a = std::fabs(v); if (a < dz) return 0.0f; a = (a - dz) / (1 - dz); return (v > 0 ? 1 : -1) * a * a; };
        ps.fx += curve(p.rx) * g_cursorSpeed * dt; ps.fy -= curve(p.ry) * g_cursorSpeed * dt;
        w.dx = std::trunc(ps.fx); ps.fx -= w.dx; w.dy = std::trunc(ps.fy); ps.fy -= w.dy;
    }
}

// ---- devices
struct Dev { void* self; int kind; };   // kind 1 = teclado, 2 = mouse
Dev g_devs[8]; int g_nDev = 0;
int Kind(void* self) { for (int i = 0; i < g_nDev; ++i) if (g_devs[i].self == self) return g_devs[i].kind; return 0; }
Path g_path[2][2];                       // [teclado/mouse][state/data]
unsigned g_calls[2][2], g_fails[2][2], g_callsSec[2][2], g_lastCallsSec[2][2]; DWORD g_secT = 0;
int g_mouseRealDx = 0, g_injDx = 0;      // somas desde o ultimo OnHeading (calibracao)
bool TurnPath(int path) {                // o deslocamento vai so pelo caminho que o jogo mais usa para o mouse
    unsigned s = g_lastCallsSec[1][0], d = g_lastCallsSec[1][1];
    return path == 1 ? d > s : s >= d;
}
void SecondStats() {
    DWORD now = GetTickCount(); if (now - g_secT < 1000) return;
    static int reports = 0;
    if (g_secT && (reports < 8 || reports % 5 == 0) && ++reports) { Log("Controles: leituras/s teclado state=%u data=%u | mouse state=%u data=%u | falhas t=%u/%u m=%u/%u | menu-mouse %u/s cursor=%d byte=%d", g_callsSec[0][0], g_callsSec[0][1], g_callsSec[1][0], g_callsSec[1][1], g_fails[0][0], g_fails[0][1], g_fails[1][0], g_fails[1][1], g_mmCalls, (int)g_mmCursor, g_table ? (int)*(volatile BYTE*)0x6c7ffc : -1); }
    else if (g_secT) ++reports;
    memcpy(g_lastCallsSec, g_callsSec, sizeof g_callsSec); memset(g_callsSec, 0, sizeof g_callsSec); g_secT = now; g_mmCalls = 0;
}

typedef HRESULT(STDMETHODCALLTYPE* GDS_t)(void*, DWORD, void*);
typedef HRESULT(STDMETHODCALLTYPE* GDD_t)(void*, DWORD, DIDEVICEOBJECTDATA*, DWORD*, DWORD);
typedef HRESULT(STDMETHODCALLTYPE* CreateDev_t)(void*, REFGUID, void**, void*);
typedef HRESULT(WINAPI* DI8Create_t)(HINSTANCE, DWORD, REFIID, void**, void*);
GDS_t o_GDS[2]; void* g_gdsTarget[2]; GDD_t o_GDD[2]; void* g_gddTarget[2];
CreateDev_t o_CreateDev; DI8Create_t o_DI8Create;

HRESULT GDS(int slot, void* self, DWORD cb, void* data) {
    HRESULT hr = o_GDS[slot](self, cb, data);
    int k = Kind(self); if (!k || !data) return hr;
    int d = k - 1; ++g_calls[d][0]; ++g_callsSec[d][0]; SecondStats();
    if (FAILED(hr)) { ++g_fails[d][0]; if (d == 1) g_snapPending = 0; return hr; }
    if (d == 0 && g_calls[0][0] == 120) LogTable();
    Want w; Compute(g_path[d][0], d == 1, TurnPath(0), w);
    if (d == 0 && cb >= 256) { BYTE* kb = (BYTE*)data; for (int i = 0; i < 256; ++i) kb[i] |= w.keys[i]; }
    if (d == 1 && cb >= sizeof(DIMOUSESTATE)) {
        DIMOUSESTATE* m = (DIMOUSESTATE*)data; g_mouseRealDx += m->lX;
        m->lX += (LONG)w.dx; m->lY += (LONG)w.dy; g_injDx += (int)w.dx;
        for (int i = 0; i < 4; ++i) if (w.mbtn[i]) m->rgbButtons[i] = 0x80;
    }
    return hr;
}
HRESULT GDD(int slot, void* self, DWORD cbo, DIDEVICEOBJECTDATA* rg, DWORD* inout, DWORD fl) {
    DWORD cap = inout ? *inout : 0;
    HRESULT hr = o_GDD[slot](self, cbo, rg, inout, fl);
    int k = Kind(self); if (!k) return hr;
    int d = k - 1; ++g_calls[d][1]; ++g_callsSec[d][1]; SecondStats();
    if (FAILED(hr)) { ++g_fails[d][1]; if (d == 1) g_snapPending = 0; return hr; }
    if (!rg || !inout || (fl & DIGDD_PEEK) || cbo < sizeof(DIDEVICEOBJECTDATA_DX3)) return hr;
    Path& ps = g_path[d][1]; Want w; Compute(ps, d == 1, TurnPath(1), w);
    DWORD n = *inout; static DWORD seq = 0x7f000000;
    auto add = [&](DWORD ofs, DWORD val) {
        if (n >= cap) return;
        DIDEVICEOBJECTDATA* e = (DIDEVICEOBJECTDATA*)((BYTE*)rg + (size_t)n * cbo); memset(e, 0, cbo);
        e->dwOfs = ofs; e->dwData = val; e->dwTimeStamp = GetTickCount(); e->dwSequence = ++seq; ++n;
    };
    if (d == 0) {
        for (int i = 0; i < 256; ++i) if ((w.keys[i] & 0x80) != (ps.sentKeys[i] & 0x80)) { add(i, w.keys[i]); ps.sentKeys[i] = w.keys[i]; }
    } else {
        for (DWORD i = 0; i < n; ++i) { DIDEVICEOBJECTDATA* e = (DIDEVICEOBJECTDATA*)((BYTE*)rg + (size_t)i * cbo); if (e->dwOfs == DIMOFS_X) g_mouseRealDx += (int)e->dwData; }
        if (w.dx) { add(DIMOFS_X, (DWORD)(LONG)w.dx); g_injDx += (int)w.dx; }
        if (w.dy) add(DIMOFS_Y, (DWORD)(LONG)w.dy);
        for (int i = 0; i < 4; ++i) if (w.mbtn[i] != ps.sentBtn[i]) { add(DIMOFS_BUTTON0 + i, w.mbtn[i] ? 0x80 : 0); ps.sentBtn[i] = w.mbtn[i]; }
    }
    *inout = n;
    return hr;
}
HRESULT STDMETHODCALLTYPE H_GDS0(void* s, DWORD cb, void* d) { return GDS(0, s, cb, d); }
HRESULT STDMETHODCALLTYPE H_GDS1(void* s, DWORD cb, void* d) { return GDS(1, s, cb, d); }
HRESULT STDMETHODCALLTYPE H_GDD0(void* s, DWORD c, DIDEVICEOBJECTDATA* r, DWORD* io, DWORD f) { return GDD(0, s, c, r, io, f); }
HRESULT STDMETHODCALLTYPE H_GDD1(void* s, DWORD c, DIDEVICEOBJECTDATA* r, DWORD* io, DWORD f) { return GDD(1, s, c, r, io, f); }

void HookSlot(void* target, void** targets, void** origs, void* const* detours, const char* name) {
    for (int i = 0; i < 2; ++i) if (targets[i] == target) return;
    for (int i = 0; i < 2; ++i) {
        if (targets[i]) continue;
        MH_STATUS r = MH_CreateHook(target, detours[i], &origs[i]); if (r == MH_OK) r = MH_EnableHook(target);
        Log("Controles: hook %s[%d] %p -> %s", name, i, target, MH_StatusToString(r));
        if (r == MH_OK) targets[i] = target;
        return;
    }
}
HRESULT STDMETHODCALLTYPE H_CreateDev(void* di, REFGUID g, void** out, void* outer) {
    HRESULT hr = o_CreateDev(di, g, out, outer);
    if (SUCCEEDED(hr) && out && *out && g_nDev < 8) {
        int k = IsEqualGUID(g, kGuidKeyboard) ? 1 : IsEqualGUID(g, kGuidMouse) ? 2 : 0;
        Log("Controles: CreateDevice %s -> %p", k == 1 ? "teclado" : k == 2 ? "mouse" : "outro", *out);
        if (k) {
            g_devs[g_nDev++] = {*out, k};
            void** vt = *(void***)*out;
            static void* const gds[2] = {(void*)H_GDS0, (void*)H_GDS1}; static void* const gdd[2] = {(void*)H_GDD0, (void*)H_GDD1};
            HookSlot(vt[9], g_gdsTarget, (void**)o_GDS, gds, "GetDeviceState");
            HookSlot(vt[10], g_gddTarget, (void**)o_GDD, gdd, "GetDeviceData");
        }
    }
    return hr;
}
HRESULT WINAPI H_DI8Create(HINSTANCE h, DWORD v, REFIID r, void** out, void* outer) {
    HRESULT hr = o_DI8Create(h, v, r, out, outer);
    if (SUCCEEDED(hr) && out && *out && !o_CreateDev) {
        void* t = (*(void***)*out)[3];
        MH_STATUS s = MH_CreateHook(t, (void*)H_CreateDev, (void**)&o_CreateDev); if (s == MH_OK) s = MH_EnableHook(t);
        Log("Controles: hook IDirectInput8::CreateDevice -> %s", MH_StatusToString(s));
    }
    return hr;
}
}  // namespace

bool g_headHave = false;                 // OnHeading tem amostra anterior valida
bool MenuActive() { return !Gameplay(); }
void PulseUse() { ++g_useCount; }
void SetGameplay(bool on) {
    // frames soltos sem camera (carga de trecho, troca de estado) nao contam como menu: so depois de ~0,25 s seguidos
    static int offFrames = 0; offFrames = on ? 0 : offFrames + 1;
    if (!on && offFrames < 15) return;
    if (!on && g_gameplay) { g_mouseRealDx = g_injDx = 0; g_headHave = false; g_snapPending = 0; }   // cursor nos menus nao entra na calibracao
    static int logs = 0; if (on != g_gameplay && logs < 60) { ++logs; Log("Controles: modo %s", on ? "GAMEPLAY" : "menu/sem camera"); }
    g_gameplay = on;
}

void OnHeading(float rad) {
    static float last = 0; static double sumH = 0, sumX = 0; static int logs = 0; bool& have = g_headHave;
    int dx = g_mouseRealDx + g_injDx; g_mouseRealDx = g_injDx = 0;
    if (have && dx && std::abs(dx) < 3000) {
        float dh = rad - last; while (dh > 3.14159265f) dh -= 6.2831853f; while (dh < -3.14159265f) dh += 6.2831853f;
        sumH += std::fabs(dh) * 57.29578; sumX += std::abs(dx);
        if (sumX >= 400) {
            double cpd = sumX / std::fmax(sumH, 1e-3);
            if (logs < 20) { ++logs; Log("Controles: calibracao do giro: %.0f contagens em %.1f graus = %.2f contagens/grau (em uso %.2f)", sumX, sumH, cpd, g_cpd); }
            if (g_calibOn && cpd > 0.05 && cpd < 500) g_cpd = (float)(g_cpd * 0.5 + cpd * 0.5);
            sumH = sumX = 0;
        }
    }
    last = rad; have = true;
}

void Init(const char* ini, bool bindTable) {
    QueryPerformanceFrequency(&g_qpf);
    g_table = bindTable;
    if (!GetPrivateProfileIntA("Controls", "Enable", 1, ini)) { Log("Controles Touch desligados (Controls/Enable=0)"); return; }
    static const char* keys[vr::BtnCount] = {"A", "B", "X", "Y", "Menu", "LStick", "RStick", "LTrig", "RTrig", "LGrip", "RGrip"};
    static const char* defs[vr::BtnCount] = {"b4", "b17", "b16", "b19", "", "b24", "", "b18", "b14", "", "b12"};
    std::string desc;
    for (int i = 0; i < vr::BtnCount; ++i) {
        char b[64]; GetPrivateProfileStringA("Controls", keys[i], defs[i], b, sizeof b, ini);
        char* sc = strchr(b, ';'); if (sc) *sc = 0;
        g_map[i] = Parse(b);
        if (arms::Enabled() && i == vr::BtnRGrip && g_map[i].t == TBind && g_map[i].v == 12) { g_map[i] = {TNone, 0}; strcpy(b, "(mirar: sem uso com os bracos nos controles)"); }
        desc += std::string(keys[i]) + "=" + b + " ";
    }
    { char b[32]; GetPrivateProfileStringA("Controls", "WeaponWheel", "Y", b, sizeof b, ini); char* sc = strchr(b, ';'); if (sc) *sc = 0;
      std::string n = b; while (!n.empty() && n.back() == ' ') n.pop_back(); size_t f = n.find_first_not_of(' '); n = f == std::string::npos ? "" : n.substr(f);
      int wb = -1; for (int i = 0; i < vr::BtnCount; ++i) if (!_stricmp(n.c_str(), keys[i]) && i != vr::BtnMenu) wb = i;
      wheel::Init(wb, bindTable); desc += std::string("WeaponWheel=") + (wb >= 0 ? keys[wb] : "(desligada)") + " "; }
    // acao de segurar: so botoes digitais; o botao da roda ja usa o segurar
    for (int i : {(int)vr::BtnA, (int)vr::BtnB, (int)vr::BtnX, (int)vr::BtnY, (int)vr::BtnLStick, (int)vr::BtnRStick}) {
        char k[24], b[64]; snprintf(k, sizeof k, "%s_Hold", keys[i]); GetPrivateProfileStringA("Controls", k, "", b, sizeof b, ini);
        char* sc = strchr(b, ';'); if (sc) *sc = 0;
        const Target h = Parse(b);
        if (h.t == TNone || i == wheel::Button()) continue;
        g_hold[i] = h; desc += std::string(k) + "=" + b + " ";
    }
    { int ms = (int)GetPrivateProfileIntA("Controls", "HoldMs", 1500, ini); g_holdS = (ms < 300 ? 300 : ms > 5000 ? 5000 : ms) / 1000.0; }
    if (arms::LeftHanded()) { std::swap(g_map[vr::BtnLTrig], g_map[vr::BtnRTrig]); desc += "(Hand=L: gatilhos trocados) "; }
    g_dz = (int)GetPrivateProfileIntA("Controls", "Deadzone", 30, ini);
    g_turnMode = (int)GetPrivateProfileIntA("Controls", "TurnMode", 0, ini);
    g_turnSpeed = IniF(ini, "TurnSpeed", 120); g_snapDeg = IniF(ini, "SnapDeg", 30);
    g_cpd = IniF(ini, "TurnCountsPerDeg", 22.7f); g_calibOn = (int)GetPrivateProfileIntA("Controls", "TurnAutoCalib", 1, ini);
    g_cursorSpeed = IniF(ini, "CursorSpeed", 900);
    g_point = (int)GetPrivateProfileIntA("Controls", "PointCursor", 1, ini); g_pointAlpha = (int)GetPrivateProfileIntA("Controls", "PointSmooth", 60, ini);
    if (g_pointAlpha < 5) g_pointAlpha = 5; if (g_pointAlpha > 100) g_pointAlpha = 100;
    { char b[32]; GetPrivateProfileStringA("Controls", "RStickUp", "b10", b, sizeof b, ini); g_stickUp = Parse(b); desc += std::string("RStickUp=") + b + " ";
      GetPrivateProfileStringA("Controls", "RStickDown", "b9", b, sizeof b, ini); g_stickDown = Parse(b); desc += std::string("RStickDown=") + b + " "; }
    g_vignette = (int)GetPrivateProfileIntA("Controls", "Vignette", 0, ini); g_vigMove = (int)GetPrivateProfileIntA("Controls", "VignetteOnMove", 0, ini);
    static const BYTE kMM[] = {0xa1, 0x90, 0x88, 0x6c, 0x00, 0x83, 0xec, 0x08, 0x83, 0xf8, 0x01, 0x56, 0x73, 0x04, 0x33, 0xf6};
    if (bindTable) {
        MH_STATUS r = memcmp((void*)0x417e90, kMM, sizeof kMM) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)0x417e90, (void*)H_MouseMgr, (void**)&o_MouseMgr);
        if (r == MH_OK) r = MH_EnableHook((void*)0x417e90); else o_MouseMgr = nullptr;
        if (r != MH_OK) o_MouseMgr = nullptr;
        Log("Controles: hook gerenciador de mouse dos menus @0x417e90 -> %s", r == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(r));
    }
    if (bindTable && g_point) {
        static const BYTE kClamp[] = {0x8b, 0x0d, 0xf0, 0x7f, 0x6c, 0x00, 0x83, 0xec, 0x18, 0x85, 0xc9, 0x74, 0x4f};
        MH_STATUS r = memcmp((void*)0x4016d0, kClamp, sizeof kClamp) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)0x4016d0, (void*)H_Clamp, (void**)&o_Clamp);
        if (r == MH_OK) r = MH_EnableHook((void*)0x4016d0); else o_Clamp = nullptr;
        if (r != MH_OK) o_Clamp = nullptr;
        Log("Controles: hook limite do cursor @0x4016d0 (cursor pelo controle, PointCursor=%d PointSmooth=%d) -> %s", g_point, g_pointAlpha, r == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(r));
    }
    void* orig = nullptr;
    bool ok = PatchIat("dinput8.dll", "DirectInput8Create", (void*)H_DI8Create, &orig);
    o_DI8Create = (DI8Create_t)orig;
    Log("Controles: %s | %sDeadzone=%d TurnMode=%d TurnSpeed=%.0f SnapDeg=%.0f TurnCountsPerDeg=%.2f AutoCalib=%d Vignette=%d/%d tabela=%d",
        ok ? "IAT DirectInput8Create ok" : "IAT DirectInput8Create NAO encontrado", desc.c_str(), g_dz, g_turnMode, g_turnSpeed, g_snapDeg, g_cpd, g_calibOn, g_vignette, g_vigMove, (int)g_table);
}
}  // namespace input
