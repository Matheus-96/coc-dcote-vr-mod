// melee.cpp - fase 12b: corpo a corpo pelo movimento do controle. Decisoes: docs/04-decisoes.md, rodada 16; enderecos: docs/01, "Corpo a corpo".
// O golpe comeca quando a ponta da arma passa da velocidade minima (medida no espaco do OpenXR: girar pelo analogico nao conta). Enquanto
// a recarga corre e nada foi atingido, a cada atualizacao dos bracos o teste de acerto do jogo (CoCWeapons::Fire, 0x4e6db0) e chamado com
// segmentos nossos: a lamina agora e os caminhos da ponta e do meio desde a atualizacao anterior (a linha do jogo tem raio 0). O 1o impacto
// encerra o dano do golpe (o jogo nao diz qual alvo foi atingido). Som, ruido e vibracao como o jogo, refeitos aqui (a chamada direta os pula).
#include <windows.h>
#include <MinHook.h>
#include "melee.h"
#include "input.h"
#include "wheel.h"
#include "vr.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

void Log(const char* fmt, ...);

namespace melee {
namespace {
struct V3 { float x, y, z; };
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float Len(V3 a) { return std::sqrt(Dot(a, a)); }
V3 QRot(const float q[4], V3 v) { V3 u{q[0], q[1], q[2]}, t = Cross(u, v) * 2; return v + t * q[3] + Cross(u, t); }
V3 QRotInv(const float q[4], V3 v) { const float c[4] = {-q[0], -q[1], -q[2], q[3]}; return QRot(c, v); }

// ---------------------------------------------------------------- configuracao
enum Kind { Knife, Crowbar, Gun, KindCount };
struct Cfg {
    const char* name; int idx; int swingCue; float cool, minSpeed; V3 base, tip; bool noise300;   // base/ponta: cm no espaco do controle (aim: x dir., y cima, z tras)
} g_cfg[KindCount] = {
    {"Knife", 4, 51, 0.67f, 4.0f, {0, 0, 0}, {0, 18, -6}, false},
    {"Crowbar", 3, 24, 1.17f, 4.0f, {0, -12, 2}, {0, 45, -8}, true},
    {"Gun", 13, 67, 1.0f, 5.0f, {0, -10, 6}, {0, -2, -18}, false},
};
bool g_on = false, g_gesture = true;
int g_calibKey = VK_INSERT; float g_hapticAmp = 0.8f, g_hapticSec = 0.08f; int g_maxLines = 400;
char g_ini[MAX_PATH] = "";
int g_lines = 0;
bool Budget() { if (g_lines < g_maxLines) { ++g_lines; return true; } if (g_lines == g_maxLines) { ++g_lines; Log("Golpe: limite de %d linhas (MaxLines), log calado", g_maxLines); } return false; }

int KindOf(int node) { switch (node) { case 69: return Knife; case 56: return Crowbar; case 50: case 51: return Gun; default: return -1; } }   // 50 revolver, 51 pistola

V3 ReadV3(const char* key, V3 def) {
    char b[64]; GetPrivateProfileStringA("Melee", key, "", b, sizeof b, g_ini); V3 v = def;
    if (*b && sscanf_s(b, "%f,%f,%f", &v.x, &v.y, &v.z) != 3) v = def;
    return v;
}
float ReadF(const char* key, float def) { char b[32]; GetPrivateProfileStringA("Melee", key, "", b, sizeof b, g_ini); return *b ? (float)atof(b) : def; }

// ---------------------------------------------------------------- jogo
typedef void*(__cdecl* Get_t)();
typedef void(__fastcall* Ctor_t)(void*, void*);
typedef DWORD(__fastcall* WFire_t)(void*, void*, int, BYTE*);
typedef void(__fastcall* Noise_t)(void*, void*, int);
typedef DWORD(__fastcall* Snd_t)(void*, void*, void*, const int*, int, float, int, int);
typedef float(__fastcall* Imp_t)(void*, void*, BYTE*, BYTE*, float*);
Imp_t o_Imp = nullptr;
bool g_in = false; int g_count = 0, g_mat = -1; float g_dist = 0;
float __fastcall H_Imp(void* self, void* edx, BYTE* seg, BYTE* hit, float* power) {
    const float r = o_Imp(self, edx, seg, hit, power);
    if (g_in) __try { if (!g_count++) { const BYTE* m = *(const BYTE**)(hit + 0xd4); g_mat = m ? *(const int*)(m + 4) : -1; g_dist = r; } } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}
// Teste de acerto do jogo num segmento a->b (Req com +0x24 = 0: origem +4, direcao +0x10, alcance = registro +0x1c, trocado so durante a chamada).
bool Cast(int idx, V3 a, V3 b) {
    const float len = Len(b - a); if (len < 0.5f) return false;
    BYTE req[0x40] = {}; ((Ctor_t)0x4e7300)(req, nullptr);
    *(V3*)(req + 4) = a; *(V3*)(req + 0x10) = (b - a) * (1 / len);
    *(BYTE**)(req + 0x20) = (BYTE*)0x8aae58 + 0x1cc * *(int*)0x8b09c8;   // atacante = jogador (como 0x553900)
    req[0x24] = 0; req[0x26] = 0;
    void* w = ((Get_t)0x4e72d0)(); if (!w) return false;
    BYTE* recs = *(BYTE**)((BYTE*)w + 4); if (!recs) return false;
    float* range = (float*)(recs + idx * 0xac + 0x1c); const float old = *range; *range = len;
    g_count = 0; g_mat = -1; g_in = true;
    __try { ((WFire_t)0x4e6db0)(w, nullptr, idx, req); } __except (EXCEPTION_EXECUTE_HANDLER) { static int e = 0; if (e++ < 5) Log("Golpe: excecao no teste de acerto"); }
    g_in = false; *range = old;
    return g_count > 0;
}
void Noise(int n) { void* o = ((Get_t)0x5421b0)(); if (o) ((Noise_t)0x542140)(o, nullptr, n); }
void Sound(int cue) { void* m = ((Get_t)0x4d70d0)(); if (!m) return; DWORD out[2] = {}; ((Snd_t)0x4362e0)(m, nullptr, out, &cue, 4, 1.0f, 44100, 1); }

// ---------------------------------------------------------------- golpe
arms::Frame g_f{}; ULONGLONG g_fT = 0;
V3 Xr(const arms::Frame& f, V3 v) {                                   // mesma conta de arms.cpp / XrToGame
    const float c = std::cos(-f.refYaw), s = std::sin(-f.refYaw), x = v.x * c + v.z * s, z = -v.x * s + v.z * c;
    return V3{f.right[0], f.right[1], f.right[2]} * x + V3{f.fwd[0], f.fwd[1], f.fwd[2]} * -z + V3{f.up[0], f.up[1], f.up[2]} * v.y;
}
V3 ToGame(const arms::Frame& f, V3 p) { return V3{f.pos[0], f.pos[1], f.pos[2]} + Xr(f, p - V3{f.refPos[0], f.refPos[1], f.refPos[2]}) * f.scale; }
V3 CtlPoint(const vr::HandPose& h, V3 cm) { return V3{h.p[0], h.p[1], h.p[2]} + QRot(h.aimQ, cm * 0.01f); }   // OpenXR, metros

struct State { int kind = -1; bool have = false; V3 tipX{}, base{}, tip{}; double tPrev = 0, coolEnd = 0; int above = 0; bool active = false, hit = false; double t0 = 0; int casts = 0; float peak = 0; } g_s;
double Now() { LARGE_INTEGER c, f; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&f); return (double)c.QuadPart / f.QuadPart; }

void EndSwing(double now) {
    if (!g_s.active) return; g_s.active = false;
    if (Budget()) Log("Golpe: fim (%s) %s, %d testes, pico %.1f m/s, %.0f ms", g_cfg[g_s.kind].name, g_s.hit ? "ACERTOU" : "sem acerto", g_s.casts, g_s.peak, (now - g_s.t0) * 1000);
}
void Calibrate(int gun, const vr::Stereo& st, int kind) {
    static bool down = false, mode = false, grip = false, trig = false;
    const bool k = g_calibKey && (GetAsyncKeyState(g_calibKey) & 0x8000); if (k && !down) { mode = !mode; Log("Golpe: calibracao %s", mode ? "LIGADA: encoste o controle livre na PONTA da arma e aperte o grip (gatilho = CABO)" : "desligada"); } down = k;
    if (!mode || kind < 0) return;
    const vr::HandPose &g = st.hand[gun], &o = st.hand[1 - gun]; if (!g.valid || !o.valid) return;
    const bool gr = o.squeeze > (grip ? 0.4f : 0.7f), tr = o.trigger > (trig ? 0.4f : 0.7f);
    if ((gr && !grip) || (tr && !trig)) {
        const V3 v = QRotInv(g.aimQ, V3{o.p[0] - g.p[0], o.p[1] - g.p[1], o.p[2] - g.p[2]}) * 100;
        Cfg& c = g_cfg[kind]; (gr && !grip ? c.tip : c.base) = v;
        char key[24], val[64]; snprintf(key, sizeof key, "%s%s", c.name, gr && !grip ? "Tip" : "Base"); snprintf(val, sizeof val, "%.1f,%.1f,%.1f", v.x, v.y, v.z);
        const BOOL ok = WritePrivateProfileStringA("Melee", key, val, g_ini); Log("Golpe: calibracao %s=%s %s", key, val, ok ? "gravada no ini" : "NAO gravada");
        vr::Haptic(1 - gun, 0.5f, 0.05f);
    }
    grip = gr; trig = tr;
}
void Tick() {
    const double now = Now();
    const int gun = arms::GunHand(), kind = gun >= 0 ? KindOf(arms::WeaponId()) : -1;
    const bool fresh = GetTickCount64() - g_fT < 200, menu = input::MenuActive(), wb = wheel::Busy(), adj = arms::Adjusting();
    const bool live = g_gesture && kind >= 0 && fresh && !menu && !wb && !adj;
    { static int last = -1; const int why = !g_gesture ? 1 : kind < 0 ? 2 : !fresh ? 3 : menu ? 4 : wb ? 5 : adj ? 6 : 0;   // so log: por que o gesto esta parado
      if (why != last && (why != 2 || last > 0) && Budget()) { static const char* n[] = {"ATIVO", "Gesture=0", "sem faca/pe de cabra/pistola/revolver na mao", "sem quadro recente", "menu", "roda", "ajuste F7"};
          Log("Golpe: gesto %s (arma ID %d, mao %d)", n[why], arms::WeaponId(), gun); }
      last = why; }
    if (!live || kind != g_s.kind) { EndSwing(now); g_s.have = false; g_s.kind = kind; if (!live) return; }
    arms::Frame f = g_f; if (!vr::GetStereo(&f.st)) return;
    Calibrate(gun, f.st, kind);
    const vr::HandPose& h = f.st.hand[gun]; if (!h.valid) { g_s.have = false; return; }
    const Cfg& c = g_cfg[kind];
    const V3 tipX = CtlPoint(h, c.tip), base = ToGame(f, CtlPoint(h, c.base)), tip = ToGame(f, tipX);
    const bool had = g_s.have; const V3 pTipX = g_s.tipX, pBase = g_s.base, pTip = g_s.tip; const double dt = now - g_s.tPrev;
    g_s.have = true; g_s.tipX = tipX; g_s.base = base; g_s.tip = tip; g_s.tPrev = now;
    if (!had || dt <= 1e-4 || dt > 0.1) return;
    const float speed = Len(tipX - pTipX) / (float)dt;                     // m/s no espaco do OpenXR
    if (g_s.active && now >= g_s.coolEnd) EndSwing(now);
    g_s.above = speed >= c.minSpeed ? g_s.above + 1 : 0;                  // 2 leituras seguidas: um salto do rastreio nao dispara
    if (!g_s.active && g_s.above >= 2 && now >= g_s.coolEnd) {
        g_s.active = true; g_s.hit = false; g_s.t0 = now; g_s.coolEnd = now + c.cool; g_s.casts = 0; g_s.peak = speed;
        __try {
            if (kind != Gun) Sound(c.swingCue);                                // arma de fogo: som so no acerto
            Noise(12); if (c.noise300) Noise(11);                              // como o jogo: evento t15 (100) e, no pe de cabra, 300 depois do golpe
        } __except (EXCEPTION_EXECUTE_HANDLER) { static int e = 0; if (e++ < 5) Log("Golpe: excecao no som/ruido"); }
        if (Budget()) {
            float ax[9], np[3]; char a[160] = "";
            const V3 d = tip - base; const float L = Len(d);
            if (L > 0.1f && arms::WeaponAxes(ax, np)) { const V3 u = d * (1 / L), o = base - V3{np[0], np[1], np[2]};
                snprintf(a, sizeof a, " | lamina %.0f u, cos com X/Y/Z do no da arma %.2f %.2f %.2f, cabo-no (%.0f %.0f %.0f)", L, Dot(u, {ax[0], ax[1], ax[2]}), Dot(u, {ax[3], ax[4], ax[5]}), Dot(u, {ax[6], ax[7], ax[8]}), Dot(o, {ax[0], ax[1], ax[2]}), Dot(o, {ax[3], ax[4], ax[5]}), Dot(o, {ax[6], ax[7], ax[8]})); }
            Log("Golpe: INICIO %s a %.1f m/s (recarga %.2f s)%s", c.name, speed, c.cool, a);
        }
    }
    if (!g_s.active || g_s.hit) return;
    if (speed > g_s.peak) g_s.peak = speed;
    if (speed < c.minSpeed * 0.5f) return;                                 // desacelerou: nao corta, mas espera voltar a ganhar velocidade
    const V3 mid = (base + tip) * 0.5f, pMid = (pBase + pTip) * 0.5f;
    const V3 seg[3][2] = {{base, tip}, {pTip, tip}, {pMid, mid}};
    static const char* segName[3] = {"lamina", "ponta", "meio"};
    for (int i = 0; i < 3 && !g_s.hit; ++i) {
        ++g_s.casts;
        if (!Cast(c.idx, seg[i][0], seg[i][1])) continue;
        g_s.hit = true;
        vr::Haptic(gun, g_hapticAmp, g_hapticSec);
        if (kind == Gun) __try { Sound(c.swingCue); } __except (EXCEPTION_EXECUTE_HANDLER) {}
        if (Budget()) Log("Golpe: ACERTO %s pela %s a %.1f u, material %d (16 = NPC), %d impactos, %.1f m/s, %.0f ms depois do inicio", c.name, segName[i], g_dist, g_mat, g_count, speed, (now - g_s.t0) * 1000);
    }
}
const BYTE kImp[] = {0x83, 0xec, 0x24, 0x56, 0x57, 0x8b, 0x7c, 0x24, 0x34, 0x8b, 0xf1, 0x8b, 0xcf};
const BYTE kFire[] = {0x8b, 0x44, 0x24, 0x04, 0x83, 0xf8, 0x18, 0x57, 0x8b, 0xf9, 0x7c, 0x1b};
}  // namespace

void Init(const char* ini, bool codeOk) {
    strncpy_s(g_ini, ini, _TRUNCATE);
    g_on = GetPrivateProfileIntA("Melee", "Enable", 1, ini) != 0;
    if (!g_on) { Log("Golpe: [Melee] Enable=0, desligado"); return; }
    g_gesture = GetPrivateProfileIntA("Melee", "Gesture", 1, ini) != 0;
    g_calibKey = GetPrivateProfileIntA("Melee", "CalibKey", VK_INSERT, ini);
    g_hapticAmp = ReadF("HitHaptic", g_hapticAmp); g_hapticSec = ReadF("HitHapticMs", g_hapticSec * 1000) / 1000;
    g_maxLines = GetPrivateProfileIntA("Melee", "MaxLines", g_maxLines, ini);
    for (Cfg& c : g_cfg) {
        char k[32];
        snprintf(k, sizeof k, "%sCooldown", c.name); c.cool = ReadF(k, c.cool);
        snprintf(k, sizeof k, "%sMinSpeed", c.name); c.minSpeed = ReadF(k, c.minSpeed);
        snprintf(k, sizeof k, "%sBase", c.name); c.base = ReadV3(k, c.base);
        snprintf(k, sizeof k, "%sTip", c.name); c.tip = ReadV3(k, c.tip);
    }
    for (const Cfg& c : g_cfg) Log("Golpe: %s registro %d recarga %.2f s minimo %.1f m/s cabo (%.0f %.0f %.0f) ponta (%.0f %.0f %.0f) cm", c.name, c.idx, c.cool, c.minSpeed, c.base.x, c.base.y, c.base.z, c.tip.x, c.tip.y, c.tip.z);
    if (!codeOk || memcmp((void*)0x5ef700, kImp, sizeof kImp) || memcmp((void*)0x4e6db0, kFire, sizeof kFire)) { Log("Golpe: exe nao confere, desligado"); g_on = false; return; }
    MH_STATUS r = MH_CreateHook((void*)0x5ef700, (void*)H_Imp, (void**)&o_Imp); if (r == MH_OK) r = MH_EnableHook((void*)0x5ef700);
    if (r != MH_OK) { Log("Golpe: hook do impacto falhou (%s), desligado", MH_StatusToString(r)); g_on = false; return; }
    Log("Golpe: ligado, gesto %s (gatilho %s com faca/pe de cabra); calibracao na tecla %d", g_gesture ? "LIGADO" : "desligado", g_gesture ? "nao ataca" : "ataca", g_calibKey);
}
bool Enabled() { return g_on; }
void OnFrame(const arms::Frame& f) { if (g_on) { g_f = f; g_fT = GetTickCount64(); } }
void OnArmsUpdate() { if (!g_on) return; __try { Tick(); } __except (EXCEPTION_EXECUTE_HANDLER) { static int e = 0; if (e++ < 5) Log("Golpe: excecao"); } }
bool BlockFire() { if (!g_on || !g_gesture) return false; const int k = KindOf(arms::WeaponId()); return k == Knife || k == Crowbar; }
}  // namespace melee
