#include "skyprobe.h"
#include "albedo.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <map>

void Log(const char* fmt, ...);

namespace skyprobe {
namespace {
constexpr int kEvery = 90, kMaxQ = 4;                    // amostra 1 quadro a cada kEvery
unsigned g_frame = 0; int g_lines = 0;
struct Eye { int draws = 0; IDirect3DQuery9* q[kMaxQ] = {}; std::map<std::string, DWORD> state; } g_eye[2];
IDirect3DQuery9* g_open = nullptr;
bool g_pending = false;                                    // consultas da amostra anterior, lidas no quadro seguinte
bool Sampling() { return g_frame % kEvery == 0 && g_lines < 300; }

void Put(std::map<std::string, DWORD>& m, const char* kind, int a, int b, DWORD v) { char k[24]; snprintf(k, sizeof k, "%s%d.%d", kind, a, b); m[k] = v; }
// Estado do device no 1o desenho do ceu de cada olho. Constantes do vs: hash por registrador (c0-c3 diferem sempre: matriz do olho).
void Snapshot(IDirect3DDevice9* d, std::map<std::string, DWORD>& m) {
    for (int s = 7; s <= 209; ++s) { DWORD v; if (SUCCEEDED(d->GetRenderState((D3DRENDERSTATETYPE)s, &v))) Put(m, "rs", s, 0, v); }
    for (int st = 0; st < 8; ++st) for (int t = 1; t <= 32; ++t) { DWORD v; if (SUCCEEDED(d->GetTextureStageState(st, (D3DTEXTURESTAGESTATETYPE)t, &v))) Put(m, "tss", st, t, v); }
    for (int sm = 0; sm < 8; ++sm) for (int t = 1; t <= 13; ++t) { DWORD v; if (SUCCEEDED(d->GetSamplerState(sm, (D3DSAMPLERSTATETYPE)t, &v))) Put(m, "samp", sm, t, v); }
    D3DVIEWPORT9 vp{}; d->GetViewport(&vp);
    Put(m, "vpX", 0, 0, vp.X); Put(m, "vpY", 0, 0, vp.Y); Put(m, "vpW", 0, 0, vp.Width); Put(m, "vpH", 0, 0, vp.Height);
    DWORD z0, z1; memcpy(&z0, &vp.MinZ, 4); memcpy(&z1, &vp.MaxZ, 4); Put(m, "vpMinZ(bits)", 0, 0, z0); Put(m, "vpMaxZ(bits)", 0, 0, z1);
    RECT r{}; d->GetScissorRect(&r); Put(m, "scissorR", 0, 0, r.right); Put(m, "scissorB", 0, 0, r.bottom);
    float c[96 * 4];
    if (SUCCEEDED(d->GetVertexShaderConstantF(0, c, 96))) for (int i = 0; i < 96; ++i) { DWORD h = 2166136261u; const BYTE* p = (const BYTE*)&c[i * 4]; for (int j = 0; j < 16; ++j) h = (h ^ p[j]) * 16777619u; Put(m, "vsc", i, 0, h); }
    auto ptr = [&](const char* k, int i, IUnknown* u) { Put(m, k, i, 0, (DWORD)(uintptr_t)u); if (u) u->Release(); };
    for (int i = 0; i < 4; ++i) { IDirect3DBaseTexture9* t = nullptr; d->GetTexture(i, &t); ptr("tex", i, t); }
    IDirect3DPixelShader9* ps = nullptr; d->GetPixelShader(&ps); ptr("ps", 0, ps);
    IDirect3DVertexDeclaration9* vd = nullptr; d->GetVertexDeclaration(&vd); ptr("decl", 0, vd);
    for (int i = 0; i < 2; ++i) { IDirect3DSurface9* rt = nullptr; d->GetRenderTarget(i, &rt); ptr("rt", i, rt); }
    IDirect3DSurface9* ds = nullptr; d->GetDepthStencilSurface(&ds); ptr("depth", 0, ds);
}
// pixels que passaram no teste de profundidade; sem esperar a GPU (-1 = sem consulta ou sem resposta)
long Pixels(Eye& e) {
    long total = 0; int asked = 0;
    for (auto& q : e.q) {
        if (!q) continue;
        DWORD n = 0; ++asked;
        if (q->GetData(&n, sizeof n, D3DGETDATA_FLUSH) != S_OK) total = -1; else if (total >= 0) total += (long)n;
        q->Release(); q = nullptr;
    }
    return e.draws && !asked ? -1 : total;
}
void Report() {
    const long left = Pixels(g_eye[0]), right = Pixels(g_eye[1]);
    Log("Ceu: olho esq %d desenhos %ld pixels | olho dir %d desenhos %ld pixels", g_eye[0].draws, left, g_eye[1].draws, right);
    for (auto& e : g_eye) e.draws = 0;
    g_pending = false;
}
}  // namespace

void Before(IDirect3DDevice9* d, int eye) {
    if (!Sampling() || eye < 0 || eye > 1 || !albedo::IsSky(d)) return;
    Eye& e = g_eye[eye];
    if (!e.draws) Snapshot(d, e.state);
    const int i = e.draws++;
    if (i < kMaxQ && SUCCEEDED(d->CreateQuery(D3DQUERYTYPE_OCCLUSION, &e.q[i]))) { g_open = e.q[i]; g_open->Issue(D3DISSUE_BEGIN); }
}
void After() { if (g_open) { g_open->Issue(D3DISSUE_END); g_open = nullptr; } }

void EndFrame() {
    if (g_pending) Report();                                // um quadro depois da amostra
    if (Sampling() && (g_eye[0].draws || g_eye[1].draws)) {
        g_pending = true; ++g_lines;
        if (g_eye[0].draws && g_eye[1].draws) {
            std::string diff; int n = 0;
            for (auto& kv : g_eye[1].state) {          // olho dir (1a passada) -> olho esq (2a)
                const DWORD l = g_eye[0].state[kv.first];
                if (l != kv.second && n++ < 40) { char t[64]; snprintf(t, sizeof t, " %s %lx->%lx", kv.first.c_str(), kv.second, l); diff += t; }
            }
            Log("Ceu: estado diferente (dir->esq), %d:%s", n, diff.c_str());
        }
        for (auto& e : g_eye) e.state.clear();
    }
    ++g_frame;
}
}  // namespace skyprobe
