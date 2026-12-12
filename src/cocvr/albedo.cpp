// albedo.cpp - fase 8d-1 (ver albedo.h). Registradores dos shaders do jogo (fxc /dumpbin em Resources\PC\SHADERS):
// Static_Lightmapped*.vso: c0..c3 matFinal, c4 uvScale01, c5 uvScale2, c6 xyzUnpack, c7 fog, c84 alphaOverride, c90 overbright;
// saidas oT0 base, oT1 detalhe, oT2 lightmap, oD0 cor do vertice. BackgroundDiffuse*.pso: s0 base, s1 detalhe, s2 lightmap.
#include "albedo.h"
#include "vr.h"
#include "albedo_base_ps.h"
#include "albedo_detail_ps.h"
#include "albedo_view_ps.h"
#include <MinHook.h>
#include <windows.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
void Log(const char* fmt, ...);

namespace albedo {
namespace {
const D3DFORMAT kIntz = (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z');
enum Kind { kNone = -1, kLmap = 0, kLmapDetail = 1, kDiffuse = 2, kDiffuseDetail = 3 };
const char* const kKindName[4] = {"BackgroundDiffuseLmap", "BackgroundDiffuseLmapDetail", "BackgroundDiffuse", "BackgroundDiffuseDetail"};

int g_on = 0, g_mask = 15, g_viewKey = VK_F5, g_probeCfg = 1; float g_eps = 1e-6f;
DIP_t o_dip = nullptr; DP_t o_dp = nullptr;
bool g_view = false, g_failed = false;
IDirect3DTexture9 *g_tex = nullptr, *g_dtex = nullptr; IDirect3DSurface9 *g_surf = nullptr, *g_dsurf = nullptr; UINT g_w = 0, g_h = 0;
IDirect3DPixelShader9 *g_psBase = nullptr, *g_psDetail = nullptr, *g_psView = nullptr;
unsigned g_serial = 0; int g_eye = 0; bool g_needClear = true, g_has = false; IDirect3DSurface9* g_bb = nullptr;   // g_bb: so para comparar ponteiros

// Nome de cada shader (do caminho do .psh/.vsh no bloco de depuracao do bytecode; senao, dos nomes de amostradores da CTAB)
struct ShInfo { std::string name; int kind; };
std::unordered_map<void*, ShInfo> g_sh;
bool Has(const std::vector<char>& b, const char* s) { return std::search(b.begin(), b.end(), s, s + strlen(s)) != b.end(); }
ShInfo Classify(const void* code, size_t n, bool pixel) {
    std::vector<char> b((const char*)code, (const char*)code + n); ShInfo r{"", kNone};
    const char* ext = pixel ? ".psh" : ".vsh";
    auto it = std::search(b.begin(), b.end(), ext, ext + 4);
    if (it != b.end()) {
        auto s = it; while (s != b.begin() && s[-1] != '\\' && s[-1] != '/' && s[-1] >= 0x20 && s[-1] < 0x7f) --s;
        r.name.assign(s, it);
    }
    if (pixel) {
        for (int k = 0; k < 4; ++k) if (r.name == kKindName[k]) r.kind = k;
        if (r.name.empty()) {      // sem bloco de depuracao: pelos amostradores
            const bool base = Has(b, "lmTexBase"), det = Has(b, "lmTexDetail"), lm = Has(b, "lmTexLmap");
            if (base) r.kind = lm ? (det ? kLmapDetail : kLmap) : (det ? kDiffuseDetail : kDiffuse);
            r.name = r.kind >= 0 ? std::string("ctab:") + kKindName[r.kind] : "?";
        }
    } else if (r.name.empty()) r.name = "?";
    return r;
}
template <class S> const ShInfo& Info(S* s, bool pixel) {
    static const ShInfo none{"(fixa)", kNone};
    if (!s) return none;
    auto it = g_sh.find(s); if (it != g_sh.end()) return it->second;
    UINT n = 0; std::vector<char> code;
    if (SUCCEEDED(s->GetFunction(nullptr, &n)) && n) { code.resize(n); if (FAILED(s->GetFunction(code.data(), &n))) code.clear(); }
    ShInfo r = code.empty() ? ShInfo{"?", kNone} : Classify(code.data(), code.size(), pixel);
    if (pixel && r.kind >= 0) Log("Albedo: ps %p = %s (cenario estatico, %s)", (void*)s, r.name.c_str(), kKindName[r.kind]);
    return g_sh[s] = r;
}
typedef HRESULT(STDMETHODCALLTYPE* CreatePS_t)(IDirect3DDevice9*, const DWORD*, IDirect3DPixelShader9**);
typedef HRESULT(STDMETHODCALLTYPE* CreateVS_t)(IDirect3DDevice9*, const DWORD*, IDirect3DVertexShader9**);
typedef HRESULT(STDMETHODCALLTYPE* Clear_t)(IDirect3DDevice9*, DWORD, const D3DRECT*, DWORD, D3DCOLOR, float, DWORD);
CreatePS_t o_createPS = nullptr; CreateVS_t o_createVS = nullptr; Clear_t o_clear = nullptr;
unsigned g_pClears = 0;
// O ponteiro de um shader solto pode voltar num shader novo: esquece o nome antigo.
HRESULT STDMETHODCALLTYPE H_CreatePS(IDirect3DDevice9* d, const DWORD* f, IDirect3DPixelShader9** out) { HRESULT h = o_createPS(d, f, out); if (SUCCEEDED(h) && out && *out) g_sh.erase(*out); return h; }
HRESULT STDMETHODCALLTYPE H_CreateVS(IDirect3DDevice9* d, const DWORD* f, IDirect3DVertexShader9** out) { HRESULT h = o_createVS(d, f, out); if (SUCCEEDED(h) && out && *out) g_sh.erase(*out); return h; }

// O jogo limpou a profundidade da cena no meio da passada (ex.: depois de um reflexo desenhado no backbuffer): o buffer acompanha.
HRESULT STDMETHODCALLTYPE H_Clear(IDirect3DDevice9* d, DWORD n, const D3DRECT* r, DWORD f, D3DCOLOR c, float z, DWORD s) {
    if ((f & D3DCLEAR_ZBUFFER) && vr::GameDepthSurface()) {
        IDirect3DSurface9* ds = nullptr;
        if (SUCCEEDED(d->GetDepthStencilSurface(&ds)) && ds) { if (ds == vr::GameDepthSurface()) { g_needClear = true; g_has = false; ++g_pClears; } ds->Release(); }
    }
    return o_clear(d, n, r, f, c, z, s);
}

bool Ensure(IDirect3DDevice9* d) {
    if (g_tex) return true;
    if (g_failed) return false;
    IDirect3DSurface9* bb = nullptr; if (FAILED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return false;
    D3DSURFACE_DESC sd; bb->GetDesc(&sd); bb->Release();
    HRESULT h;
    if (FAILED(h = d->CreateTexture(sd.Width, sd.Height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_tex, nullptr)) ||
        FAILED(h = d->CreateTexture(sd.Width, sd.Height, 1, D3DUSAGE_DEPTHSTENCIL, kIntz, D3DPOOL_DEFAULT, &g_dtex, nullptr)) ||
        (!g_psBase && FAILED(h = d->CreatePixelShader((const DWORD*)g_albedoBasePS, &g_psBase))) ||
        (!g_psDetail && FAILED(h = d->CreatePixelShader((const DWORD*)g_albedoDetailPS, &g_psDetail)))) {
        Log("Albedo: recursos falharam 0x%08lx; buffer desligado", h); g_failed = true; Release(); return false;
    }
    g_tex->GetSurfaceLevel(0, &g_surf); g_dtex->GetSurfaceLevel(0, &g_dsurf); g_w = sd.Width; g_h = sd.Height;
    Log("Albedo: buffer de cor %ux%u (A8R8G8B8) + depth INTZ proprio criados", g_w, g_h);
    return true;
}

// ---- sonda: uma passada de olho inteira, agrupada por (vs, ps, estado)
int g_probe = 0;            // 0 parada, 1 armada (comeca na proxima passada), 2 gravando
unsigned g_passes = 0, g_autoAt = 1200;
struct Agg { unsigned draws = 0, prims = 0, rep = 0; std::string first; };
std::map<std::string, Agg> g_agg;
unsigned g_pDraws, g_pBB, g_pStencil, g_pZwOther, g_pRep, g_pStatic;
std::string TexDesc(IDirect3DDevice9* d, DWORD s) {
    IDirect3DBaseTexture9* b = nullptr; if (FAILED(d->GetTexture(s, &b)) || !b) return "-";
    char t[64] = "?"; IDirect3DTexture9* t2 = nullptr;
    if (SUCCEEDED(b->QueryInterface(__uuidof(IDirect3DTexture9), (void**)&t2)) && t2) { D3DSURFACE_DESC sd; t2->GetLevelDesc(0, &sd); snprintf(t, sizeof t, "fmt%d %ux%u mips%lu", (int)sd.Format, sd.Width, sd.Height, t2->GetLevelCount()); t2->Release(); }
    else snprintf(t, sizeof t, "tipo%d", (int)b->GetType());
    b->Release(); return t;
}
std::string DeclDesc(IDirect3DDevice9* d) {
    static const char* const us[] = {"POS", "BW", "BI", "NRM", "PSZ", "TC", "TAN", "BIN", "TF", "POST", "COL", "FOG", "DEP", "SMP"};
    IDirect3DVertexDeclaration9* vd = nullptr; std::string r;
    if (SUCCEEDED(d->GetVertexDeclaration(&vd)) && vd) {
        D3DVERTEXELEMENT9 e[MAXD3DDECLLENGTH + 1]; UINT n = MAXD3DDECLLENGTH + 1;
        if (SUCCEEDED(vd->GetDeclaration(e, &n))) for (UINT i = 0; i < n && e[i].Stream != 0xff; ++i) {
            char t[48]; snprintf(t, sizeof t, "s%u+%u %s%u t%u ", e[i].Stream, e[i].Offset, e[i].Usage < 14 ? us[e[i].Usage] : "?", e[i].UsageIndex, e[i].Type); r += t;
        }
        vd->Release();
    } else { DWORD fvf = 0; d->GetFVF(&fvf); char t[32]; snprintf(t, sizeof t, "FVF 0x%lx ", fvf); r = t; }
    IDirect3DVertexBuffer9* vb = nullptr; UINT off = 0, st = 0;
    if (SUCCEEDED(d->GetStreamSource(0, &vb, &off, &st))) { char t[32]; snprintf(t, sizeof t, "stride %u", st); r += t; if (vb) vb->Release(); }
    return r;
}
void Record(IDirect3DDevice9* d, IDirect3DPixelShader9* ps, int kind, bool bb, bool gd, bool rep, bool indexed, UINT pc) {
    IDirect3DVertexShader9* vs = nullptr; d->GetVertexShader(&vs);
    const std::string vn = Info(vs, false).name, pn = Info(ps, true).name; if (vs) vs->Release();
    DWORD rs[9] = {}; const D3DRENDERSTATETYPE ids[9] = {D3DRS_ALPHABLENDENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAREF, D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ZFUNC, D3DRS_STENCILENABLE, D3DRS_FOGENABLE, D3DRS_CULLMODE};
    for (int i = 0; i < 9; ++i) d->GetRenderState(ids[i], &rs[i]);
    char k[400]; snprintf(k, sizeof k, "vs=%s ps=%s %s alvo=%s depth=%s blend=%lu atest=%lu(ref %lu) z=%lu zw=%lu zf=%lu sten=%lu fog=%lu cull=%lu", vn.c_str(), pn.c_str(), indexed ? "DIP" : "DP",
                          bb ? "BB" : "outro", gd ? "INTZ" : "outro", rs[0], rs[1], rs[2], rs[3], rs[4], rs[5], rs[6], rs[7], rs[8]);
    Agg& a = g_agg[k]; ++a.draws; a.prims += pc; if (rep) ++a.rep;
    if (a.first.empty()) a.first = "tex0 " + TexDesc(d, 0) + " | tex1 " + TexDesc(d, 1) + " | tex2 " + TexDesc(d, 2) + " | tex3 " + TexDesc(d, 3) + " | " + DeclDesc(d);
    ++g_pDraws; if (bb) ++g_pBB; if (rs[6]) ++g_pStencil; if (kind >= 0) ++g_pStatic; if (rep) ++g_pRep;
    if (bb && kind < 0 && rs[3] && rs[4]) ++g_pZwOther;
}
void DumpProbe() {
    Log("Albedo/sonda: passada do olho %d: %u desenhos (%u no backbuffer), %u de cenario estatico, %u repetidos no buffer, %u com stencil ligado, %u outros que escrevem Z no backbuffer, %u limpezas do depth do jogo",
        g_eye, g_pDraws, g_pBB, g_pStatic, g_pRep, g_pStencil, g_pZwOther, g_pClears);
    std::vector<std::pair<std::string, Agg>> v(g_agg.begin(), g_agg.end());
    std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second.draws > b.second.draws; });
    int n = 0;
    for (auto& e : v) { if (n++ >= 60) { Log("Albedo/sonda:   ... mais %d grupos", (int)v.size() - 60); break; }
        Log("Albedo/sonda:   %4u desenhos %6u prims (repetidos %u) | %s", e.second.draws, e.second.prims, e.second.rep, e.first.c_str()); Log("Albedo/sonda:        %s", e.second.first.c_str()); }
    g_agg.clear();
}

// ---- estatistica de custo
LARGE_INTEGER g_qf; long long g_tick = 0; unsigned g_repEye[2], g_drawEye[2], g_statPasses = 0;

void Repeat(IDirect3DDevice9* d, int kind, IDirect3DSurface9* rt, IDirect3DSurface9* ds, IDirect3DPixelShader9* ps, bool indexed, D3DPRIMITIVETYPE t, INT base, UINT mi, UINT nv, UINT start, UINT pc) {
    LARGE_INTEGER t0, t1; QueryPerformanceCounter(&t0);
    D3DVIEWPORT9 vp; d->GetViewport(&vp); RECT sr; d->GetScissorRect(&sr);
    DWORD fog = 0, srgb = 0, cw = 0xf; d->GetRenderState(D3DRS_FOGENABLE, &fog); d->GetRenderState(D3DRS_SRGBWRITEENABLE, &srgb); d->GetRenderState(D3DRS_COLORWRITEENABLE, &cw);
    // depth proprio (so cenario): sempre testa e escreve, mesmo que o jogo desenhe a cor com ZWRITE=0 ou ZFUNC=EQUAL depois de uma pre-passada de Z
    DWORD zen = 1, zw = 1, zf = D3DCMP_LESSEQUAL; d->GetRenderState(D3DRS_ZENABLE, &zen); d->GetRenderState(D3DRS_ZWRITEENABLE, &zw); d->GetRenderState(D3DRS_ZFUNC, &zf);
    d->SetRenderTarget(0, g_surf); d->SetDepthStencilSurface(g_dsurf);
    if (g_needClear) {   // primeira gravacao da passada: cor 0 e profundidade 1 (o viewport ja e o alvo inteiro, depois do SetRenderTarget)
        DWORD sc = 0; d->GetRenderState(D3DRS_SCISSORTESTENABLE, &sc); if (sc) d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        d->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.0f, 0);
        if (sc) d->SetRenderState(D3DRS_SCISSORTESTENABLE, sc);
        g_needClear = false;
    }
    d->SetViewport(&vp); d->SetScissorRect(&sr);
    d->SetPixelShader(kind == kLmapDetail || kind == kDiffuseDetail ? g_psDetail : g_psBase);
    if (fog) d->SetRenderState(D3DRS_FOGENABLE, FALSE);          // a neblina fixa tambem vale para ps_2_0
    if (srgb) d->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    if (cw != 0xf) d->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
    if (zen != D3DZB_TRUE) d->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    if (!zw) d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    if (zf != D3DCMP_LESSEQUAL) d->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    if (indexed) o_dip(d, t, base, mi, nv, start, pc); else o_dp(d, t, start, pc);
    if (fog) d->SetRenderState(D3DRS_FOGENABLE, fog);
    if (srgb) d->SetRenderState(D3DRS_SRGBWRITEENABLE, srgb);
    if (cw != 0xf) d->SetRenderState(D3DRS_COLORWRITEENABLE, cw);
    if (zen != D3DZB_TRUE) d->SetRenderState(D3DRS_ZENABLE, zen);
    if (!zw) d->SetRenderState(D3DRS_ZWRITEENABLE, zw);
    if (zf != D3DCMP_LESSEQUAL) d->SetRenderState(D3DRS_ZFUNC, zf);
    d->SetPixelShader(ps);
    d->SetRenderTarget(0, rt); d->SetDepthStencilSurface(ds); d->SetViewport(&vp); d->SetScissorRect(&sr);
    g_has = true; ++g_repEye[g_eye & 1];
    QueryPerformanceCounter(&t1); g_tick += t1.QuadPart - t0.QuadPart;
}
}  // namespace

void Init(const char* ini) {
    g_on = GetPrivateProfileIntA("Light", "Albedo", 1, ini);   // so vale depois de InstallHooks (sem ela, g_on fica 0)
    g_mask = GetPrivateProfileIntA("Light", "AlbedoShaders", 15, ini);
    g_viewKey = GetPrivateProfileIntA("Light", "AlbedoViewKey", VK_F5, ini);
    g_probeCfg = GetPrivateProfileIntA("Light", "AlbedoProbe", 1, ini);
    g_eps = GetPrivateProfileIntA("Light", "AlbedoEpsPpm", 1, ini) / 1e6f;
    QueryPerformanceFrequency(&g_qf);
    Log("Albedo: [Light] Albedo=%d AlbedoShaders=%d AlbedoViewKey=%d AlbedoProbe=%d AlbedoEpsPpm=%.0f", g_on, g_mask, g_viewKey, g_probeCfg, g_eps * 1e6f);
}

void InstallHooks(void** vt, DIP_t dip, DP_t dp) {
    o_dip = dip; o_dp = dp;
    if (!g_on || o_createPS) return;
    if (!dip || !dp) { Log("Albedo: sem os desenhos originais; buffer desligado"); g_on = 0; return; }
    MH_STATUS a = MH_CreateHook(vt[106], (void*)H_CreatePS, (void**)&o_createPS); if (a == MH_OK) a = MH_EnableHook(vt[106]);
    MH_STATUS b = MH_CreateHook(vt[91], (void*)H_CreateVS, (void**)&o_createVS); if (b == MH_OK) b = MH_EnableHook(vt[91]);
    MH_STATUS c = MH_CreateHook(vt[43], (void*)H_Clear, (void**)&o_clear); if (c == MH_OK) c = MH_EnableHook(vt[43]);
    Log("Albedo: hooks CreatePixelShader %p -> %d, CreateVertexShader %p -> %d, Clear %p -> %d", vt[106], (int)a, vt[91], (int)b, vt[43], (int)c);
    if (c != MH_OK) { Log("Albedo: sem o hook de Clear; buffer desligado"); g_on = 0; }
}

void AfterDraw(IDirect3DDevice9* d, unsigned serial, int eye, bool indexed, D3DPRIMITIVETYPE t, INT base, UINT mi, UINT nv, UINT start, UINT pc) {
    if (!g_on || !serial || !d) return;
    if (serial != g_serial) {          // passada nova (um olho)
        g_serial = serial; g_eye = eye; g_needClear = true; g_has = false; g_bb = nullptr; ++g_passes;
        if (g_probe == 2) { DumpProbe(); g_probe = 0; }
        if (g_probe == 1 || (g_probeCfg && g_passes == g_autoAt)) { g_probe = 2; g_pDraws = g_pBB = g_pStencil = g_pZwOther = g_pRep = g_pStatic = g_pClears = 0; g_agg.clear(); Log("Albedo/sonda: gravando a passada do olho %d", eye); }
        if (++g_statPasses >= 600) {    // ~5 s
            Log("Albedo: por passada: olho esq %.0f repetidos de %.0f desenhos, olho dir %.0f de %.0f | CPU das repeticoes %.2f ms por quadro (2 olhos)",
                g_repEye[0] * 2.0 / g_statPasses, g_drawEye[0] * 2.0 / g_statPasses, g_repEye[1] * 2.0 / g_statPasses, g_drawEye[1] * 2.0 / g_statPasses, g_tick * 1000.0 / g_qf.QuadPart / (g_statPasses / 2.0));
            g_statPasses = 0; g_tick = 0; g_repEye[0] = g_repEye[1] = g_drawEye[0] = g_drawEye[1] = 0;
        }
    }
    ++g_drawEye[eye & 1];
    IDirect3DPixelShader9* ps = nullptr; d->GetPixelShader(&ps);
    const int kind = Info(ps, true).kind; const bool want = kind >= 0 && (g_mask >> kind & 1);
    if (!want && g_probe != 2) { if (ps) ps->Release(); return; }
    IDirect3DSurface9 *rt = nullptr, *ds = nullptr; d->GetRenderTarget(0, &rt); d->GetDepthStencilSurface(&ds);
    if (!g_bb) { IDirect3DSurface9* b = nullptr; if (SUCCEEDED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &b)) && b) { g_bb = b; b->Release(); } }
    const bool bb = rt && rt == g_bb, gd = ds && ds == vr::GameDepthSurface();
    DWORD blend = 0; d->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
    const bool rep = want && bb && gd && !blend && Ensure(d);
    if (rep) Repeat(d, kind, rt, ds, ps, indexed, t, base, mi, nv, start, pc);
    if (g_probe == 2) Record(d, ps, kind, bb, gd, rep, indexed, pc);
    if (rt) rt->Release(); if (ds) ds->Release(); if (ps) ps->Release();
}

bool Consume(IDirect3DDevice9* dev, View* out) {
    const bool has = g_on && g_has && g_tex;
    if (g_probe == 2) { DumpProbe(); g_probe = 0; }
    g_has = false; g_needClear = true;
    out->color = g_tex; out->depth = g_dtex; out->ps = nullptr; out->has = has; out->eps = g_eps;   // fase 8d-2: a luz nova le o buffer com ou sem a vista
    if (!g_view || !g_tex) return false;
    if (!g_psView && FAILED(dev->CreatePixelShader((const DWORD*)g_albedoViewPS, &g_psView))) { Log("Albedo: shader da vista falhou"); g_view = false; return false; }
    out->ps = g_psView;
    return true;
}

void PollKeys() {
    static bool down = false;
    if (!g_viewKey || !g_on) return;
    const bool k = (GetAsyncKeyState(g_viewKey) & 0x8000) != 0;
    if (k && !down) {
        g_view = !g_view;
        Log("Albedo: vista do buffer de cor %s%s", g_view ? "LIGADA" : "desligada", g_view && !g_tex ? " (buffer ainda nao criado: nenhum desenho de cenario repetido)" : "");
        if (g_view && g_probeCfg && g_probe == 0) g_probe = 1;
    }
    down = k;
}

void Release() {
    if (g_surf) { g_surf->Release(); g_surf = nullptr; } if (g_tex) { g_tex->Release(); g_tex = nullptr; }
    if (g_dsurf) { g_dsurf->Release(); g_dsurf = nullptr; } if (g_dtex) { g_dtex->Release(); g_dtex = nullptr; }
    g_bb = nullptr; g_has = false; g_needClear = true;
}
}  // namespace albedo
