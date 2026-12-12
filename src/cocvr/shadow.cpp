// shadow.cpp - fase 8e-3 (ver shadow.h). Matrizes por linhas, vetor-linha (p' = p x M), como o D3DX e os registradores c0-c3 do jogo (sonda 8e-1).
#include "shadow.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
void Log(const char* fmt, ...);

namespace shadow {
namespace {
const D3DFORMAT kIntz = (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z'), kNull = (D3DFORMAT)MAKEFOURCC('N', 'U', 'L', 'L');
std::string g_ini;
int g_cfg = 1, g_key = VK_F3, g_size = 1024; bool g_user = true, g_failed = false;
float g_softPx = 1.0f, g_biasCm = 3.0f, g_slope = 1.5f, g_rasterSlope = 1.0f;
DIP_t o_dip = nullptr; DP_t o_dp = nullptr;
IDirect3DTexture9* g_tex = nullptr; IDirect3DSurface9 *g_surf = nullptr, *g_null = nullptr;

bool g_lampWOk = false; double g_lampW[3];
bool g_lampOn = false; float g_lpos[3], g_ldir[3], g_lcosOut = 0.8f, g_linvRange = 0.001f, g_lunit = 1;   // olho 1
double g_view[2][16]; bool g_viewOk[2];
int g_pass = 0; bool g_frameOk = false, g_valid = false, g_needClear = true, g_checked = false, g_frozen = false;   // g_frozen: o olho 1 ja usou o mapa; o resto da 1a passada nao mexe
double g_vpl[16], g_M[16]; float g_p33 = 0, g_p43 = 0, g_tanHalf = 1;
unsigned g_casters = 0, g_clears = 0, g_clearsIgn = 0, g_frames = 0, g_castSum = 0; LARGE_INTEGER g_qf; long long g_tick = 0;

void Mul4(const double* a, const double* b, double* r) { double t[16]; for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) { double s = 0; for (int k = 0; k < 4; ++k) s += a[i * 4 + k] * b[k * 4 + j]; t[i * 4 + j] = s; } memcpy(r, t, sizeof t); }
bool Inv4(const double* m, double* r) {
    double a[4][8];
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 8; ++j) a[i][j] = j < 4 ? m[i * 4 + j] : (j - 4 == i ? 1.0 : 0.0);
    for (int c = 0; c < 4; ++c) {
        int p = c; for (int i = c + 1; i < 4; ++i) if (std::fabs(a[i][c]) > std::fabs(a[p][c])) p = i;
        if (std::fabs(a[p][c]) < 1e-300) return false;
        if (p != c) for (int j = 0; j < 8; ++j) std::swap(a[p][j], a[c][j]);
        const double iv = 1 / a[c][c]; for (int j = 0; j < 8; ++j) a[c][j] *= iv;
        for (int i = 0; i < 4; ++i) if (i != c && a[i][c] != 0) { const double f = a[i][c]; for (int j = 0; j < 8; ++j) a[i][j] -= f * a[c][j]; }
    }
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) r[i * 4 + j] = a[i][j + 4];
    return true;
}
void Xf(const double v[4], const double* m, double o[4]) { for (int j = 0; j < 4; ++j) o[j] = v[0] * m[j] + v[1] * m[4 + j] + v[2] * m[8 + j] + v[3] * m[12 + j]; }
bool Unit3(double* v) { const double l = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l < 1e-12) return false; v[0] /= l; v[1] /= l; v[2] /= l; return true; }
void Cross(const double* a, const double* b, double* r) { r[0] = a[1] * b[2] - a[2] * b[1]; r[1] = a[2] * b[0] - a[0] * b[2]; r[2] = a[0] * b[1] - a[1] * b[0]; }

// VP da lanterna em coordenadas de mundo e M = inv(VP do olho 1) x VP da lanterna. LookAtRH + perspectiva RH, como o jogo (z em 0..1, w = distancia).
bool Build(const float* view, const float* proj) {
    double v1[16], p1[16], iv[16], vp1[16], ivp[16];
    for (int i = 0; i < 16; ++i) { v1[i] = view[i]; p1[i] = proj[i]; }
    if (!Inv4(v1, iv)) return false;
    const double lp[4] = {g_lpos[0], g_lpos[1], g_lpos[2], 1}, ld[4] = {g_ldir[0], g_ldir[1], g_ldir[2], 0};
    double L[4], D[4]; Xf(lp, iv, L); Xf(ld, iv, D); if (!Unit3(D)) return false;
    const double half = std::min(std::acos(std::max(-1.0, std::min(1.0, (double)g_lcosOut))) + 3.0 * 3.14159265358979 / 180, 80.0 * 3.14159265358979 / 180);
    const double t = std::tan(half), cot = 1 / t, f = 1.05 / g_linvRange, n = std::max(0.03 * g_lunit, f * 1e-4);
    double z[3] = {-D[0], -D[1], -D[2]}, x[3], y[3];
    const double ax[3][3] = {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}}; int best = 0;   // "cima" qualquer, o menos paralelo ao feixe
    for (int k = 1; k < 3; ++k) if (std::fabs(D[0] * ax[k][0] + D[1] * ax[k][1] + D[2] * ax[k][2]) < std::fabs(D[0] * ax[best][0] + D[1] * ax[best][1] + D[2] * ax[best][2])) best = k;
    Cross(ax[best], z, x); if (!Unit3(x)) return false; Cross(z, x, y);
    const double vl[16] = {x[0], y[0], z[0], 0, x[1], y[1], z[1], 0, x[2], y[2], z[2], 0,
                           -(x[0] * L[0] + x[1] * L[1] + x[2] * L[2]), -(y[0] * L[0] + y[1] * L[1] + y[2] * L[2]), -(z[0] * L[0] + z[1] * L[1] + z[2] * L[2]), 1};
    const double pl[16] = {cot, 0, 0, 0, 0, cot, 0, 0, 0, 0, f / (n - f), -1, 0, 0, n * f / (n - f), 0};
    Mul4(vl, pl, g_vpl);
    Mul4(v1, p1, vp1); if (!Inv4(vp1, ivp)) return false;
    Mul4(ivp, g_vpl, g_M);
    g_p33 = (float)pl[10]; g_p43 = (float)pl[14]; g_tanHalf = (float)t;
    static int k = 0;
    if (k < 3) { ++k; Log("Sombra: lanterna no mundo (%.1f %.1f %.1f) dir (%.3f %.3f %.3f) | abertura %.1f graus, near %.2f far %.0f u", L[0], L[1], L[2], D[0], D[1], D[2], half * 2 * 57.2958, n, f); }
    return true;
}

bool Ensure(IDirect3DDevice9* d) {
    if (g_tex) return true;
    if (g_failed) return false;
    HRESULT h;
    if (FAILED(h = d->CreateTexture(g_size, g_size, 1, D3DUSAGE_DEPTHSTENCIL, kIntz, D3DPOOL_DEFAULT, &g_tex, nullptr)) || FAILED(h = g_tex->GetSurfaceLevel(0, &g_surf)) ||
        FAILED(h = d->CreateRenderTarget(g_size, g_size, kNull, D3DMULTISAMPLE_NONE, 0, FALSE, &g_null, nullptr))) {
        Log("Sombra: mapa %d falhou 0x%08lx; sombras desligadas", g_size, h); g_failed = true; Release(); return false;
    }
    D3DCAPS9 caps{}; d->GetDeviceCaps(&caps);
    Log("Sombra: mapa INTZ %dx%d + alvo NULL criados | caps DEPTHBIAS %d SLOPESCALEDEPTHBIAS %d", g_size, g_size, (caps.RasterCaps & D3DPRASTERCAPS_DEPTHBIAS) ? 1 : 0, (caps.RasterCaps & D3DPRASTERCAPS_SLOPESCALEDEPTHBIAS) ? 1 : 0);
    return true;
}
}  // namespace

void Init(const char* ini, DIP_t dip, DP_t dp) {
    g_ini = ini; o_dip = dip; o_dp = dp;
    g_cfg = GetPrivateProfileIntA("Light", "Shadows", 1, ini);
    g_key = GetPrivateProfileIntA("Light", "ShadowKey", VK_F3, ini);
    g_size = GetPrivateProfileIntA("Light", "ShadowSize", 1024, ini); if (g_size < 256) g_size = 256; if (g_size > 4096) g_size = 4096;
    QueryPerformanceFrequency(&g_qf);
    ReadTuning();
    if (!dip || !dp) g_cfg = 0;
    Log("Sombra: [Light] Shadows=%d ShadowKey=%d ShadowSize=%d", g_cfg, g_key, g_size);
}
void ReadTuning() {
    const char* ini = g_ini.c_str();
    g_softPx = GetPrivateProfileIntA("Light", "ShadowSoftPx", 100, ini) / 100.0f;
    g_biasCm = GetPrivateProfileIntA("Light", "ShadowBiasMm", 30, ini) / 10.0f;
    g_slope = GetPrivateProfileIntA("Light", "ShadowSlope", 150, ini) / 100.0f;
    g_rasterSlope = GetPrivateProfileIntA("Light", "ShadowRasterSlope", 100, ini) / 100.0f;
    Log("Sombra: ShadowSoftPx=%.2f ShadowBiasMm=%.0f ShadowSlope=%.2f ShadowRasterSlope=%.2f", g_softPx, g_biasCm * 10, g_slope, g_rasterSlope);
}

void SetLight(bool on, const float pos[3], const float dir[3], float cosOut, float invRange, float unit) {
    g_lampOn = on && invRange > 0;
    if (!g_lampOn) return;
    memcpy(g_lpos, pos, sizeof g_lpos); memcpy(g_ldir, dir, sizeof g_ldir); g_lcosOut = cosOut; g_linvRange = invRange; g_lunit = unit > 0 ? unit : 1;
}

void SetPassCamera(int pass, int eye, const float view[16], const float proj[16]) {
    g_pass = pass;
    if (eye >= 0 && eye < 2) { g_viewOk[eye] = view != nullptr; if (view) for (int i = 0; i < 16; ++i) g_view[eye][i] = view[i]; }
    if (pass != 1) return;
    g_lampWOk = false;
    if (g_lampOn && view) { double v1[16], iv[16], q[4]; for (int i = 0; i < 16; ++i) v1[i] = view[i];
        const double lp[4] = {g_lpos[0], g_lpos[1], g_lpos[2], 1};
        if (Inv4(v1, iv)) { Xf(lp, iv, q); g_lampW[0] = q[0]; g_lampW[1] = q[1]; g_lampW[2] = q[2]; g_lampWOk = true; } }
    if (g_frameOk) {          // estatistica do quadro anterior
        g_castSum += g_casters;
        if (++g_frames >= 300) {
            Log("Sombra: por quadro %.0f projetores, CPU %.2f ms | limpezas do depth do jogo na 1a passada: %u zeraram o mapa, %u ignoradas (antes do 1o projetor ou depois do olho 1)", g_castSum * 1.0 / g_frames, g_tick * 1000.0 / g_qf.QuadPart / g_frames, g_clears, g_clearsIgn);
            g_frames = 0; g_castSum = 0; g_tick = 0; g_clears = 0; g_clearsIgn = 0;
        }
    }
    g_valid = false; g_needClear = true; g_casters = 0; g_frozen = false;
    g_frameOk = g_cfg && g_user && !g_failed && g_lampOn && view && proj && Build(view, proj);
}

bool LampWorld(float p[3]) { if (!g_lampWOk) return false; p[0] = (float)g_lampW[0]; p[1] = (float)g_lampW[1]; p[2] = (float)g_lampW[2]; return true; }
bool Recording() { return g_frameOk && g_pass == 1 && !g_frozen; }

void Draw(IDirect3DDevice9* d, bool isStatic, bool mir, bool indexed, D3DPRIMITIVETYPE t, INT base, UINT mi, UINT nv, UINT start, UINT pc) {
    if (!Recording() || !Ensure(d)) return;
    float c[16]; if (FAILED(d->GetVertexShaderConstantF(0, c, 4))) return;
    LARGE_INTEGER t0, t1; QueryPerformanceCounter(&t0);
    double m[16], r[16]; float cs[16];
    for (int i = 0; i < 16; ++i) m[i] = c[i];
    Mul4(m, g_M, r); for (int i = 0; i < 16; ++i) cs[i] = (float)r[i];
    if (isStatic && !g_checked) {   // cenario: matFinal = VP do olho, logo c' tem de ser a VP da lanterna
        g_checked = true; double mx = 0, e = 0; for (int i = 0; i < 16; ++i) { mx = std::max(mx, std::fabs(g_vpl[i])); e = std::max(e, std::fabs(r[i] - g_vpl[i])); }
        Log("Sombra: conferencia (desenho de cenario): c0-c3 novo x VP da lanterna, erro relativo %.2e", e / std::max(mx, 1e-30));
    }
    IDirect3DSurface9 *rt = nullptr, *ds = nullptr; d->GetRenderTarget(0, &rt); d->GetDepthStencilSurface(&ds);
    D3DVIEWPORT9 vp; d->GetViewport(&vp);
    const D3DRENDERSTATETYPE ids[] = {D3DRS_SCISSORTESTENABLE, D3DRS_CLIPPLANEENABLE, D3DRS_COLORWRITEENABLE, D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ZFUNC, D3DRS_FOGENABLE, D3DRS_DEPTHBIAS, D3DRS_SLOPESCALEDEPTHBIAS, D3DRS_STENCILENABLE, D3DRS_CULLMODE};
    const int n = sizeof ids / sizeof ids[0]; DWORD old[n];
    for (int i = 0; i < n; ++i) d->GetRenderState(ids[i], &old[i]);
    d->SetRenderTarget(0, g_null); d->SetDepthStencilSurface(g_surf);
    const D3DVIEWPORT9 sv = {0, 0, (DWORD)g_size, (DWORD)g_size, 0.0f, 1.0f}; d->SetViewport(&sv);
    d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    if (g_needClear) { d->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0); g_needClear = false; }
    float rs = g_rasterSlope, zb = 0;
    const DWORD set[] = {FALSE, 0, 0, D3DZB_TRUE, TRUE, D3DCMP_LESSEQUAL, FALSE, *(DWORD*)&zb, *(DWORD*)&rs, FALSE};
    for (int i = 1; i < n - 1; ++i) d->SetRenderState(ids[i], set[i]);
    if (mir && old[n - 1] != D3DCULL_NONE) d->SetRenderState(D3DRS_CULLMODE, old[n - 1] == D3DCULL_CW ? D3DCULL_CCW : D3DCULL_CW);   // igual ao desenho do jogo
    d->SetVertexShaderConstantF(0, cs, 4);
    if (indexed) o_dip(d, t, base, mi, nv, start, pc); else o_dp(d, t, start, pc);
    d->SetVertexShaderConstantF(0, c, 4);   // o jogo guarda as constantes em cache: tem de voltar exatamente
    for (int i = 0; i < n; ++i) d->SetRenderState(ids[i], old[i]);
    d->SetRenderTarget(0, rt); d->SetDepthStencilSurface(ds); d->SetViewport(&vp);
    if (rt) rt->Release(); if (ds) ds->Release();
    g_valid = true; ++g_casters;
    QueryPerformanceCounter(&t1); g_tick += t1.QuadPart - t0.QuadPart;
}

// So zera se ja houve projetor e o olho 1 ainda nao usou o mapa (ex.: reflexo desenhado antes). O jogo tambem limpa o depth depois do Present do
// olho 1, ainda dentro da 1a passada: essa limpeza nao pode apagar o mapa que o olho 0 vai usar (teste 1: sombra so no olho direito).
void OnGameDepthClear() {
    if (g_pass != 1 || !g_frameOk) return;
    if (g_frozen || !g_casters) { ++g_clearsIgn; return; }
    g_needClear = true; g_valid = false; g_casters = 0; ++g_clears;
}

bool ForEye(int eye, float S[16], float c13[4], float c14[4], IDirect3DTexture9** tex) {
    memset(S, 0, 16 * sizeof(float)); c13[0] = c13[1] = c13[2] = c13[3] = 0; c14[0] = c14[1] = c14[2] = c14[3] = 0; *tex = nullptr;
    if (!g_frameOk || !g_valid || !g_tex || eye < 0 || eye > 1 || !g_viewOk[eye]) return false;
    double iv[16], s[16]; if (!Inv4(g_view[eye], iv)) return false;
    Mul4(iv, g_vpl, s); for (int i = 0; i < 16; ++i) S[i] = (float)s[i];
    c13[0] = 1.0f / g_size; c13[1] = 1; c13[2] = g_softPx; c13[3] = g_biasCm / 100.0f * g_lunit;
    c14[0] = g_p33; c14[1] = g_p43; c14[2] = g_slope * 2 * g_tanHalf / g_size;
    *tex = g_tex;
    if (eye == 1 && g_pass == 1) g_frozen = true;
    static int k = 0;
    if (eye == 1 && k < 2) {   // ponto no eixo do feixe (espaco do olho 1): tem de cair no centro do mapa, a 100 u (so confere a montagem)
        ++k; const double p[4] = {g_lpos[0] + g_ldir[0] * 100, g_lpos[1] + g_ldir[1] * 100, g_lpos[2] + g_ldir[2] * 100, 1}; double q[4]; Xf(p, s, q);
        Log("Sombra: olho 1, ponto a 100 u no eixo do feixe -> uv (%.3f %.3f) a %.1f u", 0.5 + 0.5 * q[0] / q[3], 0.5 - 0.5 * q[1] / q[3], q[3]);
    }
    return true;
}

void PollKeys() {
    static bool down = false;
    if (!g_key || !g_cfg) return;
    const bool k = (GetAsyncKeyState(g_key) & 0x8000) != 0;
    if (k && !down) { g_user = !g_user; if (g_user) ReadTuning(); g_checked = false; Log("Sombra: %s (tecla)", g_user ? "LIGADAS" : "desligadas"); }
    down = k;
}

void Release() {
    if (g_surf) { g_surf->Release(); g_surf = nullptr; } if (g_tex) { g_tex->Release(); g_tex = nullptr; } if (g_null) { g_null->Release(); g_null = nullptr; }
    g_valid = false; g_needClear = true;
}
}  // namespace shadow
