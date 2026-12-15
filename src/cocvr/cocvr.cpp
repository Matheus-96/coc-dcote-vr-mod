// cocvr.asi - fase 1: observa a camera do jogo (HfeCamera) e o Present, escreve cocvr.log.
// Alvo: CoCMainWin32.exe GOG 1.0(A). Enderecos: docs/01-alvo-e-engenharia-reversa.md
// Carregado pelo Ultimate ASI Loader (Engine\dinput8.dll) a partir de Engine\scripts\.
#include <windows.h>
#include <d3d9.h>
#include <d3d9on12.h>
#include <MinHook.h>
#include "vr.h"
#include "input.h"
#include "armprobe.h"
#include "doorprobe.h"
#include "meleeprobe.h"
#include "cull.h"
#include "melee.h"
#include "handuse.h"
#include "arms.h"
#include "wheel.h"
#include "subs.h"
#include "lightmath.h"
#include "albedo.h"
#include "shadow.h"
#include "skyprobe.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>
#include <intrin.h>
#include <cmath>

// ---------------------------------------------------------------- log / config
static FILE* g_log = nullptr;
static CRITICAL_SECTION g_lock;
static std::string g_dir;
static int g_fovOverride = 0;
static int g_vr = 0;
static std::string g_ini;
static int g_exProbe = 0;      // 0 = off | 2 = testa textura compartilhada no device normal | 3 = roda o jogo sobre D3D9On12 (1 = D3D9Ex: descartado, crasha o jogo)

void Log(const char* fmt, ...) {
    if (!g_log) return;
    char buf[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    EnterCriticalSection(&g_lock);
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(g_log, "%02d:%02d:%02d.%03d %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, buf);
    fflush(g_log);
    LeaveCriticalSection(&g_lock);
}

// ---------------------------------------------------------------- camera (HfeCamera)
// Offsets: docs/01-alvo-e-engenharia-reversa.md
struct CamStat { void* self; unsigned updates, projCalls, totalUpdates, projSec; float fov0, asp0; bool gameProj; };   // fov0/asp0: ultimo pedido do jogo; gameProj: projecao aplicada = a do jogo
static CamStat g_cams[64];
static int g_camCount = 0;
static bool g_sawUpdateView = false;

static CamStat* Stat(void* self) {
    for (int i = 0; i < g_camCount; ++i) if (g_cams[i].self == self) return &g_cams[i];
    if (g_camCount >= 64) return nullptr;
    g_cams[g_camCount] = { self, 0, 0, 0, 0, 0, 0, false };
    return &g_cams[g_camCount++];
}
static bool ReadFloats(const void* base, int off, float* out, int n) {
    __try { memcpy(out, (const char*)base + off, n * sizeof(float)); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

typedef void(__fastcall* SetProj_t)(void* self, void* edx, float fovDeg, float aspect);     // 0x4347c0
typedef void(__fastcall* UpdView_t)(void* self, void* edx);                                  // 0x434ca0
static SetProj_t o_SetProj; static UpdView_t o_UpdView;

// Fase 3: cabeca controla a camera
static int g_headTrack = 1;            // [VR] HeadTrack
static float g_vrFov = 75.0f;          // [VR] FovV: FOV vertical (graus) forcado na camera do jogador em VR
static int g_basePitch = 0;            // [VR] BasePitch: 1 = o pitch do jogo (mouse) soma ao da cabeca; 0 = so o yaw do corpo vem do jogo
static int g_camDriveLog = 0;          // [VR] CamDriveLog: sonda (so log) de camera girada pelo jogo
static int g_headAim = 1;             // [VR] HeadAim: 1 = tambem grava fwd/up da camera (aim/codigo que le a camera segue a cabeca)
static float g_lastFov = 55.0f;
static int g_bodyYaw = 1;              // [VR] BodyYaw: 1 = o corpo do jogador (movimento/mira) segue o yaw da cabeca (quaternion em PlayerMovement+0xa0)
static int g_bodySign = 1;             // [VR] BodySign: -1 inverte o sentido do yaw aplicado ao corpo (se andar for para o lado oposto)
static bool g_bodyOk = false, g_calib = false; static float g_bodyHeading = 0, g_calibC = 0;   // heading (rad) da linha 0 da matriz do quaternion; c = heading da camera do jogo - heading do corpo
static float g_bodyQ0[4];
static void* g_rsMover = nullptr;      // andar fisico: CoCPlayerMovement (self do 0x53f4d0); so o controlador do topo da pilha dele (+0x2c) recebe
typedef void(__fastcall* RotUpd_t)(void* self, void* edx); static RotUpd_t o_RotUpd;   // 0x53f4d0: PlayerMovement rotation controller -> +0xa0
static int g_headNode = 1;             // [VR] HeadNode: 1 = tambem gira a matriz de mundo do no da camera (bracos/arma seguem a cabeca)
static void* g_pNode = nullptr; static float g_nodeOrig[16], g_nodePatched[16]; static bool g_nodePatchedValid = false;
static vr::HeadPose g_usedPose{{0, 0, 0, 1}, {0, 0, 0}, false};   // pose usada no ultimo UpdateView
typedef void(__fastcall* Frustum_t)(void* self, void* edx);        // 0x434c30: recalcula os 4 planos do frustum a partir da matriz de view (+0x114)

// Fase 4: estereo (cena desenhada duas vezes por frame, uma por olho)
static int g_stereoOn = 1;             // [VR] Stereo
static float g_worldScale = 100.0f;    // [VR] WorldScale: unidades do jogo por metro (translacao da cabeca/olhos)
static int g_eyeCacheReset = 1;        // [VR] EyeCacheReset: entre os olhos, zera o cache de estados da engine como o Present faz
// Rodada 20 (P1): tempo de CPU por quadro, por parte. [VR] PerfLog=1 -> linha "Perf:" por segundo. Tempos em ms do relogio (thread do jogo).
static int g_perfLog = 0;
struct PerfAcc { double frame = 0, frameMax = 0, scene[2] = {0, 0}, cap = 0, mod = 0, pres = 0, f0Max = 0; unsigned n = 0, stereo = 0, draws[2] = {0, 0}, scenes[2] = {0, 0}, rot = 0, base[3] = {0, 0, 0}, f0Bad = 0; };   // rot/base/f0Max/f0Bad: diagnostico do pulo ao girar (ApplyHead)
static PerfAcc g_pf; static double g_pfInner = 0, g_pfLastPresent = 0;
static double PerfNow() { static LARGE_INTEGER f = {}; if (!f.QuadPart) QueryPerformanceFrequency(&f); LARGE_INTEGER t; QueryPerformanceCounter(&t); return (double)t.QuadPart * 1000.0 / (double)f.QuadPart; }
static bool g_stereoHooks = false;     // hooks de cena/Present/texturas instalados
static bool g_projStereo = false; static float g_projTanH = 1, g_projTanV = 1;
static float g_playerTanH = 1, g_playerTanV = 1, g_usedTanH = 1, g_usedTanV = 1;   // projecao da camera do jogador (SetProjection) e a do ultimo ApplyHead   // projecao simetrica aplicada neste frame (H_SetProj)
// Referencial do corpo do ultimo ApplyHead: base (direita/frente/cima do jogo), posicao do no, yaw e posicao de referencia do OpenXR, olhos.
struct BodyFrame { void* cam; float right[3], fwd[3], up[3], pos[3], refYaw, refPos[3]; vr::Stereo st; float tanH, tanV; bool valid; };
static BodyFrame g_frame{};
static void LampFrame(const vr::Stereo& st);   // fase 8b, definida mais abaixo
static void* g_armsCam = nullptr;      // fase 7b: camera cujo proximo desenho precisa dos bracos no lugar
static int g_pass = 0, g_passEye = 0; static bool g_eyeOk[2]; static vr::EyeView g_passEyes[2]; static float g_passTanH = 1, g_passTanV = 1;
static bool g_uvThisFrame = false, g_tracing = false; static unsigned g_gameFrames = 0, g_traceDone = 0, g_draws = 0;
static char g_trace[3000]; static int g_traceLen = 0;
static void Tr(const char* fmt, ...) {
    if (!g_tracing || g_traceLen > 2800) return;
    va_list ap; va_start(ap, fmt); g_traceLen += vsnprintf(g_trace + g_traceLen, sizeof g_trace - g_traceLen, fmt, ap); va_end(ap);
}
// Fase 5b: modo painel. Cutscene com a camera (contador 0x7aadf4, ver 01) ou menu com cursor (pausa/inventario/diario):
// a cabeca deixa a camera do jogo em paz, sem estereo, projecao original do jogo; o frame vai para o painel (tela de cinema).
static int g_panelCut = 1, g_panelMenu = 1;      // [VR] PanelCutscenes / PanelMenus
static bool g_panelFrame = false;                // decidido no SetProjection da camera do jogador, vale para o frame
static bool g_camSeen = false;                   // ApplyHead achou a camera do jogador neste frame (independe do painel)
static bool CutsceneActive() {
    int n = 0; __try { n = *(volatile int*)0x7aadf4; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    return n > 0 && n < 64;
}
bool CutsceneNow() { return CutsceneActive(); }
static bool PanelNow() {
    bool cut = g_panelCut && CutsceneActive(), menu = g_panelMenu && input::MenuActive();
    bool on = cut || menu;
    static bool last = false; static int logs = 0;
    if (on != last && logs < 200) { ++logs; Log("Painel: %s (cutscene=%d menu=%d)", on ? "LIGADO" : "desligado", (int)CutsceneActive(), (int)input::MenuActive()); }
    last = on; return on;
}
static void __fastcall H_SetProj(void* self, void* edx, float fov, float aspect) {
    EnterCriticalSection(&g_lock);
    armprobe::OnSetProjection(self, fov);           // fase 7a (so log; desligada por padrao)
    CamStat* s = Stat(self);
    if (s) { s->fov0 = fov; s->asp0 = aspect; s->gameProj = true; }
    if (s) { ++s->projCalls; ++s->projSec; if (s->projCalls <= 3) Log("SetProjection cam=%p fov=%.2f aspect=%.4f%s", self, fov, aspect, g_fovOverride > 0 ? " (override ativo)" : ""); }
    LeaveCriticalSection(&g_lock);
    Tr("SP(%p,%.0f) ", self, fov);
    if (g_fovOverride > 0) fov = (float)g_fovOverride;
    else if (g_headTrack && vr::Active()) {
        void* node = nullptr; ReadFloats(self, 0x120, (float*)&node, 1);
        if (node) g_panelFrame = PanelNow();
        if (node && g_panelFrame) {                                     // painel: projecao original do jogo (imagem plana 16:9)
            g_playerTanV = std::tan(fov * 0.5f / 57.29578f); g_playerTanH = g_playerTanV * aspect;
        } else if (node) {
            EnterCriticalSection(&g_lock); if (CamStat* c = Stat(self)) c->gameProj = false; LeaveCriticalSection(&g_lock);                                              // so a camera do jogador (tem no de cena)
            float th, tv;
            if (g_stereoOn && g_stereoHooks && vr::StereoTan(&th, &tv)) {
                // estereo: projecao simetrica identica nos dois olhos, cobrindo o FOV dos dois (o compositor recorta)
                fov = 2.0f * std::atan(tv) * 57.29578f; aspect = th / tv; g_projTanH = th; g_projTanV = tv; g_projStereo = true;
            } else fov = g_vrFov;
            g_playerTanV = std::tan(fov * 0.5f / 57.29578f); g_playerTanH = g_playerTanV * aspect;   // projecao real da camera do jogador
        }
    }
    g_lastFov = fov;
    o_SetProj(self, edx, fov, aspect);
}
static void Cross(const float* a, const float* b, float* o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static bool Norm(float* v) { float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (n < 1e-6f) return false; v[0] /= n; v[1] /= n; v[2] /= n; return true; }
static void QRot(const float q[4], const float v[3], float o[3]) {
    float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
    o[0] = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty); o[1] = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz); o[2] = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
}
static bool WriteFloats(void* base, int off, const float* in, int n) {
    __try { memcpy((char*)base + off, in, n * sizeof(float)); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

static float Wrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
// yaw relativo da cabeca (rad, CCW = esquerda) em relacao ao yaw de referencia
static bool HeadRelYaw(float* out) {
    vr::HeadPose h; if (!vr::GetHead(&h) || !h.valid) return false;
    const float fz[3] = {0, 0, -1}; float hf[3]; QRot(h.q, fz, hf);
    float a = -vr::RefYaw(); float x = hf[0] * std::cos(a) + hf[2] * std::sin(a), z = -hf[0] * std::sin(a) + hf[2] * std::cos(a);
    *out = std::atan2(-x, -z); return true;
}
// Depois do controlador de rotacao do jogador: gira o quaternion (x,y,z,w) em +0xa0 pelo yaw da cabeca.
// A matriz do quaternion (FUN_005381e0) fica em linhas = eixos locais no mundo; girar as linhas por D => q' = q (x) qz(-D).
static float g_bodyQ1[4], g_bodyD = 0; static void* g_bodySelf = nullptr;   // ultimo quaternion gravado por nos, o D usado e o dono
// Devolve o quaternion do jogo se +0xa0 ainda for o que nos gravamos. Sem isto o giro vazaria para dentro do jogo:
// 0x53f4d0 nao reescreve +0xa0 com a pilha de controladores vazia, e 0x53f770 passa +0xa0 ao proximo controlador.
static void RestoreBody(void* self) {
    if (!g_bodySelf || g_bodySelf != self) return;
    g_bodySelf = nullptr;
    float cur[4]; if (ReadFloats(self, 0xa0, cur, 4) && !memcmp(cur, g_bodyQ1, sizeof cur)) WriteFloats(self, 0xa0, g_bodyQ0, 4);
}
// Remove um controlador de rotacao (thiscall, 1 argumento): o proximo tem de herdar o yaw do corpo sem o da cabeca.
typedef void(__fastcall* RotRemove_t)(void*, void*, int);
static RotRemove_t o_RotRemove;
static void __fastcall H_RotRemove(void* self, void* edx, int idx) { RestoreBody(self); o_RotRemove(self, edx, idx); }
// Giro scriptado: o jogo gira o corpo sozinho (cena, close) com o analogico direito parado. O yaw da cabeca (D) somado por cima
// deixaria a camera errada (olhando "alvo + D" se o jogador esta fisicamente virado). Enquanto dura, a referencia acompanha a
// cabeca (D = 0): mesmo efeito de recentrar o yaw (F8) no inicio da cena.
static int g_scriptTurn = 1; static float g_scriptDeg = 6.0f;   // [VR] ScriptedTurn, ScriptedTurnDeg
static bool ScriptedTurn(float heading, float* d) {
    static float prevH = 0, acc = 0; static bool have = false, active = false; static DWORD idleSince = 0, lastMove = 0;
    const DWORD now = GetTickCount();
    const float dH = have ? std::fabs(Wrap(heading - prevH)) * 57.2958f : 0.0f; prevH = heading; have = true;
    vr::Pad pad{}; const bool idle = vr::GetPad(&pad) && std::fabs(pad.rx) < 0.05f;
    if (!idle) { idleSince = now; acc = 0; active = false; return false; }
    if (now - idleSince > 400 && dH > 0.05f) { acc += dH; lastMove = now; }
    if (now - lastMove > 500) { if (active) Log("Giro scriptado: fim"); acc = 0; active = false; }
    if (!active && acc > g_scriptDeg) { active = true; Log("Giro scriptado: INICIO (corpo girou %.1f graus sozinho; D=%.1f zerado)", acc, *d * 57.2958f); }
    if (!active) return false;
    vr::AddRefYaw(*d); *d = 0.0f; return true;
}
static void __fastcall H_RotUpd(void* self, void* edx) {
    RestoreBody(self);
    o_RotUpd(self, edx);
    g_rsMover = self;                                      // andar fisico: dono da pilha de controladores de posicao (+0x2c)
    if (!g_bodyYaw || !g_headTrack || !vr::Active()) return;
    float q[4]; if (!ReadFloats(self, 0xa0, q, 4)) return;
    float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]); if (n < 0.5f || n > 1.5f) return;
    g_bodyHeading = std::atan2(2 * (q[0] * q[1] - q[2] * q[3]), 1 - 2 * (q[1] * q[1] + q[2] * q[2])); g_bodyOk = true;
    input::OnHeading(g_bodyHeading);
    memcpy(g_bodyQ0, q, sizeof q);
    if (g_panelFrame) return;                              // painel: o corpo nao segue a cabeca
    if (!g_calib) return;                                  // calibracao feita no ApplyHead com a camera ainda nao alterada
    float d; if (!HeadRelYaw(&d)) return;
    if (g_scriptTurn) ScriptedTurn(g_bodyHeading, &d);
    d *= (float)g_bodySign;
    float zs = -std::sin(d * 0.5f), zc = std::cos(d * 0.5f);          // qz(-D) = (0,0,zs,zc)
    float r[4];                                                        // q (x) qz : w = qw*zc - qz*zs ...
    r[3] = q[3] * zc - q[2] * zs;
    r[0] = q[3] * 0 + zc * q[0] + (q[1] * zs);          // v = qw*zv + zw*qv + qv x zv, zv=(0,0,zs)
    r[1] = zc * q[1] - (q[0] * zs);
    r[2] = q[3] * zs + zc * q[2];
    if (WriteFloats(self, 0xa0, r, 4)) { memcpy(g_bodyQ1, r, sizeof r); g_bodyD = d; g_bodySelf = self; if (g_perfLog) ++g_pf.rot; }
    static unsigned k = 0; if ((k++ % 300) == 0) Log("Corpo: heading=%.1f c=%.1f D=%.1f q(%.3f %.3f %.3f %.3f)->(%.3f %.3f %.3f %.3f)", g_bodyHeading * 57.2958f, g_calibC * 57.2958f, d * 57.2958f, q[0], q[1], q[2], q[3], r[0], r[1], r[2], r[3]);
}

// Fase 5: balanco vertical da camera ao andar. Mede o desvio da altura em relacao a uma media suave (log) e,
// com BobFilterMs > 0, desenha os olhos na altura suavizada (so o desenho; o jogo nao muda).
static int g_bobMs = 0;                // [VR] BobFilterMs
static void BobFilter(float pos[3]) {
    static float zf = 0, px = 0, py = 0; static bool init = false; static LARGE_INTEGER last, fq; static double sq = 0, dist = 0, tacc = 0; static int n = 0, logs = 0;
    LARGE_INTEGER t; QueryPerformanceCounter(&t); if (!fq.QuadPart) QueryPerformanceFrequency(&fq);
    float dt = init ? (float)std::fmin(0.1, (double)(t.QuadPart - last.QuadPart) / fq.QuadPart) : 0; last = t;
    float tau = (g_bobMs > 0 ? g_bobMs : 150) / 1000.0f;
    if (!init || std::fabs(pos[2] - zf) > 60) { zf = pos[2]; px = pos[0]; py = pos[1]; init = true; }
    else zf += (pos[2] - zf) * (1 - std::exp(-dt / tau));
    float d = pos[2] - zf; sq += d * d; ++n; dist += std::sqrt((pos[0] - px) * (pos[0] - px) + (pos[1] - py) * (pos[1] - py)); px = pos[0]; py = pos[1]; tacc += dt;
    if (tacc >= 5 && n) { if (logs < 40) { ++logs; Log("Balanco: altura oscila %.2f u (rms) em torno da media | velocidade %.0f u/s | filtro %s", std::sqrt(sq / n), dist / tacc, g_bobMs > 0 ? "LIGADO" : "desligado"); } sq = dist = tacc = 0; n = 0; }
    if (g_bobMs > 0) pos[2] = zf;
}

// Altura dos olhos: PgUp/PgDn somam/subtraem cm ao Z dos olhos (e das maos/bracos, que partem do mesmo eyePos). Passo 1 cm; segurando, repete a 10 cm/s
// depois de 300 ms. Grava [VR] EyeOffsetCm no ini ao soltar. Nao zera ao recentrar.
static float g_eyeOffCm = 0;           // [VR] EyeOffsetCm, limitado a +-60
static void AdjustHeight() {
    static bool dn[2] = {}, dirty = false; static LARGE_INTEGER t0[2], last, fq; static float acc = 0;
    LARGE_INTEGER t; QueryPerformanceCounter(&t); if (!fq.QuadPart) { QueryPerformanceFrequency(&fq); last = t; }
    const double dt = std::fmin(0.1, (double)(t.QuadPart - last.QuadPart) / fq.QuadPart); last = t;
    const int keys[2] = {VK_PRIOR, VK_NEXT}; bool any = false;
    for (int i = 0; i < 2; ++i) {
        const bool k = (GetAsyncKeyState(keys[i]) & 0x8000) != 0; const float sgn = i ? -1.0f : 1.0f; float step = 0;
        if (k && !dn[i]) { t0[i] = t; acc = 0; step = sgn; }
        else if (k && (double)(t.QuadPart - t0[i].QuadPart) / fq.QuadPart > 0.3) { acc += (float)(dt * 10); if (acc >= 1) { step = sgn * std::floor(acc); acc -= std::floor(acc); } }
        dn[i] = k; any |= k;
        if (step != 0) { const float v = std::fmax(-60.0f, std::fmin(60.0f, g_eyeOffCm + step)); if (v != g_eyeOffCm) { g_eyeOffCm = v; dirty = true; Log("Altura dos olhos: %+.0f cm", g_eyeOffCm); } }
    }
    if (dirty && !any) { dirty = false; char b[16]; snprintf(b, sizeof b, "%d", (int)g_eyeOffCm); const BOOL ok = WritePrivateProfileStringA("VR", "EyeOffsetCm", b, g_ini.c_str()); Log("Altura dos olhos: %d cm %s", (int)g_eyeOffCm, ok ? "gravado no ini" : "NAO gravado"); }
}

static void Basis(const float* f, const float* u, float B[9]) {   // colunas: f, r=f x u, u'=r x f
    float ff[3] = {f[0], f[1], f[2]}, r[3], uu[3]; Norm(ff); Cross(ff, u, r); if (!Norm(r)) { r[0] = 1; r[1] = r[2] = 0; } Cross(r, ff, uu); Norm(uu);
    for (int i = 0; i < 3; ++i) { B[i * 3 + 0] = ff[i]; B[i * 3 + 1] = r[i]; B[i * 3 + 2] = uu[i]; }
}
// Restaura a matriz do no se ainda for a que nos gravamos (se o jogo a recalculou, deixa quieta).
static void RestoreNode() {
    if (!g_nodePatchedValid) return;
    g_nodePatchedValid = false;
    float cur[16]; if (!ReadFloats(g_pNode, 0x30, cur, 16)) return;
    if (!memcmp(cur, g_nodePatched, sizeof cur)) WriteFloats(g_pNode, 0x30, g_nodeOrig, 16);
}
// Gira a orientacao (3x3) da matriz de mundo do no por Rd = Bn * B0^T, que leva o referencial (f0,u0) do jogo ao da cabeca (nf,nu).
static void PatchNode(void* node, const float* f0, const float* u0, const float* nf, const float* nu) {
    float n[16]; if (!ReadFloats(node, 0x30, n, 16)) return;
    float B0[9], Bn[9], Rd[9];
    Basis(f0, u0, B0); Basis(nf, nu, Bn);
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) { float a = 0; for (int k = 0; k < 3; ++k) a += Bn[i * 3 + k] * B0[j * 3 + k]; Rd[i * 3 + j] = a; }
    // convencao: linhas ou colunas de n contem o eixo "frente" do jogo?
    float ff[3] = {f0[0], f0[1], f0[2]}; Norm(ff);
    float bestRow = 0, bestCol = 0;
    for (int i = 0; i < 3; ++i) {
        float r[3] = {n[i * 4], n[i * 4 + 1], n[i * 4 + 2]}, c[3] = {n[i], n[4 + i], n[8 + i]};
        if (Norm(r)) bestRow = std::fmax(bestRow, std::fabs(r[0] * ff[0] + r[1] * ff[1] + r[2] * ff[2]));
        if (Norm(c)) bestCol = std::fmax(bestCol, std::fabs(c[0] * ff[0] + c[1] * ff[1] + c[2] * ff[2]));
    }
    static int logged = 0;
    if (logged++ < 3) Log("Node %p: eixo frente do jogo casa com linha=%.3f coluna=%.3f | m: %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.1f %.1f %.1f %.1f",
        node, bestRow, bestCol, n[0], n[1], n[2], n[3], n[4], n[5], n[6], n[7], n[8], n[9], n[10], n[11], n[12], n[13], n[14], n[15]);
    bool rows = bestRow >= bestCol; if (std::fmax(bestRow, bestCol) < 0.98f) return;   // nao reconheceu a convencao: nao mexe
    float o[16]; memcpy(o, n, sizeof o);
    for (int i = 0; i < 3; ++i) {
        float v[3] = {rows ? n[i * 4] : n[i], rows ? n[i * 4 + 1] : n[4 + i], rows ? n[i * 4 + 2] : n[8 + i]}, w[3];
        for (int a = 0; a < 3; ++a) w[a] = Rd[a * 3] * v[0] + Rd[a * 3 + 1] * v[1] + Rd[a * 3 + 2] * v[2];
        if (rows) { o[i * 4] = w[0]; o[i * 4 + 1] = w[1]; o[i * 4 + 2] = w[2]; } else { o[i] = w[0]; o[4 + i] = w[1]; o[8 + i] = w[2]; }
    }
    memcpy(g_nodeOrig, n, sizeof n); memcpy(g_nodePatched, o, sizeof o);
    if (WriteFloats(node, 0x30, o, 16)) { g_pNode = node; g_nodePatchedValid = true; }
}

// LookAtRH(eye, eye + f, u) do D3DX (o mesmo que o jogo usa): z = -f; x = u x z; y = z x x
static bool LookAtRH(const float* pos, const float* f, const float* u, float m[16]) {
    float zx[3] = {-f[0], -f[1], -f[2]}, xa[3], ya[3];
    Cross(u, zx, xa); if (!Norm(xa)) return false;
    Cross(zx, xa, ya);
    const float r[16] = {xa[0], ya[0], zx[0], 0, xa[1], ya[1], zx[1], 0, xa[2], ya[2], zx[2], 0,
                   -(xa[0] * pos[0] + xa[1] * pos[1] + xa[2] * pos[2]), -(ya[0] * pos[0] + ya[1] * pos[1] + ya[2] * pos[2]), -(zx[0] * pos[0] + zx[1] * pos[1] + zx[2] * pos[2]), 1};
    memcpy(m, r, sizeof r); return true;
}
// Vetor do OpenXR (LOCAL) -> jogo: gira por -refYaw em Y e mapeia (x, y, z) -> direita*x + frente*(-z) + cima*y do corpo.
static void XrToGame(const BodyFrame& b, const float* v, float* o) {
    float ca = std::cos(-b.refYaw), sa = std::sin(-b.refYaw), x = v[0] * ca + v[2] * sa, z = -v[0] * sa + v[2] * ca, y = v[1];
    for (int i = 0; i < 3; ++i) o[i] = b.right[i] * x + b.fwd[i] * (-z) + b.up[i] * y;
}

// Andar fisico (RoomScale): o corpo do jogo segue a cabeca, com colisao do proprio jogo.
// 0x5471e0 = virtual +0x3c de CoCPositionControllerPhysicsControlled (vtable 0x695ca8; thiscall, 2 args, ret 8): devolve em
// vel[0..2] a velocidade desejada do jogador (z = 0); 0x546e40 a multiplica por 0x57fbc0 e a soma ao corpo fisico (0x4411a0 -> +0x34).
// Somamos ali a velocidade que leva o corpo ate a cabeca (o = cabeca - referencia, horizontal, em u). No ApplyHead, o
// deslocamento inteiro do corpo nos quadros com injecao sai da referencia (vr::ShiftRefXZ): olho = corpo + (cabeca - ref)
// fica no lugar certo mesmo deslizando na parede ou passando do ponto. O que sobrar acima de g_rsMax e descartado: a
// camera para na parede. Com o analogico andando nada e injetado nem descontado (so o limite vale).
typedef int(__fastcall* PosVel_t)(void* self, void* edx, float* vel, float* dir);
static PosVel_t o_PosVel;
static int g_roomScale = 1;                       // [VR] RoomScale
static float g_rsGain = 12.5f, g_rsMax = 15.0f;   // 1/s (de RoomScaleMs) e u (de RoomScaleMaxCm x WorldScale/100)
static bool g_rsLive = false;                     // ApplyHead do ultimo quadro foi gameplay com base valida
static float g_rsRight[3], g_rsFwd[3], g_rsRefYaw = 0;   // base do corpo do ultimo ApplyHead
static bool g_rsInjected = false, g_rsStick = false;     // neste quadro: injetou / analogico movendo
static struct { int frames, inj, stick, capped, notPlayer; float req, moved, used, drop, maxO, stickVel, stickSpd; int stickN; } g_rsSt{};
static const BYTE kPosVel[] = {0x83,0xec,0x38,0x56,0x57,0x8b,0xf9,0xe8,0x04,0xdd,0xff,0xff,0xf3,0x0f,0x10,0x40};
// vetor horizontal do OpenXR (metros) -> jogo (u) na base dada; e o inverso
static void XrToGameH(const float* right, const float* fwd, float refYaw, float x, float z, float o[2]) {
    const float ca = std::cos(-refYaw), sa = std::sin(-refYaw), xx = x * ca + z * sa, zz = -x * sa + z * ca;
    for (int i = 0; i < 2; ++i) o[i] = (right[i] * xx + fwd[i] * (-zz)) * g_worldScale;
}
static void GameToXrH(const float* right, const float* fwd, float refYaw, const float c[2], float* x, float* z) {
    const float xx = (c[0] * right[0] + c[1] * right[1]) / g_worldScale, zz = -(c[0] * fwd[0] + c[1] * fwd[1]) / g_worldScale;
    const float ca = std::cos(refYaw), sa = std::sin(refYaw);
    *x = xx * ca + zz * sa; *z = -xx * sa + zz * ca;
}
// deslocamento da cabeca ainda nao levado ao corpo, em u do jogo (horizontal)
static bool HeadOffset(const float* right, const float* fwd, float refYaw, float o[2]) {
    vr::HeadPose h; if (!vr::GetHead(&h) || !h.valid) return false;
    float ref[3]; vr::RefPos(ref);
    XrToGameH(right, fwd, refYaw, h.p[0] - ref[0], h.p[2] - ref[2], o); return true;
}
static bool IsPlayerController(void* self) {
    if (!g_rsMover) return false;
    __try {
        char* stack = *(char**)((char*)g_rsMover + 0x2c); if (!stack) return false;
        const int n = *(int*)(stack + 0x20); if (n <= 0 || n > 16) return false;
        return *(void**)(stack + (n - 1) * 4) == self;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
static int __fastcall H_PosVel(void* self, void* edx, float* vel, float* dir) {
    const int r = o_PosVel(self, edx, vel, dir);
    if (!g_roomScale || !g_rsLive || g_panelFrame || !vr::Active() || !vel) return r;
    if (!IsPlayerController(self)) { ++g_rsSt.notPlayer; return r; }
    char canMove = 0; __try { canMove = *((char*)self + 0x194); } __except (EXCEPTION_EXECUTE_HANDLER) { return r; }
    if (!canMove) return r;                                             // o jogo travou o movimento (porta puxando, script)
    const float v2 = vel[0] * vel[0] + vel[1] * vel[1];
    if (v2 > 1.0f) { g_rsStick = true; g_rsSt.stickVel += std::sqrt(v2); return r; }   // analogico: a cabeca espera
    float o[2]; if (!HeadOffset(g_rsRight, g_rsFwd, g_rsRefYaw, o)) return r;
    float v[2] = {o[0] * g_rsGain, o[1] * g_rsGain}, n = std::sqrt(v[0] * v[0] + v[1] * v[1]);
    if (n < 0.5f) return r;                                             // parado (ruido do rastreio)
    if (n > 300.0f) { v[0] *= 300.0f / n; v[1] *= 300.0f / n; n = 300.0f; }   // ate ~3 m/s
    vel[0] += v[0]; vel[1] += v[1]; g_rsInjected = true; ++g_rsSt.inj; g_rsSt.req += n;
    return r;
}
// No ApplyHead, antes de usar a referencia: desconta o que o corpo andou (pos = camera do jogo) e limita o restante.
static void RoomScaleFrame(const float* pos, const float* right, const float* fwd, float refYaw) {
    static float prev[2]; static bool havePrev = false, injPrev = false; static LARGE_INTEGER tPrev, fq;
    LARGE_INTEGER t; QueryPerformanceCounter(&t); if (!fq.QuadPart) QueryPerformanceFrequency(&fq);
    const float dt = havePrev ? (float)((double)(t.QuadPart - tPrev.QuadPart) / fq.QuadPart) : 0; tPrev = t;
    const bool inj = g_rsInjected, stick = g_rsStick; g_rsInjected = g_rsStick = false;
    const bool count = (inj || injPrev) && !stick; injPrev = inj;      // a fisica pode andar um quadro depois do pedido
    memcpy(g_rsRight, right, sizeof g_rsRight); memcpy(g_rsFwd, fwd, sizeof g_rsFwd); g_rsRefYaw = refYaw; g_rsLive = true;
    float d[2] = {pos[0] - prev[0], pos[1] - prev[1]}; const float dn = std::sqrt(d[0] * d[0] + d[1] * d[1]);
    const bool dOk = havePrev && dn < 50.0f;                            // teleporte/carga: ignora
    prev[0] = pos[0]; prev[1] = pos[1]; havePrev = true;
    ++g_rsSt.frames;
    if (stick) { ++g_rsSt.stick; if (dOk && dt > 0.001f) { g_rsSt.stickSpd += dn / dt; ++g_rsSt.stickN; } }   // unidade de vel: compara com stickVel
    if (count && dOk && dn > 0) {                                       // tudo o que o corpo andou sai da referencia
        float x, z; GameToXrH(right, fwd, refYaw, d, &x, &z); vr::ShiftRefXZ(x, z); g_rsSt.moved += dn; g_rsSt.used += dn;
    } else if (dOk) g_rsSt.moved += dn;
    float o[2]; if (!HeadOffset(right, fwd, refYaw, o)) return;
    const float on = std::sqrt(o[0] * o[0] + o[1] * o[1]); g_rsSt.maxO = std::fmax(g_rsSt.maxO, on);
    if (on <= g_rsMax) return;
    const float drop = on - g_rsMax; ++g_rsSt.capped; g_rsSt.drop += drop;   // bloqueado: a camera para na parede
    const float c[2] = {o[0] / on * drop, o[1] / on * drop}; float x, z;
    GameToXrH(right, fwd, refYaw, c, &x, &z); vr::ShiftRefXZ(x, z);
}
static void RoomScaleLog() {
    static DWORD last = GetTickCount(); const DWORD now = GetTickCount();
    if (now - last < 5000) return; last = now;
    auto& s = g_rsSt;
    if (s.frames && (s.inj || s.capped || s.stickN || s.notPlayer)) Log("Andar fisico: %d quadros, injetou em %d (media %.0f u/s), outro controlador %d | corpo andou %.0f u, descontado %.0f u, cortado %.0f u (%d quadros no limite), maior desvio %.1f u | analogico em %d: vel do jogo %.1f, camera %.1f u/s",
        s.frames, s.inj, s.inj ? s.req / s.inj : 0.0f, s.notPlayer, s.moved, s.used, s.drop, s.capped, s.maxO, s.stick, s.stick ? s.stickVel / s.stick : 0.0f, s.stickN ? s.stickSpd / s.stickN : 0.0f);
    s = {};
}

// Escadas de mao: CoCPositionControllerLadder (velocidade = 0x54e080, mesma assinatura de 0x5471e0) so move na vertical se o
// olhar do jogo (0x53e030, quaternion +0xa0) passar de ~44 graus (|z| > 0,7). O mod so leva o yaw da cabeca para +0xa0,
// entao o olhar fica sempre nivelado. Aqui, e so durante essa chamada, cabeca inclinada alem de LadderPitchDeg vira olhar
// inclinado; nivelada, vira olhar nivelado.
typedef float*(__fastcall* LookDir_t)(void* self, void* edx);   // thiscall sem args: devolve this+0x94
static LookDir_t o_LookDir;
static PosVel_t o_LadderVel;
static int g_ladderDeg = 25;             // [VR] LadderPitchDeg: 0 = desligado
static bool g_inLadder = false;
static const BYTE kLadderVel[] = {0x83,0xec,0x2c,0x53,0x56,0x57,0x8b,0xf9,0xe8,0x63,0x6e,0xff,0xff,0xf3,0x0f,0x10};
static const BYTE kLookDir[] = {0x83,0xec,0x4c,0x56,0x8b,0xf1,0x8d,0x86,0xa0,0x00,0x00,0x00,0x50,0x8d,0x4c,0x24};
// Usar item do inventario (0x429030 -> 0x53db40 -> 0x53d700): o alvo tem de estar no cone do olhar do jogo (0x53cd90, olhar =
// 0x53e030). Com o inventario aberto (painel) o +0xa0 volta ao yaw do jogo sem o da cabeca, e o pitch e o do mouse: o jogo
// procurava o alvo para onde o corpo apontava antes de o jogador se virar fisicamente. Durante essa escolha o olhar passa a ser a
// direcao da cabeca no ultimo quadro de gameplay (yaw e pitch). So vale dentro de 0x53db40.
typedef void*(__fastcall* ItemPick_t)(void* self, void* edx, const float* pos, int sector, int item);
static ItemPick_t o_ItemPick;
static int g_itemAim = 1;                 // [VR] ItemUseHeadAim: 0 = desligado
static bool g_inItemPick = false, g_lastLookOk = false;
static float g_lastLook[3];               // frente da cabeca no mundo do jogo, ultimo quadro de gameplay (ApplyHead)
static const BYTE kItemPick[] = {0x8b,0x44,0x24,0x0c,0x8b,0x54,0x24,0x08,0x6a,0x00,0x50,0x8b,0x44,0x24,0x0c,0x6a,0x01,0x52,0x50,0xe8};
static void* __fastcall H_ItemPick(void* self, void* edx, const float* pos, int sector, int item) {
    g_inItemPick = vr::Active();
    void* r = o_ItemPick(self, edx, pos, sector, item);
    g_inItemPick = false;
    static int logs = 0; if (logs < 100) { ++logs; Log("Usar item %d: alvo %p (olhar da cabeca %s)", item & 0xffff, r, g_lastLookOk ? "usado" : "indisponivel"); }
    return r;
}
static float* __fastcall H_LookDir(void* self, void* edx) {
    float* d = o_LookDir(self, edx);
    if (g_inItemPick && g_lastLookOk && d) {
        static int logs = 0;
        if (logs < 100) {
            ++logs; const float n = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            const float yg = std::atan2(d[1], d[0]) * 57.2958f, pg = n > 0.01f ? std::asin(std::fmax(-1.f, std::fmin(1.f, d[2] / n))) * 57.2958f : 0;
            const float yh = std::atan2(g_lastLook[1], g_lastLook[0]) * 57.2958f, ph = std::asin(std::fmax(-1.f, std::fmin(1.f, g_lastLook[2]))) * 57.2958f;
            Log("Usar item: olhar do jogo yaw=%.1f pitch=%.1f -> cabeca yaw=%.1f pitch=%.1f (diferenca de yaw %.1f graus)", yg, pg, yh, ph, Wrap((yh - yg) / 57.2958f) * 57.2958f);
        }
        static float out[3]; memcpy(out, g_lastLook, sizeof out);   // copia: nao mexe no +0x94 do jogo
        return out;
    }
    if (!g_inLadder || !d) return d;
    vr::HeadPose h; if (!vr::GetHead(&h) || !h.valid) return d;
    const float fz[3] = {0, 0, -1}; float f[3]; QRot(h.q, fz, f);
    const float deg = std::asin(std::fmax(-1.0f, std::fmin(1.0f, f[1]))) * 57.2958f;
    const float n = std::sqrt(d[0] * d[0] + d[1] * d[1]); if (n < 0.1f) return d;
    // Cabeca nivelada = olhar nivelado: o pitch do mouse (invisivel no headset) nao pode decidir. Copia: nao mexe no do jogo.
    const float z = std::fabs(deg) < g_ladderDeg ? 0.0f : deg < 0 ? -0.94f : 0.94f, k = std::sqrt(1 - z * z) / n;   // 0,94 = ~70 graus
    static float out[3]; out[0] = d[0] * k; out[1] = d[1] * k; out[2] = z;
    static int logs = 0; static float last = 0; if (z != last && logs < 30) { ++logs; Log("Escada: cabeca %.0f graus -> %s", deg, z < 0 ? "desce" : z > 0 ? "sobe" : "nivelado"); } last = z;
    return out;
}
static int __fastcall H_LadderVel(void* self, void* edx, float* vel, float* dir) {
    g_inLadder = !g_panelFrame && vr::Active();
    const int r = o_LadderVel(self, edx, vel, dir);
    g_inLadder = false;
    return r;
}

// Depois do UpdateView original: troca a orientacao da camera pela da cabeca (corpo = yaw do jogo; cabeca = pose do headset
// relativa ao yaw de referencia do recentrar), refaz a matriz de view (LookAtRH, igual ao jogo) e os planos do frustum.
// Mundo do jogo: Z para cima, mao direita. OpenXR (x,y,z) -> corpo (x, -z, y): direita=X, frente=Y, cima=Z.
static void ApplyHead(void* cam, unsigned totalUpdates) {
    g_usedPose.valid = false; g_frame.valid = false;
    const bool projStereo = g_projStereo; g_projStereo = false;
    if (totalUpdates < 5) return;                                   // ignora cameras que quase nao atualizam (menu 3D)
    void* node = nullptr; if (!ReadFloats(cam, 0x120, (float*)&node, 1) || !node) return;
    vr::Stereo st; if (!vr::GetStereo(&st)) return;
    g_camSeen = true;
    if (g_panelFrame) { g_rsLive = false; arms::Release(); handuse::Release(); return; }   // painel: camera do jogo intacta (cutscene/menu)
    const vr::HeadPose& h = st.head;
    float pos[3], f0[3], v;
    float u0[3]; if (!ReadFloats(cam, 0x04, pos, 3) || !ReadFloats(cam, 0x10, f0, 3) || !ReadFloats(cam, 0x28, u0, 3)) return;
    if (g_camDriveLog && g_calib) {   // sonda: a camera do jogo diverge do corpo(+D nosso)? (cena scriptada). So log
        static bool driven = false; static DWORD last = 0; static int lines = 0; static float pp[3] = {0, 0, 0};
        const float yawF = std::atan2(f0[1], f0[0]), pitF = std::asin(std::fmax(-1.f, std::fmin(1.f, f0[2])));
        const float ext = Wrap(yawF - g_bodyHeading - g_calibC - g_bodyD) * 57.2958f;
        const float jump = std::sqrt((pos[0] - pp[0]) * (pos[0] - pp[0]) + (pos[1] - pp[1]) * (pos[1] - pp[1]) + (pos[2] - pp[2]) * (pos[2] - pp[2]));
        memcpy(pp, pos, sizeof pos);
        const bool now = std::fabs(ext) > 3 || std::fabs(pitF) * 57.2958f > 8 || jump > 40;
        const DWORD t = GetTickCount(); int cs = 0; ReadFloats((void*)0x7aadf4, 0, (float*)&cs, 1);
        if (lines < 500 && (now != driven || (now && t - last > 100))) {
            ++lines; last = t;
            Log("CamDrive: %s yawCam=%.1f corpo=%.1f D=%.1f calib=%.1f => ext=%.1f | pitchCam=%.1f | salto pos=%.1f | selfOk=%d | cutscene=%d painel=%d",
                now ? (driven ? "..." : "INICIO") : "FIM", yawF * 57.2958f, g_bodyHeading * 57.2958f, g_bodyD * 57.2958f, g_calibC * 57.2958f, ext, pitF * 57.2958f, jump, g_bodySelf ? 1 : 0, cs, g_panelFrame ? 1 : 0);
            driven = now;
        }
    }
    {   // diagnostico da altura: camera do jogo acima do no; registra quando muda mais de 5 u (com ou sem painel na animacao)
        static float prev = 1e9f; static DWORD last = 0; const DWORD now = GetTickCount(); float nz;
        if (now - last > 1000 && ReadFloats(node, 0x30 + 14 * 4, &nz, 1) && std::fabs(pos[2] - nz - prev) > 5) {
            prev = pos[2] - nz; last = now; Log("Altura: camera do jogo %.1f, no %.1f, diferenca %.1f u", pos[2], nz, prev);
        }
    }
    // base do corpo
    float right[3], fwd[3], up[3] = {0, 0, 1};
    bool useBody = g_bodyYaw && g_bodyOk;
    const float yaw0 = std::atan2(f0[1], f0[0]);
    if (useBody && !g_calib) {
        // A camera le o mesmo quaternion (0x539ba0), entao c deve dar ~0; valor grande = frame ruim (cutscene/carga): espera outro.
        static int tries = 0; g_bodyOk = false;
        float c = Wrap(yaw0 - g_bodyHeading); bool small_ = std::fabs(c) < 0.17f;
        if (small_ || ++tries >= 300) {
            g_calibC = small_ ? 0.0f : c; g_calib = true;
            Log("Calibracao do corpo%s: heading camera=%.1f corpo=%.1f medido=%.1f usado=%.1f graus (tentativas ruins=%d)", small_ ? "" : " SUSPEITA", yaw0 * 57.2958f, g_bodyHeading * 57.2958f, c * 57.2958f, g_calibC * 57.2958f, tries);
        }
        useBody = false;                                   // neste frame nada foi girado: f0 e a base certa
    }
    // Update do jogador pulado neste frame, mas a camera ainda sai do quaternion girado: usa o yaw do corpo sem D.
    bool matched = false;
    if (!useBody && g_calib && g_bodySelf && std::fabs(Wrap(yaw0 - g_bodyHeading - g_calibC - g_bodyD)) < 0.02f) { useBody = true; matched = true; }
    if (useBody && g_calib) { float Y = g_bodyHeading + g_calibC; fwd[0] = std::cos(Y); fwd[1] = std::sin(Y); fwd[2] = 0; g_bodyOk = false; if (g_perfLog) ++g_pf.base[matched ? 1 : 0]; }
    else {
        if (g_basePitch) { fwd[0] = f0[0]; fwd[1] = f0[1]; fwd[2] = f0[2]; }
        else { fwd[0] = f0[0]; fwd[1] = f0[1]; fwd[2] = 0; }
        if (g_perfLog && g_calib) {   // base da camera do jogo: certa se igual ao corpo sem D; se ja traz um D, a cabeca entra duas vezes neste quadro
            ++g_pf.base[2];
            const double e = std::fabs(Wrap(yaw0 - g_bodyHeading - g_calibC)) * 57.2958; if (e > g_pf.f0Max) g_pf.f0Max = e; if (e > 0.5) ++g_pf.f0Bad;
        }
    }
    if (!Norm(fwd)) return;
    Cross(fwd, up, right); if (!Norm(right)) return;
    Cross(right, fwd, up); Norm(up);
    // cabeca (OpenXR) -> relativa ao yaw de referencia (rotacao em Y por -ref)
    const float fz[3] = {0, 0, -1}, uy[3] = {0, 1, 0}; float hf[3], hu[3];
    QRot(h.q, fz, hf); QRot(h.q, uy, hu);
    const float refYaw = vr::RefYaw();
    if (g_roomScale) { RoomScaleFrame(pos, right, fwd, refYaw); RoomScaleLog(); }   // antes de qualquer uso da referencia neste quadro
    float a = -refYaw, ca = std::cos(a), sa = std::sin(a);
    float* hv[2] = {hf, hu};
    for (float* p : hv) { float x = p[0] * ca + p[2] * sa, z = -p[0] * sa + p[2] * ca; p[0] = x; p[2] = z; }
    float nf[3], nu[3];
    for (int i = 0; i < 3; ++i) {
        nf[i] = right[i] * hf[0] + fwd[i] * (-hf[2]) + up[i] * hf[1];
        nu[i] = right[i] * hu[0] + fwd[i] * (-hu[2]) + up[i] * hu[1];
    }
    if (!Norm(nf) || !Norm(nu)) return;
    memcpy(g_lastLook, nf, sizeof g_lastLook); g_lastLookOk = true;   // usar item do inventario: olhar da cabeca
    float m[16]; if (!LookAtRH(pos, nf, nu, m)) return;
    void* pView = nullptr; if (!ReadFloats(cam, 0x114, (float*)&pView, 1) || !pView) return;
    if (!WriteFloats(pView, 0, m, 16)) return;
    if (g_headAim) { WriteFloats(cam, 0x10, nf, 3); WriteFloats(cam, 0x28, nu, 3); }
    ((Frustum_t)0x434c30)(cam, nullptr);
    if (g_headNode) PatchNode(node, f0, u0, nf, nu);
    g_usedPose = h; g_usedTanH = g_playerTanH; g_usedTanV = g_playerTanV;
    // fase 7b: bracos nos controles, no mesmo referencial (e altura filtrada) com que os olhos sao desenhados
    float eyePos[3]; memcpy(eyePos, pos, sizeof pos);
    BobFilter(eyePos);
    AdjustHeight(); eyePos[2] += g_eyeOffCm * g_worldScale / 100.0f;
    if (doorprobe::Enabled() || handuse::Enabled()) {   // interacao pela mao (7d) e sonda: controles no mundo, mesma conta dos olhos
        float ref[3], hw[2][3] = {}; bool hok[2]; vr::RefPos(ref);
        BodyFrame b{}; b.refYaw = refYaw; memcpy(b.right, right, sizeof right); memcpy(b.fwd, fwd, sizeof fwd); memcpy(b.up, up, sizeof up);
        for (int k = 0; k < 2; ++k) {
            const float* p = st.hand[k].p; const float d[3] = {p[0] - ref[0], p[1] - ref[1], p[2] - ref[2]}; float o[3];
            hok[k] = st.hand[k].valid; XrToGame(b, d, o); for (int i = 0; i < 3; ++i) hw[k][i] = eyePos[i] + o[i] * g_worldScale;
        }
        doorprobe::OnFrame(eyePos, hw, hok);
        { const int sh = arms::SupportHand(); if (sh >= 0) hok[sh] = false; }   // 7c: mao de apoio presa na arma nao interage com o mundo
        handuse::Body hb; memcpy(hb.pos, eyePos, sizeof eyePos); memcpy(hb.fwd, fwd, sizeof fwd); memcpy(hb.right, right, sizeof right);
        handuse::OnFrame(hw, hok, arms::GunHand(), arms::Adjusting(), hb);
    }
    if (arms::Enabled()) {
        arms::Frame af; af.st = st; af.refYaw = refYaw; vr::RefPos(af.refPos); af.scale = g_worldScale;
        memcpy(af.right, right, sizeof right); memcpy(af.fwd, fwd, sizeof fwd); memcpy(af.up, up, sizeof up); memcpy(af.pos, eyePos, sizeof eyePos);
        arms::OnFrame(af); g_armsCam = cam;
        melee::OnFrame(af);
    }
    LampFrame(st);
    wheel::Frame(st);
    // estereo: guarda o referencial deste frame para desenhar cada olho em H_Scene
    if (g_stereoOn && g_stereoHooks && projStereo && st.eyesValid) {
        BodyFrame& b = g_frame; b.cam = cam; b.st = st; b.refYaw = refYaw; vr::RefPos(b.refPos); b.tanH = g_projTanH; b.tanV = g_projTanV;
        memcpy(b.right, right, sizeof right); memcpy(b.fwd, fwd, sizeof fwd); memcpy(b.up, up, sizeof up); memcpy(b.pos, eyePos, sizeof eyePos);
        b.valid = true;
    }
    static unsigned n = 0;
    if ((n++ % 300) == 0) {
        float yaw = std::atan2(-hf[0], -hf[2]) * 57.2958f, pitch = std::asin(hf[1]) * 57.2958f;
        Log("Cabeca: yaw rel=%.1f pitch=%.1f | ref=%.1f | fwd jogo(%.2f %.2f %.2f) -> cam(%.2f %.2f %.2f) fov=%.1f", yaw, pitch, vr::RefYaw() * 57.2958f, f0[0], f0[1], f0[2], nf[0], nf[1], nf[2], g_lastFov);
    }
    (void)v;
}

static void __fastcall H_UpdView(void* self, void* edx) {
    if (g_headNode) RestoreNode();
    // Fase 5b: a camera pode so chamar SetProjection uma vez (ex.: camera de cutscene criada antes de tomar a tela).
    // Se o modo (painel = projecao do jogo; fora = a nossa) nao bate com a projecao aplicada, refaz com o ultimo pedido do jogo.
    bool reproj = false;
    if (g_headTrack && vr::Active() && !g_fovOverride) {
        void* node = nullptr; ReadFloats(self, 0x120, (float*)&node, 1);
        if (node) {
            bool panel = g_panelFrame = PanelNow(); float f0 = 0, a0 = 0; bool gp = false;
            EnterCriticalSection(&g_lock); if (CamStat* c = Stat(self)) { f0 = c->fov0; a0 = c->asp0; gp = c->gameProj; } LeaveCriticalSection(&g_lock);
            if (f0 > 0 && panel != gp) {
                static int l = 0; if (l++ < 40) Log("Painel: projecao da camera %p refeita (%s, fov do jogo %.1f aspecto %.3f)", self, panel ? "do jogo" : "VR", f0, a0);
                H_SetProj(self, edx, f0, a0); reproj = true;
            }
        }
    }
    o_UpdView(self, edx);
    armprobe::OnUpdateView(self);                   // fase 7a (so log; desligada por padrao)
    if (reproj && g_panelFrame) ((Frustum_t)0x434c30)(self, nullptr);
    EnterCriticalSection(&g_lock);
    CamStat* s = Stat(self);
    unsigned tot = 0;
    if (s) { ++s->updates; ++s->totalUpdates; tot = s->totalUpdates; }
    g_sawUpdateView = true; g_uvThisFrame = true; Tr("UV(%p) ", self);
    LeaveCriticalSection(&g_lock);
    if (g_headTrack && vr::Active()) ApplyHead(self, tot);
}

// ---------------------------------------------------------------- estereo (fase 4)
// HfeScene::Render 0x45b1e0 (thiscall, 1 arg: device da engine). Camera em this+0x10; view/proj relidas pelos getters a cada chamada.
typedef void(__fastcall* Scene_Render_t)(void* scene, void* edx, void* dev); static Scene_Render_t o_SceneRender;
// Wrapper de Present da engine 0x457040 (thiscall, 4 args); device D3D9 em this+0x68. Chamado por um objeto da lista da cena.
typedef HRESULT(__fastcall* DevPresent_t)(void* self, void* edx, void* a, void* b, void* c, void* d); static DevPresent_t o_DevPresent;
// Texturas dinamicas de personagens 0x49b070 (thiscall, 2 args): basta uma vez por frame.
typedef int(__fastcall* DynTex_t)(void* self, void* edx, void* dev, void* a); static DynTex_t o_DynTex;
// Converte a rampa de gamma (bytes -> 16 bits) logo antes de toda chamada do jogo a SetGammaRamp (0x4be240, cdecl).
typedef void(__cdecl* Ramp_t)(void* ramp); static Ramp_t o_Ramp;
static volatile BYTE* const kWaterToggle = (volatile BYTE*)0x8b2d78;   // agua (0x5d8600) alterna reflexo/superficie a cada chamada

static void __cdecl H_Ramp(void* ramp) { o_Ramp(ramp); vr::SetGammaRamp((const D3DGAMMARAMP*)ramp); }
static int __fastcall H_DynTex(void* self, void* edx, void* dev, void* a) { if (g_pass == 2) return 0; return o_DynTex(self, edx, dev, a); }

static HRESULT __fastcall H_DevPresent(void* self, void* edx, void* a, void* b, void* c, void* d) {
    if (g_pass) {
        IDirect3DDevice9* dev = nullptr; ReadFloats(self, 0x68, (float*)&dev, 1);
        // O cursor do jogo e desenhado por 0x404f40 dentro deste wrapper, depois da nossa captura: com menu ativo, desenha antes.
        // (0x6c7ff8 != 0 = imagem unica pendente que 0x404f40 consome e zera: nao mexe.)
        if (input::MenuActive() && *(volatile BYTE*)0x6c7ffc && !*(void* volatile*)0x6c7ff8) ((void(__cdecl*)(void*))0x404f40)(self);
        { const double t0 = g_perfLog ? PerfNow() : 0;
          g_eyeOk[g_passEye] = dev && vr::CaptureEye(dev, g_passEye);
          if (g_perfLog) { const double d = PerfNow() - t0; g_pf.cap += d; g_pfInner += d; } }
        { static int k = 0; float vm[16]; void* pv = nullptr;
          if (k < 6 && ReadFloats(g_frame.cam, 0x114, (float*)&pv, 1) && pv && ReadFloats(pv, 0, vm, 16)) { ++k; Log("Present na passada %d (olho %d): view linha3 = %.2f %.2f %.2f | col0 = %.3f %.3f %.3f", g_pass, g_passEye, vm[12], vm[13], vm[14], vm[0], vm[4], vm[8]); } }
        if (g_pass == 1) {                    // 1o olho: so captura; o Present (e o gamma/limitador do patch HD) fica para o 2o
            if (dev) {                        // o 2o olho comeca de cor/profundidade limpas mesmo se a lista da cena nao limpar
                IDirect3DSurface9 *rt = nullptr, *ds = nullptr; DWORD f = D3DCLEAR_TARGET; D3DVIEWPORT9 vp0, vp;
                if (SUCCEEDED(dev->GetDepthStencilSurface(&ds)) && ds) {
                    D3DSURFACE_DESC dd; ds->GetDesc(&dd); f |= D3DCLEAR_ZBUFFER;
                    if (dd.Format == D3DFMT_D24S8 || dd.Format == (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z') || dd.Format == D3DFMT_D24X4S4 || dd.Format == D3DFMT_D15S1 || dd.Format == D3DFMT_D24FS8) f |= D3DCLEAR_STENCIL;
                    ds->Release();
                }
                if (SUCCEEDED(dev->GetRenderTarget(0, &rt)) && rt) {
                    D3DSURFACE_DESC rd; rt->GetDesc(&rd); rt->Release();
                    dev->GetViewport(&vp0); vp = {0, 0, rd.Width, rd.Height, 0, 1}; dev->SetViewport(&vp);
                    dev->Clear(0, nullptr, f, 0xff000000, 1.0f, 0);
                    dev->SetViewport(&vp0);
                }
            }
            // O Present da engine (pulado aqui) esquece o cache de texturas/estagios do device (self); sem isto so o 1o olho comeca com o cache vazio.
            // Mesmos campos e valores do trecho final de 0x457040.
            if (g_eyeCacheReset) {
                BYTE* s = (BYTE*)self;
                memset(s + 0x270, 0xff, 0x180 * 4); memset(s + 0x8ac, 0, 8 * 4); memset(s + 0xddc, 0, 6 * 4); memset(s + 0xdf4, 0, 4 * 4); memset(s + 0x148c, 0, 0x10 * 4);
            }
            return 0;
        }
    }
    return o_DevPresent(self, edx, a, b, c, d);
}

// ---------------------------------------------------------------- fase 8b: lanterna (so visual)
// Estado: o usuario liga/desliga pelo clique do analogico ([Light] LanternButton); com arma de duas maos (8g) o feixe sai do ponto de apoio, na direcao do cano, sem modelo.
static int g_lampCfg = 0, g_lampBtn = -1; static bool g_lampUser = false, g_lampSeen = false, g_lampOn = false; static unsigned g_lampLast = 0; static int g_lampHand = 0;
static bool g_lampTwo = false;   // 8g: arma de duas maos, feixe no cano (arms::LampRay)
static float g_lampCone[2] = {20, 35}, g_lampRange = 10, g_lampOffset = 0.06f; static int g_lampModel = 1; static float g_lampUp = 0, g_lampFwd = 0, g_lampPalm = 0.025f;   // (m) deslocamento do modelo: cima da mao / frente (so o modelo; o feixe nao muda)
//   // modelo deslocado (m) no eixo "cima" da mao; negativo = para baixo, para dentro do punho
static unsigned g_passSerial = 0, g_lampPassDrawn = 0;   // 8c: contador de passadas estereo; ultima passada em que a lanterna foi desenhada na cena
static unsigned LampPresses() { vr::Pad pd; return g_lampBtn >= 0 && vr::GetPad(&pd) ? pd.presses[g_lampBtn] : g_lampLast; }
// Fora do gameplay: cliques no menu nao ligam a lanterna depois.
static void LampSync() { if (g_lampCfg) { g_lampLast = LampPresses(); g_lampSeen = true; } }
static void LampFrame(const vr::Stereo& st) {
    if (!g_lampCfg) { g_lampOn = false; return; }
    vr::Pad pd;
    if (g_lampBtn >= 0 && vr::GetPad(&pd)) {
        const unsigned n = pd.presses[g_lampBtn]; if (!g_lampSeen) { g_lampLast = n; g_lampSeen = true; }
        const unsigned d = n - g_lampLast; g_lampLast = n;
        if (d && pd.focused && !input::MenuActive()) {
            { g_lampUser = !g_lampUser; Log("Lanterna: %s", g_lampUser ? "LIGADA" : "desligada"); vr::Haptic(g_lampHand, 0.35f, 0.05f); }
        }
    }
    g_lampHand = arms::LeftHanded() ? 1 : 0;      // a mao livre: a oposta da arma
    g_lampTwo = arms::TwoHanded(); float mp[3], md[3];
    const bool on = g_lampUser && (g_lampTwo ? arms::LampRay(mp, md) : st.hand[g_lampHand].valid);
    if (on != g_lampOn) Log("Lanterna: feixe %s (%s, arma ID %d)", on ? "aceso" : "apagado", g_lampTwo ? "no cano" : g_lampHand ? "mao direita" : "mao esquerda", arms::WeaponId());
    g_lampOn = on; arms::SetHold(on && g_lampModel && !g_lampTwo ? g_lampHand : -1);
}
// Roda de armas (wheel.cpp): liga/desliga sem trocar a arma
bool LanternOn() { return g_lampUser; }
bool LanternToggle() {
    if (g_lampCfg) { g_lampUser = !g_lampUser; vr::Haptic(arms::LeftHanded() ? 1 : 0, 0.35f, 0.05f); }
    return g_lampUser;
}
// Constantes do feixe de cada olho (espaco do olho, unidades do jogo) + dados da projecao para ler o INTZ. Mesma amostra dos olhos.
static void LampEyes(void* cam) {
    float p22 = 0, p32 = 0, pm[16]; void* pProj = nullptr;
    if (ReadFloats(cam, 0x110, (float*)&pProj, 1) && pProj && ReadFloats(pProj, 0, pm, 16)) { p22 = pm[10]; p32 = pm[14]; }
    static bool logged = false; if (!logged && p22 != 0) { logged = true; Log("Luz: projecao _33=%.6f _43=%.4f -> near %.2f far %.1f", p22, p32, p32 / p22, p32 / (p22 + 1)); }
    for (int e = 0; e < 2; ++e) {
        vr::EyeLight el{}; el.tanH = g_frame.tanH; el.tanV = g_frame.tanV; el.p22 = p22; el.p32 = p32;
        float tp[3], td[3];
        if (g_lampOn && (!g_lampTwo || arms::LampRay(tp, td))) {
            lightmath::Beam b; const vr::HandPose& h = g_frame.st.hand[g_lampHand]; const vr::EyeView& ev = g_frame.st.eye[e];
            float mp[3], md[3]; const bool mount = g_lampTwo && arms::LampRay(mp, md);
            if (mount) lightmath::ForEyeRay(ev.q, ev.p, mp, md, g_worldScale, 0, g_lampCone[0], g_lampCone[1], g_lampRange, &b);
            else lightmath::ForEye(ev.q, ev.p, h.p, h.aimQ, g_worldScale, g_lampOffset, g_lampCone[0], g_lampCone[1], g_lampRange, &b);
            if (g_lampModel && !g_lampTwo) { el.model = true; el.unit = g_worldScale; el.lensT = g_lampOffset + g_lampFwd; lightmath::HandFrame(ev.q, ev.p, h.p, h.aimQ, g_worldScale, el.mp, el.mx, el.my);
                const float side = (g_lampHand == 1 ? -1.0f : 1.0f) * g_lampPalm;   // normal da palma: mao direita olha para a esquerda do controle (-x), a esquerda para a direita
                for (int j = 0; j < 3; ++j) el.mp[j] += (el.my[j] * g_lampUp + el.mx[j] * side) * g_worldScale; }
            el.on = true; memcpy(el.pos, b.pos, sizeof el.pos); memcpy(el.dir, b.dir, sizeof el.dir); el.cosIn = b.cosIn; el.cosOut = b.cosOut; el.invRange = b.invRange;
            static int k = 0; if (k < 4) { ++k; Log("Lanterna olho %d: pos(%.1f %.1f %.1f) dir(%.3f %.3f %.3f) cos %.3f/%.3f alcance %.0f u", e, b.pos[0], b.pos[1], b.pos[2], b.dir[0], b.dir[1], b.dir[2], b.cosIn, b.cosOut, 1 / b.invRange); }
        }
        vr::SetEyeLight(e, &el);
        if (e == 1) shadow::SetLight(el.on, el.pos, el.dir, el.cosOut, el.invRange, g_worldScale);   // 8e-3: o mapa de sombras sai da 1a passada (olho 1)
    }
}

// Estado da camera que cada olho muda; salvo antes das passadas e devolvido depois (o jogo continua vendo a cabeca)
struct CamSave { float pos[3], fwd[3], up[3], view[16], planes[16]; };
static bool SaveCam(void* cam, void* pView, CamSave& s) {
    return ReadFloats(cam, 0x04, s.pos, 3) && ReadFloats(cam, 0x10, s.fwd, 3) && ReadFloats(cam, 0x28, s.up, 3) && ReadFloats(pView, 0, s.view, 16) && ReadFloats(cam, 0xb0, s.planes, 16);
}
static void LoadCam(void* cam, void* pView, const CamSave& s) {
    WriteFloats(cam, 0x04, s.pos, 3); WriteFloats(cam, 0x10, s.fwd, 3); WriteFloats(cam, 0x28, s.up, 3); WriteFloats(pView, 0, s.view, 16); WriteFloats(cam, 0xb0, s.planes, 16);
}
// Camera no olho e: posicao = no do jogo + deslocamento do olho desde o recentrar (escala WorldScale); orientacao = do olho.
static bool SetEye(void* cam, void* pView, int e) {
    const BodyFrame& b = g_frame; const vr::EyeView& ev = b.st.eye[e];
    float rel[3] = {ev.p[0] - b.refPos[0], ev.p[1] - b.refPos[1], ev.p[2] - b.refPos[2]}, d[3], pos[3];
    XrToGame(b, rel, d);
    for (int i = 0; i < 3; ++i) pos[i] = b.pos[i] + d[i] * g_worldScale;
    const float fz[3] = {0, 0, -1}, uy[3] = {0, 1, 0}; float hf[3], hu[3], nf[3], nu[3], m[16];
    QRot(ev.q, fz, hf); QRot(ev.q, uy, hu); XrToGame(b, hf, nf); XrToGame(b, hu, nu);
    if (!Norm(nf) || !Norm(nu) || !LookAtRH(pos, nf, nu, m)) return false;
    WriteFloats(pView, 0, m, 16); WriteFloats(cam, 0x04, pos, 3); WriteFloats(cam, 0x10, nf, 3); WriteFloats(cam, 0x28, nu, 3);
    ((Frustum_t)0x434c30)(cam, nullptr);    // planos do frustum em espaco de mundo (culling por olho)
    static int logged = 0;
    if (logged < 4) { ++logged; Log("Olho %d: pos(%.1f %.1f %.1f) base(%.1f %.1f %.1f) desloc(%.1f %.1f %.1f) fwd(%.3f %.3f %.3f)", e, pos[0], pos[1], pos[2], b.pos[0], b.pos[1], b.pos[2], d[0] * g_worldScale, d[1] * g_worldScale, d[2] * g_worldScale, nf[0], nf[1], nf[2]); }
    return true;
}

static void __fastcall H_SceneRender(void* scene, void* edx, void* dev) {
    void* cam = nullptr; ReadFloats(scene, 0x10, (float*)&cam, 1);
    if (!g_pass && cam && cam == g_armsCam) { g_armsCam = nullptr; arms::BeforeRender(); }
    if (g_pass || !g_frame.valid || !cam || cam != g_frame.cam) { o_SceneRender(scene, edx, dev); return; }
    g_frame.valid = false;                   // uma passada estereo por frame
    void* pView = nullptr; CamSave save;
    if (!ReadFloats(cam, 0x114, (float*)&pView, 1) || !pView || !SaveCam(cam, pView, save)) { o_SceneRender(scene, edx, dev); return; }
    memcpy(g_passEyes, g_frame.st.eye, sizeof g_passEyes); g_passTanH = g_frame.tanH; g_passTanV = g_frame.tanV;
    g_eyeOk[0] = g_eyeOk[1] = false;
    LampEyes(cam);
    const BYTE water = *kWaterToggle;
    for (int k = 0; k < 2; ++k) {
        int e = k == 0 ? 1 : 0;              // direito primeiro: o monitor fica com o esquerdo
        if (k == 1) *kWaterToggle = water;   // os dois olhos veem a agua no mesmo estado (reflexo/superficie)
        if (!SetEye(cam, pView, e)) { LoadCam(cam, pView, save); ((Frustum_t)0x434c30)(cam, nullptr); }
        g_pass = k + 1; g_passEye = e; ++g_passSerial;
        { float v[16], pm[16]; void* pProj = nullptr;   // fase 8e-1: vista-projecao da passada para a sonda (so copia)
          const bool ok = ReadFloats(pView, 0, v, 16) && ReadFloats(cam, 0x110, (float*)&pProj, 1) && pProj && ReadFloats(pProj, 0, pm, 16);
          albedo::SetPassCamera(g_pass, e, ok ? v : nullptr, ok ? pm : nullptr); shadow::SetPassCamera(g_pass, e, ok ? v : nullptr, ok ? pm : nullptr); }
        const double t0 = g_perfLog ? PerfNow() : 0; g_pfInner = 0;
        o_SceneRender(scene, edx, dev);
        if (g_perfLog) g_pf.scene[k] += PerfNow() - t0 - g_pfInner;   // sem a captura, o mod e o Present que acontecem dentro da passada
    }
    g_pass = 0;
    skyprobe::EndFrame();
    LoadCam(cam, pView, save);
}

// ---------------------------------------------------------------- D3D9
typedef HRESULT(STDMETHODCALLTYPE* Present_t)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
typedef HRESULT(STDMETHODCALLTYPE* CreateDevice_t)(IDirect3D9*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*, IDirect3DDevice9**);
typedef IDirect3D9*(WINAPI* Create9_t)(UINT);
static Present_t o_Present; static CreateDevice_t o_CreateDevice; static Create9_t o_Create9;
static bool g_presentHooked = false, g_createDeviceHooked = false;

typedef HRESULT(STDMETHODCALLTYPE* Scene_t)(IDirect3DDevice9*);
static Scene_t o_BeginScene, o_EndScene;
static unsigned g_bsInFrame = 0, g_loggedFrames = 0;
static HMODULE g_exe = nullptr;

static void LogStack(const char* tag, void* const* fr, int n) {
    char line[600]; int o = 0;
    DWORD base = (DWORD)g_exe;
    for (int i = 0; i < n && o < 560; ++i) {
        DWORD a = (DWORD)fr[i];
        if (a >= base && a < base + 0x4e0000) o += snprintf(line + o, sizeof line - o, "exe+%05x ", a - base);
        else o += snprintf(line + o, sizeof line - o, "%08x ", a);
    }
    Log("  %s: %s", tag, line);
}
// Varredura heuristica da pilha: o exe nao usa frame pointers, entao CaptureStackBackTrace para cedo.
// Aceita valores que apontam para .text do exe logo depois de uma instrucao CALL.
static void ScanStack(const char* tag, void* sp) {
    DWORD base = (DWORD)g_exe, lo = base + 0x1000, hi = base + 0x228000;
    DWORD* p = (DWORD*)sp; char line[700]; int o = 0, found = 0;
    for (int i = 0; i < 2048 && found < 16 && o < 640; ++i) {
        DWORD v; __try { v = p[i]; } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
        if (v < lo || v >= hi) continue;
        const BYTE* c = (const BYTE*)v;
        if (c[-5] == 0xE8 || c[-2] == 0xFF || c[-3] == 0xFF || c[-6] == 0xFF) { o += snprintf(line + o, sizeof line - o, "+%05x(%d) ", v - base, i); ++found; }
    }
    Log("  %s: %s", tag, line);
}
static HRESULT STDMETHODCALLTYPE H_BeginScene(IDirect3DDevice9* d) {
    ++g_bsInFrame; g_draws = 0; if (g_perfLog && g_pass) ++g_pf.scenes[g_pass - 1];
    if (g_tracing) { char t[40]; snprintf(t, sizeof t, "BeginScene #%u ret=+%05x", g_bsInFrame, (unsigned)((DWORD)_ReturnAddress() - (DWORD)g_exe)); ScanStack(t, _AddressOfReturnAddress()); Tr("BS "); }
    return o_BeginScene(d);
}
static HRESULT STDMETHODCALLTYPE H_EndScene(IDirect3DDevice9* d) { Tr("ES[draws=%u] ", g_draws); if (g_tracing) { char t[40]; snprintf(t, sizeof t, "EndScene ret=+%05x", (unsigned)((DWORD)_ReturnAddress() - (DWORD)g_exe)); ScanStack(t, _AddressOfReturnAddress()); } return o_EndScene(d); }
typedef HRESULT(STDMETHODCALLTYPE* Draw_t)(IDirect3DDevice9*, ...);
static HRESULT(STDMETHODCALLTYPE* o_DIP)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
static HRESULT(STDMETHODCALLTYPE* o_DP)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);
static HRESULT STDMETHODCALLTYPE H_DIP(IDirect3DDevice9* d, D3DPRIMITIVETYPE t, INT b, UINT mi, UINT nv, UINT si, UINT pc) {
    ++g_draws; DWORD c = D3DCULL_NONE; if (g_perfLog && g_pass) ++g_pf.draws[g_pass - 1];
    const bool mir = arms::MirroredDraw(); HRESULT hr; bool flipped = false;
    if (g_pass) skyprobe::Before(d, g_passEye);
    DWORD skyCull = D3DCULL_NONE;
    // Ceu so no olho direito: na 2a passada o device chega ao ceu com CULLMODE=CCW (o cache da engine acha que ja e NONE e nao reenvia);
    // a cupula e vista por dentro, entao e toda descartada. Forca NONE so no desenho do ceu e devolve.
    if (g_pass == 2 && !mir && SUCCEEDED(d->GetRenderState(D3DRS_CULLMODE, &skyCull)) && skyCull != D3DCULL_NONE && albedo::IsSky(d)) {
        d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE); hr = o_DIP(d, t, b, mi, nv, si, pc); d->SetRenderState(D3DRS_CULLMODE, skyCull);
    } else if (!mir) hr = o_DIP(d, t, b, mi, nv, si, pc);
    else {
        const bool read = SUCCEEDED(d->GetRenderState(D3DRS_CULLMODE, &c)); arms::CullResult(!read ? 2 : c == D3DCULL_NONE ? 1 : 0);
        if (!read || c == D3DCULL_NONE) hr = o_DIP(d, t, b, mi, nv, si, pc);
        else {
            flipped = true; d->SetRenderState(D3DRS_CULLMODE, c == D3DCULL_CW ? D3DCULL_CCW : D3DCULL_CW);   // devolvido em seguida: a engine guarda o estado em cache
            hr = o_DIP(d, t, b, mi, nv, si, pc); d->SetRenderState(D3DRS_CULLMODE, c);
        }
    }
    if (g_pass) skyprobe::After();
    // fase 8c: a lanterna entra na passada da cena logo depois do primeiro desenho dos bracos (mesmo depth e camera da mao); uma vez por passada
    if (g_pass && g_lampOn && g_lampPassDrawn != g_passSerial && arms::OwnDraw()) { g_lampPassDrawn = g_passSerial; vr::DrawLampInPass(d, g_passEye); }
    if (g_pass) albedo::AfterDraw(d, g_passSerial, g_passEye, true, flipped, t, b, mi, nv, si, pc);   // fase 8d-1/8e-2: cenario, NPCs e moveis repetidos no buffer de cor da textura
    return hr;
}
static HRESULT STDMETHODCALLTYPE H_DP(IDirect3DDevice9* d, D3DPRIMITIVETYPE t, UINT sv, UINT pc) {
    ++g_draws; if (g_perfLog && g_pass) ++g_pf.draws[g_pass - 1]; const HRESULT hr = o_DP(d, t, sv, pc);
    if (g_pass) albedo::AfterDraw(d, g_passSerial, g_passEye, false, false, t, 0, 0, 0, sv, pc);
    return hr;
}

static unsigned g_frames = 0; static DWORD g_lastReport = 0; static unsigned g_reports = 0; static bool g_sharedTested = false; static unsigned g_totalFrames = 0;

static void SharedTextureTest(IDirect3DDevice9* dev);

static HRESULT STDMETHODCALLTYPE H_Present(IDirect3DDevice9* dev, const RECT* a, const RECT* b, HWND w, const RGNDATA* c) {
    if (g_tracing) { Tr("PRESENT"); Log("TRACE frame %u: %s", g_traceDone, g_trace); ++g_traceDone; g_tracing = false; }
    bool gameplay = g_uvThisFrame && g_usedPose.valid;
    const bool camLive = g_uvThisFrame && g_camSeen;    // capturado antes de zerar os dois
    // controles: camera do jogador vista (mesmo com painel de menu, senao o modo menu se prenderia) e fora de cutscene
    input::SetGameplay(g_uvThisFrame && g_camSeen && !(g_panelCut && CutsceneActive()));
    g_camSeen = false;
    if (!gameplay) LampSync();
    if (g_uvThisFrame) { ++g_gameFrames; g_uvThisFrame = false; } 
    g_traceLen = 0; g_trace[0] = 0; g_bsInFrame = 0;
    if (g_gameFrames >= 600 && g_traceDone < 3) g_tracing = true;
    ++g_frames; ++g_totalFrames;
    subs::OnFrame(!gameplay);
    if (vr::Active()) {
        vr::FrameInfo fi{}; fi.gameplay = gameplay; fi.panelHold = camLive && g_panelFrame; fi.pose = g_usedPose; fi.fovV = g_lastFov;
        fi.stereo = g_pass == 2 && g_eyeOk[0] && g_eyeOk[1];   // Present real dentro da 2a passada, com os dois olhos capturados
        fi.tanH = g_usedTanH; fi.tanV = g_usedTanV;
        if (fi.stereo) { memcpy(fi.eyes, g_passEyes, sizeof fi.eyes); fi.tanH = g_passTanH; fi.tanV = g_passTanV; }
        const double t0 = g_perfLog ? PerfNow() : 0;
        vr::OnPresent(dev, fi);
        if (g_perfLog) { const double d = PerfNow() - t0; g_pf.mod += d; g_pfInner += d; if (fi.stereo) ++g_pf.stereo; }
    }
    if (g_perfLog) {
        const double t = PerfNow();
        if (g_pfLastPresent > 0) { const double d = t - g_pfLastPresent; g_pf.frame += d; if (d > g_pf.frameMax) g_pf.frameMax = d; ++g_pf.n; }
        g_pfLastPresent = t;
    }
    g_usedPose.valid = false;
    if (g_exProbe && !g_sharedTested && g_totalFrames >= 120) { g_sharedTested = true; SharedTextureTest(dev); }
    DWORD now = GetTickCount();
    if (!g_lastReport) g_lastReport = now;
    if (now - g_lastReport >= 1000) {
        EnterCriticalSection(&g_lock);
        bool dumpM = (g_reports++ % 5) == 0;
        Log("--- 1s: %u Present | cameras vistas: %d", g_frames, g_camCount);
        for (int i = 0; i < g_camCount; ++i) {
            CamStat& s = g_cams[i];
            if (!s.updates && !s.projSec) continue;
            float proj[2] = {0, 0}, pos[3] = {0, 0, 0}, fwd[3] = {0, 0, 0}, ptrs[4] = {0, 0, 0, 0}, vm[16] = {0}, pm[16] = {0};
            ReadFloats(s.self, 0x48, proj, 2); ReadFloats(s.self, 0x04, pos, 3); ReadFloats(s.self, 0x10, fwd, 3);
            void *pProj = nullptr, *pView = nullptr, *node = nullptr; float far_ = 0;
            ReadFloats(s.self, 0x110, (float*)&pProj, 1); ReadFloats(s.self, 0x114, (float*)&pView, 1);
            ReadFloats(s.self, 0x120, (float*)&node, 1); ReadFloats(s.self, 0x164, &far_, 1);
            if (!dumpM) { Log("  cam %p: view-updates/s=%u setProj/s=%u fov=%.2f pos(%.1f %.1f %.1f) fwd(%.3f %.3f %.3f)", s.self, s.updates, s.projSec, proj[0], pos[0], pos[1], pos[2], fwd[0], fwd[1], fwd[2]); s.updates = 0; s.projSec = 0; continue; }
            if (pView) ReadFloats(pView, 0, vm, 16);
            if (pProj) ReadFloats(pProj, 0, pm, 16);
            Log("  cam %p: view-updates/s=%u setProj/s=%u | fov=%.2f aspect=%.4f far=%.0f | node=%p | pos(%.1f %.1f %.1f) fwd(%.3f %.3f %.3f)",
                s.self, s.updates, s.projSec, proj[0], proj[1], far_, node, pos[0], pos[1], pos[2], fwd[0], fwd[1], fwd[2]);
            Log("     view[%p]: %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f", pView,
                vm[0], vm[1], vm[2], vm[3], vm[4], vm[5], vm[6], vm[7], vm[8], vm[9], vm[10], vm[11], vm[12], vm[13], vm[14], vm[15]);
            Log("     proj[%p]: %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f", pProj,
                pm[0], pm[1], pm[2], pm[3], pm[4], pm[5], pm[6], pm[7], pm[8], pm[9], pm[10], pm[11], pm[12], pm[13], pm[14], pm[15]);
            s.updates = 0; s.projSec = 0;
        }
        LeaveCriticalSection(&g_lock);
        g_frames = 0; g_lastReport = now;
        if (g_perfLog && g_pf.n) {
            const PerfAcc& p = g_pf; const double n = p.n, other = (p.frame - p.scene[0] - p.scene[1] - p.cap - p.mod - p.pres) / n;
            Log("Perf: %u quadros (%u estereo) | quadro med %.1f max %.1f ms | cena 1a %.1f 2a %.1f | captura %.1f | mod %.1f | Present %.1f | resto %.1f | desenhos/quadro %u+%u, BeginScene %u+%u | clock app %d | corte %d | giro corpo %u, base corpo/casada/camera %u/%u/%u (camera fora do corpo > 0,5 grau %u, max %.1f graus)",
                p.n, p.stereo, p.frame / n, p.frameMax, p.scene[0] / n, p.scene[1] / n, p.cap / n, p.mod / n, p.pres / n, other,
                p.draws[0] / p.n, p.draws[1] / p.n, p.scenes[0] / p.n, p.scenes[1] / p.n, vr::BridgePerfLevel(), cull::State(), p.rot, p.base[0], p.base[1], p.base[2], p.f0Bad, p.f0Max);
        }
        g_pf = PerfAcc();
    }
    const double tp = g_perfLog ? PerfNow() : 0;
    const HRESULT hr = o_Present(dev, a, b, w, c);
    if (g_perfLog) { const double d = PerfNow() - tp; g_pf.pres += d; g_pfInner += d; }
    return hr;
}

static void SharedTextureTest(IDirect3DDevice9* dev) {
    IDirect3DDevice9Ex* ex = nullptr;
    HRESULT q = dev->QueryInterface(__uuidof(IDirect3DDevice9Ex), (void**)&ex);
    Log("Probe: QueryInterface(IDirect3DDevice9Ex) -> 0x%08lx", q);
    if (ex) ex->Release();
    IDirect3DDevice9On12* on12 = nullptr;
    q = dev->QueryInterface(__uuidof(IDirect3DDevice9On12), (void**)&on12);
    Log("Probe: QueryInterface(IDirect3DDevice9On12) -> 0x%08lx", q);
    if (on12) {
        ID3D12Device* d12 = nullptr;
        HRESULT h = on12->GetD3D12Device(__uuidof(ID3D12Device), (void**)&d12);
        Log("Probe: GetD3D12Device -> 0x%08lx dev=%p", h, d12);
        if (d12) d12->Release();
        on12->Release();
    }
    IDirect3DTexture9* tex = nullptr; HANDLE shared = nullptr;
    HRESULT hr = dev->CreateTexture(1024, 1024, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &tex, &shared);
    Log("Probe: CreateTexture RT/DEFAULT com handle compartilhado -> 0x%08lx handle=%p", hr, shared);
    if (tex) tex->Release();
}

typedef HRESULT(STDMETHODCALLTYPE* Reset_t)(IDirect3DDevice9*, D3DPRESENT_PARAMETERS*); static Reset_t o_Reset;
// Reset do device: o INTZ (fase 8b) tem de ser solto antes e refeito depois, senao o D3D9 volta ao depth automatico.
static HRESULT STDMETHODCALLTYPE H_Reset(IDirect3DDevice9* dev, D3DPRESENT_PARAMETERS* pp) {
    Log("Reset do device chamado (%ux%u)", pp ? pp->BackBufferWidth : 0, pp ? pp->BackBufferHeight : 0);
    albedo::Release(); shadow::Release();
    const bool had = vr::ReleaseGameDepth(dev);
    if (pp && vr::Active() && GetPrivateProfileIntA("Light", "ForceNoMSAA", 0, g_ini.c_str())) { pp->MultiSampleType = D3DMULTISAMPLE_NONE; pp->MultiSampleQuality = 0; }
    HRESULT hr = o_Reset(dev, pp);
    Log("Reset -> 0x%08lx", hr);
    if (had && SUCCEEDED(hr)) vr::CreateGameDepth(dev);
    return hr;
}

static HRESULT STDMETHODCALLTYPE H_CreateDevice(IDirect3D9* d3d, UINT ad, D3DDEVTYPE t, HWND hw, DWORD fl, D3DPRESENT_PARAMETERS* pp, IDirect3DDevice9** out) {
    if (pp && vr::Active() && GetPrivateProfileIntA("Light", "ForceNoMSAA", 0, g_ini.c_str()) && pp->MultiSampleType != D3DMULTISAMPLE_NONE) {
        Log("CreateDevice: ForceNoMSAA, multisample %d -> 0", (int)pp->MultiSampleType); pp->MultiSampleType = D3DMULTISAMPLE_NONE; pp->MultiSampleQuality = 0;
    }
    HRESULT hr = o_CreateDevice(d3d, ad, t, hw, fl, pp, out);
    Log("CreateDevice -> 0x%08lx | %ux%u windowed=%d", hr, pp ? pp->BackBufferWidth : 0, pp ? pp->BackBufferHeight : 0, pp ? pp->Windowed : -1);
    if (pp) Log("CreateDevice: AutoDepthStencil=%d fmt %d multisample=%d backbuffer fmt %d", (int)pp->EnableAutoDepthStencil, (int)pp->AutoDepthStencilFormat, (int)pp->MultiSampleType, (int)pp->BackBufferFormat);
    if (SUCCEEDED(hr) && out && *out) {
        void** vt = *(void***)(*out);
        if (vr::Active() && !o_BeginScene) { if (MH_CreateHook(vt[41], (void*)H_BeginScene, (void**)&o_BeginScene) == MH_OK) MH_EnableHook(vt[41]); Log("Hook BeginScene (device do jogo) %p", vt[41]); if (MH_CreateHook(vt[42], (void*)H_EndScene, (void**)&o_EndScene) == MH_OK) MH_EnableHook(vt[42]); if (MH_CreateHook(vt[82], (void*)H_DIP, (void**)&o_DIP) == MH_OK) MH_EnableHook(vt[82]); if (MH_CreateHook(vt[81], (void*)H_DP, (void**)&o_DP) == MH_OK) MH_EnableHook(vt[81]);
            if (GetPrivateProfileIntA("Light", "DepthINTZ", 0, g_ini.c_str())) { albedo::Init(g_ini.c_str()); albedo::InstallHooks(vt, o_DIP, o_DP); shadow::Init(g_ini.c_str(), o_DIP, o_DP); } }
        if (vr::Active() && GetPrivateProfileIntA("Light", "DepthINTZ", 0, g_ini.c_str())) { vr::CreateGameDepth(*out); albedo::ProbeFormats(*out); }   // 8e-1: formatos do mapa de sombras (so log)
        if (!g_presentHooked && MH_CreateHook(vt[17], (void*)H_Present, (void**)&o_Present) == MH_OK && MH_EnableHook(vt[17]) == MH_OK) { g_presentHooked = true; Log("Hook Present ok"); }
    }
    return hr;
}

static Create9_t o_Real9 = nullptr;
static bool g_realHooked = false;
// Detour no Direct3DCreate9 REAL do d3d9.dll: fica por dentro da cadeia do patch HD (que ainda hooka CreateDevice/Present)
static IDirect3D9* WINAPI H_Real9(UINT v) {
    typedef IDirect3D9*(WINAPI * Create9On12_t)(UINT, D3D9ON12_ARGS*, UINT);
    auto fn = (Create9On12_t)GetProcAddress(GetModuleHandleA("d3d9.dll"), "Direct3DCreate9On12");
    IDirect3D9* d = nullptr;
    if (fn) { D3D9ON12_ARGS a = {}; if (vr::Active()) vr::FillOn12Args(&a); else a.Enable9On12 = TRUE; d = fn(v, &a, 1); }
    Log("Probe: Direct3DCreate9On12 %s -> %p", fn ? "ok" : "ausente", d);
    return d ? d : o_Real9(v);
}

// Cria um device 9On12 descartavel so para descobrir os enderecos REAIS dos metodos (o patch HD so troca o vtable
// do device do jogo). Hookar o metodo real deixa nosso codigo POR DENTRO da cadeia do patch HD (gamma, limitador).
static bool HookRealDeviceMethods() {
    typedef IDirect3D9*(WINAPI * C_t)(UINT, D3D9ON12_ARGS*, UINT);
    auto fn = (C_t)GetProcAddress(GetModuleHandleA("d3d9.dll"), "Direct3DCreate9On12");
    if (!fn) return false;
    D3D9ON12_ARGS a = {}; vr::FillOn12Args(&a);
    IDirect3D9* d3d = fn(D3D_SDK_VERSION, &a, 1); if (!d3d) { Log("dummy: Direct3DCreate9On12 falhou"); return false; }
    HWND w = CreateWindowExA(0, "STATIC", "cocvr", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    D3DPRESENT_PARAMETERS pp = {}; pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = w; pp.BackBufferWidth = 64; pp.BackBufferHeight = 64; pp.BackBufferFormat = D3DFMT_UNKNOWN;
    IDirect3DDevice9* dev = nullptr;
    HRESULT hr = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, w, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &dev);
    bool ok = false;
    if (SUCCEEDED(hr) && dev) {
        void** vt = *(void***)dev;
        void *pPresent = vt[17], *pBegin = vt[41], *pEnd = vt[42];
        ok = MH_CreateHook(pPresent, (void*)H_Present, (void**)&o_Present) == MH_OK && MH_EnableHook(pPresent) == MH_OK;
        Log("dummy device: Present real=%p BeginScene=%p EndScene=%p -> hooks %s", pPresent, pBegin, pEnd, ok ? "ok" : "FALHOU");
        g_presentHooked = ok;
        if (ok && vr::Active() && GetPrivateProfileIntA("Light", "DepthINTZ", 0, g_ini.c_str()) && MH_CreateHook(vt[16], (void*)H_Reset, (void**)&o_Reset) == MH_OK) { MH_EnableHook(vt[16]); Log("dummy device: Reset real=%p hook ok", vt[16]); }
        dev->Release();
    } else Log("dummy device: CreateDevice 0x%08lx", hr);
    d3d->Release(); if (w) DestroyWindow(w);
    return ok;
}

static IDirect3D9* WINAPI H_Create9(UINT v) {
    if (g_vr && !g_realHooked && !vr::Active()) { if (vr::Init(g_ini.c_str())) g_exProbe = vr::Bridge() ? 0 : 3; else g_vr = 0; }   // ponte (Q3): sem as sondas/hooks do 9On12
    if (g_exProbe == 3 && !g_realHooked) {
        g_realHooked = true;
        void* real = (void*)GetProcAddress(GetModuleHandleA("d3d9.dll"), "Direct3DCreate9");
        MH_STATUS r = real ? MH_CreateHook(real, (void*)H_Real9, (void**)&o_Real9) : MH_ERROR_NOT_CREATED;
        if (r == MH_OK) r = MH_EnableHook(real);
        Log("Probe: detour no Direct3DCreate9 real -> %s", MH_StatusToString(r));
        if (vr::Active()) HookRealDeviceMethods();
    }
    IDirect3D9* d3d = o_Create9(v);
    Log("Direct3DCreate9(%u) -> %p", v, d3d);
    if (d3d && !g_createDeviceHooked) {
        void** vt = *(void***)d3d;
        if (MH_CreateHook(vt[16], (void*)H_CreateDevice, (void**)&o_CreateDevice) == MH_OK && MH_EnableHook(vt[16]) == MH_OK) { g_createDeviceHooked = true; Log("Hook CreateDevice ok"); }
    }
    return d3d;
}

// Troca o slot da IAT do exe para Direct3DCreate9 (mesma tecnica do patch HD; encadeia com ele)
bool PatchIat(const char* dll, const char* func, void* hook, void** orig) {
    BYTE* base = (BYTE*)GetModuleHandleA(nullptr);
    auto* dos = (IMAGE_DOS_HEADER*)base; auto* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (auto* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name; ++d) {
        if (_stricmp((char*)(base + d->Name), dll)) continue;
        auto* names = (IMAGE_THUNK_DATA*)(base + d->OriginalFirstThunk);
        auto* iat = (IMAGE_THUNK_DATA*)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            if (strcmp(((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, func)) continue;
            DWORD old; VirtualProtect(&iat->u1.Function, 4, PAGE_READWRITE, &old);
            *orig = (void*)iat->u1.Function; iat->u1.Function = (DWORD)hook;
            VirtualProtect(&iat->u1.Function, 4, old, &old);
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------- init
struct Site { DWORD va; const BYTE* expect; int len; void* hook; void** orig; const char* name; };
static const BYTE kSetProj[] = {0xf3,0x0f,0x10,0x44,0x24,0x04,0xf3,0x0f,0x10,0x4c,0x24,0x08,0x83,0xec,0x0c,0x56};
static const BYTE kRotUpd[] = {0x57,0x8b,0xf9,0x83,0x7f,0x30,0x00,0x75,0x17,0x68,0xa8,0x04,0x00,0x00,0x68,0xa4};
static const BYTE kRotRemove[] = {0x56,0x57,0x8b,0x7c,0x24,0x0c,0x83,0xff,0x08,0x8b,0xf1,0x72,0x17,0x68,0x38,0x07};
static const BYTE kScene[] = {0x51,0x53,0x8b,0xd9,0x8d,0x43,0x04,0x50,0x8d,0x4c,0x24,0x08,0xe8,0x5f,0x8d,0x0f};
static const BYTE kDevPresent[] = {0x53,0x56,0x57,0x8b,0xf1,0x8b,0x1e,0x68,0x2c,0x01,0x00,0x00,0x53,0xff,0x15,0xe0};
static const BYTE kDynTex[] = {0x83,0xec,0x24,0x53,0x55,0x56,0x8b,0x74,0x24,0x34,0x57,0x8b,0xf9,0x33,0xed,0x8d};
static const BYTE kRamp[] = {0x8b,0x44,0x24,0x04,0x05,0x00,0x04,0x00,0x00,0xb9,0x00,0x01,0x00,0x00,0x8b,0xff};
static const BYTE kUpdView[] = {0x83,0xec,0x7c,0x53,0x56,0x8b,0xf1,0x8b,0x8e,0x20,0x01,0x00,0x00,0x85,0xc9,0x57};

static void Init(HMODULE self) {
    char path[MAX_PATH]; GetModuleFileNameA(self, path, MAX_PATH);
    g_exe = GetModuleHandleA(nullptr);
    g_dir = path; g_dir = g_dir.substr(0, g_dir.find_last_of("\\/") + 1);
    std::string ini = g_dir + "cocvr.ini";
    if (GetPrivateProfileIntA("General", "Log", 1, ini.c_str())) g_log = fopen((g_dir + "cocvr.log").c_str(), "w");
    g_fovOverride = (int)GetPrivateProfileIntA("General", "FovOverride", 0, ini.c_str());
    g_ini = ini; g_vr = (int)GetPrivateProfileIntA("VR", "Enable", 0, ini.c_str());
    g_exProbe = (int)GetPrivateProfileIntA("General", "ExProbe", 0, ini.c_str());
    g_headTrack = (int)GetPrivateProfileIntA("VR", "HeadTrack", 1, ini.c_str());
    g_vrFov = (float)GetPrivateProfileIntA("VR", "FovV", 75, ini.c_str());
    g_basePitch = (int)GetPrivateProfileIntA("VR", "BasePitch", 0, ini.c_str());
    g_headAim = (int)GetPrivateProfileIntA("VR", "HeadAim", 1, ini.c_str());
    g_camDriveLog = (int)GetPrivateProfileIntA("VR", "CamDriveLog", 0, ini.c_str());
    g_scriptTurn = (int)GetPrivateProfileIntA("VR", "ScriptedTurn", 1, ini.c_str());
    g_scriptDeg = (float)GetPrivateProfileIntA("VR", "ScriptedTurnDeg", 6, ini.c_str());
    g_headNode = (int)GetPrivateProfileIntA("VR", "HeadNode", 1, ini.c_str());
    g_bodyYaw = (int)GetPrivateProfileIntA("VR", "BodyYaw", 1, ini.c_str());
    g_bodySign = (int)GetPrivateProfileIntA("VR", "BodySign", 1, ini.c_str());
    g_stereoOn = (int)GetPrivateProfileIntA("VR", "Stereo", 1, ini.c_str());
    g_eyeCacheReset = (int)GetPrivateProfileIntA("VR", "EyeCacheReset", 1, ini.c_str());
    g_perfLog = (int)GetPrivateProfileIntA("VR", "PerfLog", 0, ini.c_str());
    g_worldScale = (float)GetPrivateProfileIntA("VR", "WorldScale", 100, ini.c_str());
    g_bobMs = (int)GetPrivateProfileIntA("VR", "BobFilterMs", 0, ini.c_str());
    g_eyeOffCm = std::fmax(-60.0f, std::fmin(60.0f, (float)GetPrivateProfileIntA("VR", "EyeOffsetCm", 0, ini.c_str())));
    g_panelCut = (int)GetPrivateProfileIntA("VR", "PanelCutscenes", 1, ini.c_str());
    g_panelMenu = (int)GetPrivateProfileIntA("VR", "PanelMenus", 1, ini.c_str());
    g_roomScale = (int)GetPrivateProfileIntA("VR", "RoomScale", 1, ini.c_str());
    { const int ms = std::max(20, (int)GetPrivateProfileIntA("VR", "RoomScaleMs", 80, ini.c_str())); g_rsGain = 1000.0f / ms;
      g_rsMax = std::max(2, (int)GetPrivateProfileIntA("VR", "RoomScaleMaxCm", 15, ini.c_str())) * g_worldScale / 100.0f; }
    g_lampCfg = (int)GetPrivateProfileIntA("Light", "Lantern", 1, ini.c_str());
    { char b[32]; GetPrivateProfileStringA("Light", "LanternButton", "", b, sizeof b, ini.c_str()); static const char* nm[vr::BtnCount] = {"A", "B", "X", "Y", "Menu", "LStick", "RStick", "LTrig", "RTrig", "LGrip", "RGrip"};
      for (int i = 0; i < vr::BtnCount; ++i) if (!_stricmp(b, nm[i])) g_lampBtn = i; }
    g_lampCone[0] = (float)GetPrivateProfileIntA("Light", "ConeInDeg", 20, ini.c_str()); g_lampCone[1] = (float)GetPrivateProfileIntA("Light", "ConeOutDeg", 35, ini.c_str());
    g_lampModel = (int)GetPrivateProfileIntA("Light", "LampModel", 1, ini.c_str());
    g_lampUp = (float)GetPrivateProfileIntA("Light", "LampUpMm", 0, ini.c_str()) / 1000.0f; g_lampFwd = (float)GetPrivateProfileIntA("Light", "LampFwdMm", 0, ini.c_str()) / 1000.0f; g_lampPalm = (float)GetPrivateProfileIntA("Light", "LampPalmMm", 25, ini.c_str()) / 1000.0f;
    g_lampRange = (float)GetPrivateProfileIntA("Light", "RangeM", 10, ini.c_str()); g_lampOffset = (float)GetPrivateProfileIntA("Light", "OffsetCm", 6, ini.c_str()) / 100.0f;
    if (g_lampCone[1] <= g_lampCone[0]) g_lampCone[1] = g_lampCone[0] + 1; if (g_lampRange < 1) g_lampRange = 1;
    Log("cocvr fase 5b | PanelCutscenes=%d PanelMenus=%d |", g_panelCut, g_panelMenu); Log("cocvr | FovOverride=%d ExProbe=%d", g_fovOverride, g_exProbe);
    Log("VR=%d HeadTrack=%d FovV=%.0f BasePitch=%d HeadAim=%d HeadNode=%d BodyYaw=%d BodySign=%d Stereo=%d WorldScale=%.0f BobFilterMs=%d", g_vr, g_headTrack, g_vrFov, g_basePitch, g_headAim, g_headNode, g_bodyYaw, g_bodySign, g_stereoOn, g_worldScale, g_bobMs);

    // so mexe no codigo se for o exe esperado (prologos conferidos)
    Site sites[] = {
        {0x4347c0, kSetProj, sizeof kSetProj, (void*)H_SetProj, (void**)&o_SetProj, "SetProjection"},
        {0x434ca0, kUpdView, sizeof kUpdView, (void*)H_UpdView, (void**)&o_UpdView, "UpdateView"},
        {0x53f4d0, kRotUpd, sizeof kRotUpd, (void*)H_RotUpd, (void**)&o_RotUpd, "PlayerRotation"},
        {0x53f770, kRotRemove, sizeof kRotRemove, (void*)H_RotRemove, (void**)&o_RotRemove, "PlayerRotationRemove"},
    };

    bool codeOk = true;
    for (auto& s : sites) if (memcmp((void*)s.va, s.expect, s.len)) { Log("Prologo de %s (0x%x) NAO confere: exe diferente do esperado, sem hooks de codigo", s.name, s.va); codeOk = false; }
    if (!(codeOk && g_vr && g_headTrack && g_roomScale && !memcmp((void*)0x5471e0, kPosVel, sizeof kPosVel)) && g_roomScale) { Log("Andar fisico: prologo de 0x5471e0 NAO confere ou VR/HeadTrack desligado: RoomScale=0"); g_roomScale = 0; }

    if (MH_Initialize() != MH_OK) { Log("MH_Initialize falhou"); return; }
    if (codeOk) for (auto& s : sites) {
        MH_STATUS r = MH_CreateHook((void*)s.va, s.hook, s.orig);
        if (r == MH_OK) r = MH_EnableHook((void*)s.va);
        Log("Hook %s @0x%x -> %s", s.name, s.va, MH_StatusToString(r));
    }
    if (codeOk && g_roomScale) {   // andar fisico: corpo do jogo segue a cabeca
        MH_STATUS r = MH_CreateHook((void*)0x5471e0, (void*)H_PosVel, (void**)&o_PosVel);
        if (r == MH_OK) r = MH_EnableHook((void*)0x5471e0);
        if (r != MH_OK) g_roomScale = 0;
        Log("Hook PhysicsControlled::Velocidade @0x5471e0 -> %s | RoomScale=%d RoomScaleMs=%.0f RoomScaleMaxCm=%.0f", MH_StatusToString(r), g_roomScale, 1000.0f / g_rsGain, g_rsMax * 100.0f / g_worldScale);
    }
    g_ladderDeg = (int)GetPrivateProfileIntA("VR", "LadderPitchDeg", 25, ini.c_str());
    g_itemAim = (int)GetPrivateProfileIntA("VR", "ItemUseHeadAim", 1, ini.c_str());
    if (codeOk && g_vr && g_headTrack && (g_ladderDeg > 0 || g_itemAim)) {   // olhar do jogo (0x53e030): escadas e usar item
        MH_STATUS a = MH_ERROR_UNSUPPORTED_FUNCTION;
        if (!memcmp((void*)0x53e030, kLookDir, sizeof kLookDir)) {
            a = MH_CreateHook((void*)0x53e030, (void*)H_LookDir, (void**)&o_LookDir);
            if (a == MH_OK) a = MH_EnableHook((void*)0x53e030);
        }
        Log("Hook Olhar @0x53e030 -> %s", a == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(a));
        if (g_ladderDeg > 0) {   // escadas: inclinar a cabeca decide subir/descer
            if (a == MH_OK && !memcmp((void*)0x54e080, kLadderVel, sizeof kLadderVel)) {
                MH_STATUS b = MH_CreateHook((void*)0x54e080, (void*)H_LadderVel, (void**)&o_LadderVel);
                if (b == MH_OK) b = MH_EnableHook((void*)0x54e080);
                Log("Hook Escada @0x54e080 -> %s | LadderPitchDeg=%d", MH_StatusToString(b), g_ladderDeg);
            } else Log("Escada: prologo NAO confere, sem hook");
        }
        if (g_itemAim) {         // usar item do inventario: alvo pelo olhar da cabeca
            MH_STATUS c = MH_ERROR_UNSUPPORTED_FUNCTION;
            if (a == MH_OK && !memcmp((void*)0x53db40, kItemPick, sizeof kItemPick)) {
                c = MH_CreateHook((void*)0x53db40, (void*)H_ItemPick, (void**)&o_ItemPick);
                if (c == MH_OK) c = MH_EnableHook((void*)0x53db40);
            }
            Log("Hook Usar item @0x53db40 -> %s | ItemUseHeadAim=%d", c == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(c), g_itemAim);
        }
    }
    // estereo (opcional, cada um conferido): sem os tres primeiros o jogo segue mono
    if (codeOk && g_vr && g_stereoOn) {
        Site st[] = {
            {0x45b1e0, kScene, sizeof kScene, (void*)H_SceneRender, (void**)&o_SceneRender, "HfeScene::Render"},
            {0x457040, kDevPresent, sizeof kDevPresent, (void*)H_DevPresent, (void**)&o_DevPresent, "Dev_Present"},
            {0x49b070, kDynTex, sizeof kDynTex, (void*)H_DynTex, (void**)&o_DynTex, "Characters_UpdateDynTextures"},
            {0x4be240, kRamp, sizeof kRamp, (void*)H_Ramp, (void**)&o_Ramp, "GammaRamp"},
        };
        int okN = 0;
        for (int i = 0; i < 4; ++i) {
            Site& s = st[i];
            MH_STATUS r = memcmp((void*)s.va, s.expect, s.len) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)s.va, s.hook, s.orig);
            if (r == MH_OK) r = MH_EnableHook((void*)s.va);
            Log("Hook %s @0x%x -> %s", s.name, s.va, r == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(r));
            if (r == MH_OK && i < 3) ++okN;
        }
        g_stereoHooks = okN == 3;
        if (!g_stereoHooks) { Log("Estereo desligado: hooks de render incompletos"); for (int i = 0; i < 3; ++i) MH_DisableHook((void*)st[i].va); }
    }
    subs::Init(ini.c_str(), codeOk, g_vr != 0);   // fase 11: legenda 3D ([Subtitles])
    armprobe::Init(ini.c_str(), codeOk);           // fase 7a: [ArmProbe] Enable=1
    doorprobe::Init(ini.c_str(), codeOk);          // antes da fase 7d: [DoorProbe] Enable=1
    cull::Init(ini.c_str(), codeOk);               // Qp-B: [Cull] corte por distancia (so o ini manda)
    melee::Init(ini.c_str(), codeOk);              // fase 12b: [Melee] (antes da sonda: as duas ganham 0x5ef700)
    meleeprobe::Init(ini.c_str(), codeOk);         // fase 12a: [MeleeProbe] Enable=1
    handuse::Init(ini.c_str(), codeOk, g_vr && g_headTrack);   // fase 7d: dono dos hooks que a sonda de interacao usa
    arms::Init(ini.c_str(), codeOk, g_vr && g_headTrack);   // fase 7b: depois da sonda (dono dos hooks que as duas usam)
    if (arms::Enabled()) g_headNode = 0;           // os bracos seguem os controles, nao a cabeca
    if (g_vr) input::Init(ini.c_str(), codeOk);    // depois dos bracos: o botao de mirar sai do grip
    void* orig = nullptr;
    bool ok = PatchIat("d3d9.dll", "Direct3DCreate9", (void*)H_Create9, &orig);
    o_Create9 = (Create9_t)orig;
    Log("IAT Direct3DCreate9: %s", ok ? "ok" : "NAO encontrado");
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(h); InitializeCriticalSection(&g_lock); Init(h); }
    return TRUE;
}
