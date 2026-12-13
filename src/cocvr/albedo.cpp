// albedo.cpp - fase 8d-1 (ver albedo.h). Registradores dos shaders do jogo (fxc /dumpbin em Resources\PC\SHADERS):
// Static_Lightmapped*.vso: c0..c3 matFinal, c4 uvScale01, c5 uvScale2, c6 xyzUnpack, c7 fog, c84 alphaOverride, c90 overbright;
// saidas oT0 base, oT1 detalhe, oT2 lightmap, oD0 cor do vertice. BackgroundDiffuse*.pso: s0 base, s1 detalhe, s2 lightmap.
#include "albedo.h"
#include "arms.h"
#include "shadow.h"
#include "vr.h"
#include "albedo_base_ps.h"
#include "albedo_detail_ps.h"
#include "albedo_view_ps.h"
#include "albedo_base2_ps.h"
#include "albedo_detail2_ps.h"
#include "albedo_npcbump_ps.h"
#include "albedo_npcflat_ps.h"
#include <MinHook.h>
#include <windows.h>
#include <algorithm>
#include <cmath>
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

int g_on = 0, g_mask = 15, g_objMask = 3, g_viewKey = VK_F5, g_probeCfg = 1; float g_eps = 1e-6f;
DIP_t o_dip = nullptr; DP_t o_dp = nullptr;
bool g_view = false, g_failed = false;
IDirect3DTexture9 *g_tex = nullptr, *g_dtex = nullptr; IDirect3DSurface9 *g_surf = nullptr, *g_dsurf = nullptr; UINT g_w = 0, g_h = 0;
IDirect3DPixelShader9 *g_psBase = nullptr, *g_psDetail = nullptr, *g_psView = nullptr;
// 8e-4: normal de vertice dos NPCs. g_tex2: 2o alvo (MRT) com N.L; g_mrt = 2o alvo em uso; ps "2" gravam COLOR1 tambem
int g_npcCfg = 1, g_npcKey = VK_F2; bool g_npcUser = true, g_mrt = false, g_hasN = false; IDirect3DTexture9* g_tex2 = nullptr; IDirect3DSurface9* g_surf2 = nullptr;
IDirect3DPixelShader9 *g_psBase2 = nullptr, *g_psDetail2 = nullptr, *g_psNpcBump = nullptr, *g_psNpcFlat = nullptr;
float g_lampW[3]; bool g_lampWOk = false; unsigned g_npcLit = 0;
unsigned g_serial = 0; int g_eye = 0; bool g_needClear = true, g_has = false; IDirect3DSurface9* g_bb = nullptr;   // g_bb: so para comparar ponteiros

// Nome de cada shader: (8e-1) o arquivo .vso/.pso de Resources\PC\SHADERS com o mesmo bytecode; senao o caminho do .psh/.vsh no bloco de
// depuracao (pode ser um include, ex.: ShaderDefines); senao, nos ps, os nomes de amostradores da CTAB.
// Nos vs, kind = familia (Fam). Nos ps, kind = Kind do cenario.
// obj (8e-2): vs 1 = Skinning de cena (sem _Shadow), 2 = Movable com uv de textura (sem Movable_Gloss, cujo oT0 e reflexo);
// ps 1 = Skinning_0 / SkinningBump_0 / SkinningBumpSpec_16 (mesmo codigo: s0 = cor da textura com o uv de oT0).
enum Fam { fStatic, fSkin, fMovable, fOther, fFixed, fCount };
const char* const kFamName[fCount] = {"Static", "Skinning", "Movable", "outro vs", "vs fixo"};
struct ShInfo { std::string name; int kind; int obj = 0; bool lit = false; };   // lit (8e-4): vs Skinning_Nbone(s) com a luz por vertice em oD0 (c86/c87/c89-c94)
std::unordered_map<void*, ShInfo> g_sh;
std::unordered_map<unsigned long long, std::string> g_files;
unsigned long long Key(const void* p, size_t n) { unsigned long long h = 1469598103934665603ull; const BYTE* b = (const BYTE*)p; for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; } return h ^ ((unsigned long long)n << 44); }
void LoadShaderFiles() {
    char exe[MAX_PATH] = ""; GetModuleFileNameA(nullptr, exe, MAX_PATH); if (char* s = strrchr(exe, '\\')) *s = 0;
    const std::string dirs[2] = {std::string(exe) + "\\..\\Resources\\PC\\SHADERS\\", std::string(exe) + "\\Resources\\PC\\SHADERS\\"};
    for (const std::string& dir : dirs) {
        int n = 0, dup = 0;
        for (const char* pat : {"*.vso", "*.pso"}) {
            WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA((dir + pat).c_str(), &fd); if (h == INVALID_HANDLE_VALUE) continue;
            do {
                HANDLE f = CreateFileA((dir + fd.cFileName).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
                if (f == INVALID_HANDLE_VALUE) continue;
                std::vector<char> b(fd.nFileSizeLow); DWORD rd = 0;
                if (!b.empty() && ReadFile(f, b.data(), (DWORD)b.size(), &rd, nullptr) && rd == b.size()) {
                    std::string nm(fd.cFileName); nm.resize(nm.size() - 4); ++n;
                    auto e = g_files.emplace(Key(b.data(), b.size()), nm); if (!e.second) { ++dup; Log("Albedo: bytecode igual em %s e %s (fica o primeiro)", e.first->second.c_str(), nm.c_str()); }
                }
                CloseHandle(f);
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        if (n) { Log("Albedo: %d shaders do jogo lidos de %s (%d repetidos)", n, dir.c_str(), dup); return; }
    }
    Log("Albedo: pasta SHADERS nao encontrada; nomes pelo bloco de depuracao");
}
bool Has(const std::vector<char>& b, const char* s) { return std::search(b.begin(), b.end(), s, s + strlen(s)) != b.end(); }
ShInfo Classify(const void* code, size_t n, bool pixel) {
    std::vector<char> b((const char*)code, (const char*)code + n); ShInfo r{"", kNone};
    auto f = g_files.find(Key(code, n));
    if (f != g_files.end()) r.name = f->second;
    else {
        const char* ext = pixel ? ".psh" : ".vsh"; std::string inc;   // o arquivo principal e os includes; ShaderDefines e include de todos
        for (auto it = std::search(b.begin(), b.end(), ext, ext + 4); it != b.end(); it = std::search(it + 4, b.end(), ext, ext + 4)) {
            auto s = it; while (s != b.begin() && s[-1] != '\\' && s[-1] != '/' && s[-1] >= 0x20 && s[-1] < 0x7f) --s;
            const std::string n(s, it); if (n.empty()) continue;
            if (n == "ShaderDefines") inc = n; else if (r.name.find(n) == std::string::npos) r.name += (r.name.empty() ? "dbg:" : "+") + n;
        }
        if (r.name.empty() && !inc.empty()) r.name = "dbg:" + inc;
    }
    if (!pixel) {
        const std::string& m = r.name.compare(0, 4, "dbg:") ? r.name : r.name.substr(4);
        r.kind = !m.compare(0, 7, "Static_") ? fStatic : !m.compare(0, 4, "Skin") ? fSkin : !m.compare(0, 8, "Movable_") ? fMovable : fOther;
        r.obj = r.kind == fSkin && m.find("_Shadow") == std::string::npos ? 1 : r.kind == fMovable && m.compare(0, 13, "Movable_Gloss") ? 2 : 0;
        r.lit = r.obj == 1 && m.size() > 10 && !m.compare(0, 9, "Skinning_") && m[9] >= '1' && m[9] <= '4';   // conferido com fxc /dumpbin; Skinning_0/_Common nao tem a luz
    }
    if (pixel) {
        for (int k = 0; k < 4; ++k) if (r.name == kKindName[k] || r.name == std::string("dbg:") + kKindName[k]) r.kind = k;
        for (int k = 0; k < 4; ++k) if (r.name == kKindName[k]) r.kind = k;
        const std::string m = r.name.compare(0, 4, "dbg:") ? r.name : r.name.substr(4);
        r.obj = m == "Skinning_0" || m == "SkinningBump_0" || m == "SkinningBumpSpec_16";
        if (r.name.empty()) {      // sem bloco de depuracao: pelos amostradores
            const bool base = Has(b, "lmTexBase"), det = Has(b, "lmTexDetail"), lm = Has(b, "lmTexLmap");
            if (base) r.kind = lm ? (det ? kLmapDetail : kLmap) : (det ? kDiffuseDetail : kDiffuse);
            r.name = r.kind >= 0 ? std::string("ctab:") + kKindName[r.kind] : "?";
        }
    } else if (r.name.empty()) r.name = "?";
    return r;
}
template <class S> const ShInfo& Info(S* s, bool pixel) {
    static const ShInfo none{"(fixa)", kNone}, noneVs{"(fixa)", fFixed};
    if (!s) return pixel ? none : noneVs;
    auto it = g_sh.find(s); if (it != g_sh.end()) return it->second;
    UINT n = 0; std::vector<char> code;
    if (SUCCEEDED(s->GetFunction(nullptr, &n)) && n) { code.resize(n); if (FAILED(s->GetFunction(code.data(), &n))) code.clear(); }
    ShInfo r = code.empty() ? ShInfo{"?", pixel ? kNone : fOther} : Classify(code.data(), code.size(), pixel);
    if (pixel && r.kind >= 0) Log("Albedo: ps %p = %s (cenario estatico, %s)", (void*)s, r.name.c_str(), kKindName[r.kind]);
    else if (g_probeCfg) Log("Albedo: %s %p = %s%s", pixel ? "ps" : "vs", (void*)s, r.name.c_str(), pixel ? "" : (std::string(" (") + kFamName[r.kind] + ")").c_str());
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
        if (SUCCEEDED(d->GetDepthStencilSurface(&ds)) && ds) { if (ds == vr::GameDepthSurface()) { g_needClear = true; g_has = false; ++g_pClears; shadow::OnGameDepthClear(); } ds->Release(); }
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
    g_mrt = false;
    if (g_npcCfg) {   // 8e-4: 2o alvo com o angulo da luz dos NPCs; se falhar, so a normal pela profundidade (como na 8e-2)
        if (FAILED(h = d->CreateTexture(sd.Width, sd.Height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &g_tex2, nullptr)) || FAILED(h = g_tex2->GetSurfaceLevel(0, &g_surf2)) ||
            (!g_psBase2 && FAILED(h = d->CreatePixelShader((const DWORD*)g_albedoBase2PS, &g_psBase2))) || (!g_psDetail2 && FAILED(h = d->CreatePixelShader((const DWORD*)g_albedoDetail2PS, &g_psDetail2))) ||
            (!g_psNpcBump && FAILED(h = d->CreatePixelShader((const DWORD*)g_albedoNpcBumpPS, &g_psNpcBump))) || (!g_psNpcFlat && FAILED(h = d->CreatePixelShader((const DWORD*)g_albedoNpcFlatPS, &g_psNpcFlat)))) {
            Log("Albedo: normal dos NPCs: recursos falharam 0x%08lx; fica a normal pela profundidade", h); g_npcCfg = 0;
            if (g_surf2) { g_surf2->Release(); g_surf2 = nullptr; } if (g_tex2) { g_tex2->Release(); g_tex2 = nullptr; }
        } else { g_mrt = true; Log("Albedo: normal dos NPCs: 2o alvo %ux%u (A8R8G8B8) criado", g_w, g_h); }
    }
    return true;
}

// ---- sonda: as duas passadas de um quadro. 8d-1: agrupadas por (vs, ps, estado). 8e-1: familias de vs, desenhos dos bracos, matrizes c0-c3.
// g_probe: 0 parada, 1 armada (comeca na 1a passada de um quadro), 2 gravando a 1a, 3 esperando a 2a, 4 gravando a 2a
int g_probe = 0;
unsigned g_passes = 0, g_autoAt = 1200; bool g_autoDone = false;
int g_passNo = 0, g_camEye = -1; bool g_camOk = false; float g_cView[16], g_cProj[16];          // da passada atual (SetPassCamera)
int g_prPass = 0, g_prEye = -1; bool g_prCamOk = false; float g_prView[16], g_prProj[16];       // da passada gravada
struct Agg { unsigned draws = 0, prims = 0, rep = 0; std::string first; };
std::map<std::string, Agg> g_agg;
unsigned g_pDraws, g_pBB, g_pStencil, g_pZwOther, g_pRep, g_pStatic, g_pConstFail;
unsigned g_fam[fCount], g_famOwn[fCount], g_famZ[fCount], g_famPrims[fCount];   // g_famZ: backbuffer + INTZ, sem mistura, escreve Z (candidatos ao buffer de cor e ao mapa de sombras)
bool g_refOk; float g_ref[16];                                                // c0-c3 mais comum dos Static_* da passada (em Analyze)
struct Sample { std::string vs; int fam, dk; bool own, wOk, palOk; float c[16], w[16], bone[12], pal[12]; };
std::vector<Sample> g_samples; std::map<std::string, int> g_sampN;   // ate 16 por (vs, bracos), 800 no total
std::vector<std::pair<std::vector<float>, unsigned>> g_statMats;      // c0-c3 distintos dos Static_* da passada e quantos desenhos usam cada um
bool Rec() { return g_probe == 2 || g_probe == 4; }
void StartProbe(int eye) {
    g_pDraws = g_pBB = g_pStencil = g_pZwOther = g_pRep = g_pStatic = g_pClears = g_pConstFail = 0; g_agg.clear(); g_samples.clear(); g_sampN.clear(); g_statMats.clear(); g_refOk = false;
    memset(g_fam, 0, sizeof g_fam); memset(g_famOwn, 0, sizeof g_famOwn); memset(g_famZ, 0, sizeof g_famZ); memset(g_famPrims, 0, sizeof g_famPrims);
    g_prPass = g_passNo; g_prEye = eye; g_prCamOk = g_camOk && g_camEye == eye; if (g_prCamOk) { memcpy(g_prView, g_cView, sizeof g_cView); memcpy(g_prProj, g_cProj, sizeof g_cProj); }
    Log("Albedo/sonda: gravando a passada %d do quadro (olho %d)", g_prPass, eye);
}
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
std::string TssDesc(IDirect3DDevice9* d) {      // sem pixel shader: como os estagios combinam textura e cor do vertice
    std::string r; const D3DTEXTURESTAGESTATETYPE ids[6] = {D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2};
    for (DWORD s = 0; s < 3; ++s) { DWORD v[6] = {}; for (int i = 0; i < 6; ++i) d->GetTextureStageState(s, ids[i], &v[i]);
        char t[96]; snprintf(t, sizeof t, " | tss%lu cor op%lu(%lu,%lu) alfa op%lu(%lu,%lu)", s, v[0], v[1], v[2], v[3], v[4], v[5]); r += t; if (v[0] == D3DTOP_DISABLE) break; }
    return r;
}
// 8e-2: movel sem ps: o estagio 0 usa a textura de s0 na cor (MODULATE* ou SELECTARG)
bool FfUsesTex0(IDirect3DDevice9* d) {
    DWORD op = 0, a1 = 0, a2 = 0; d->GetTextureStageState(0, D3DTSS_COLOROP, &op); d->GetTextureStageState(0, D3DTSS_COLORARG1, &a1); d->GetTextureStageState(0, D3DTSS_COLORARG2, &a2);
    DWORD tt = 0; d->GetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, &tt); if (tt & D3DTTFF_PROJECTED) return false;   // o ps nosso nao divide por z
    a1 &= D3DTA_SELECTMASK; a2 &= D3DTA_SELECTMASK;
    switch (op) {
    case D3DTOP_SELECTARG1: return a1 == D3DTA_TEXTURE;
    case D3DTOP_SELECTARG2: return a2 == D3DTA_TEXTURE;
    case D3DTOP_MODULATE: case D3DTOP_MODULATE2X: case D3DTOP_MODULATE4X: return a1 == D3DTA_TEXTURE || a2 == D3DTA_TEXTURE;
    default: return false;
    }
}
void Record(IDirect3DDevice9* d, IDirect3DPixelShader9* ps, int kind, bool bb, bool gd, bool rep, bool indexed, UINT pc) {
    IDirect3DVertexShader9* vs = nullptr; d->GetVertexShader(&vs);
    const ShInfo vi = Info(vs, false); const std::string pn = Info(ps, true).name; const int fam = vi.kind;   // copia: Info pode inserir no mapa
    const bool own = indexed && arms::OwnDraw(); const int dk = arms::DrawKind();                           // OwnDraw: so o DIP passa por MirroredDraw
    DWORD rs[9] = {}; const D3DRENDERSTATETYPE ids[9] = {D3DRS_ALPHABLENDENABLE, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAREF, D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ZFUNC, D3DRS_STENCILENABLE, D3DRS_FOGENABLE, D3DRS_CULLMODE};
    for (int i = 0; i < 9; ++i) d->GetRenderState(ids[i], &rs[i]);
    char k[480]; snprintf(k, sizeof k, "vs=%s ps=%s %s alvo=%s depth=%s blend=%lu atest=%lu(ref %lu) z=%lu zw=%lu zf=%lu sten=%lu fog=%lu cull=%lu%s%s", vi.name.c_str(), pn.c_str(), indexed ? "DIP" : "DP",
                          bb ? "BB" : "outro", gd ? "INTZ" : "outro", rs[0], rs[1], rs[2], rs[3], rs[4], rs[5], rs[6], rs[7], rs[8], own ? " BRACOS" : "", dk == 1 ? " [skin]" : dk == 2 ? " [rigido]" : "");
    Agg& a = g_agg[k]; ++a.draws; a.prims += pc; if (rep) ++a.rep;
    if (a.first.empty()) a.first = "tex0 " + TexDesc(d, 0) + " | tex1 " + TexDesc(d, 1) + " | tex2 " + TexDesc(d, 2) + " | tex3 " + TexDesc(d, 3) + " | " + DeclDesc(d) + (ps ? "" : TssDesc(d));
    ++g_pDraws; if (bb) ++g_pBB; if (rs[6]) ++g_pStencil; if (kind >= 0) ++g_pStatic; if (rep) ++g_pRep;
    if (bb && kind < 0 && rs[3] && rs[4]) ++g_pZwOther;
    if (fam >= 0 && fam < fCount) { ++g_fam[fam]; g_famPrims[fam] += pc; if (own) ++g_famOwn[fam]; if (bb && gd && !rs[0] && rs[3] && rs[4]) ++g_famZ[fam]; }
    if (vs) {
        float c[16];
        if (FAILED(d->GetVertexShaderConstantF(0, c, 4))) ++g_pConstFail;
        else if (fam == fStatic) {
            bool found = false;
            for (auto& e : g_statMats) { double m = 0, x = 0; for (int i = 0; i < 16; ++i) { m = std::max(m, (double)std::fabs(e.first[i])); x = std::max(x, (double)std::fabs(c[i] - e.first[i])); } if (x <= 1e-6 * std::max(m, 1e-30)) { ++e.second; found = true; break; } }
            if (!found && g_statMats.size() < 16) g_statMats.push_back({std::vector<float>(c, c + 16), 1u});
        } else if (g_samples.size() < 800 && g_sampN[vi.name + (own ? "+B" : "")]++ < 16) {
            Sample s; s.vs = vi.name; s.fam = fam; s.dk = dk; s.own = own; memcpy(s.c, c, sizeof c);
            s.wOk = dk == 2 && !*(volatile BYTE*)0x6f6eb5; if (s.wOk) memcpy(s.w, (const void*)0x6f6fd0, sizeof s.w);   // mundo da malha rigida (valido dentro do gancho)
            s.palOk = dk == 1; if (s.palOk) memcpy(s.pal, (const void*)0x78c0c0, sizeof s.pal);                           // osso 0 da paleta (3 linhas x 4)
            if (fam != fSkin || FAILED(d->GetVertexShaderConstantF(9, s.bone, 3))) memset(s.bone, 0, sizeof s.bone);
            g_samples.push_back(s);
        }
        vs->Release();
    }
}

// ---- 8e-1: matematica em double; matriz por linhas, vetor-linha como no D3DX (p' = p x M)
void Mul4(const double* a, const double* b, double* r) { for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) { double s = 0; for (int k = 0; k < 4; ++k) s += a[i * 4 + k] * b[k * 4 + j]; r[i * 4 + j] = s; } }
void Mul4f(const float* a, const float* b, float* r) { for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) { float s = 0; for (int k = 0; k < 4; ++k) s += a[i * 4 + k] * b[k * 4 + j]; r[i * 4 + j] = s; } }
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
void ToD(const float* f, double* d, bool tr) { for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) d[i * 4 + j] = tr ? f[j * 4 + i] : f[i * 4 + j]; }
double Rel(const double* a, const double* b, int n = 16) { double m = 0, e = 0; for (int i = 0; i < n; ++i) { m = std::max(m, std::fabs(b[i])); e = std::max(e, std::fabs(a[i] - b[i])); } return e / std::max(m, 1e-30); }
double Det3(const double* m, int st) { const double *a = m, *b = m + st, *c = m + 2 * st; return a[0] * (b[1] * c[2] - b[2] * c[1]) - a[1] * (b[0] * c[2] - b[2] * c[0]) + a[2] * (b[0] * c[1] - b[1] * c[0]); }
std::string M4s(const double* m) { char t[200]; snprintf(t, sizeof t, "[%.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g]", m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11], m[12], m[13], m[14], m[15]); return t; }

// Para a 8e-3: c0-c3 da sombra = matFinal x inv(VP do olho) x VP da lanterna. Aqui: VP do olho (do cenario e da camera do jogo), W = matFinal x inv(VP),
// se W confere com o mundo da malha rigida (0x6f6fd0) e se a ida e volta em float preserva matFinal.
void AnalyzeWith(const char* label, const double* vp, bool tr, bool detail) {
    double inv[16]; if (!Inv4(vp, inv)) { Log("Albedo/sonda: [%s] vista-projecao nao inversivel", label); return; }
    float vpf[16]; for (int i = 0; i < 16; ++i) vpf[i] = (float)vp[i];
    struct St { unsigned n = 0, own = 0, ident = 0, wN = 0, wOk = 0, wT = 0, bN = 0, bOk = 0; double rt = 0, wErr = 0; } st[fCount];
    std::map<std::string, int> shown;
    for (const Sample& s : g_samples) {
        double m[16], w[16]; ToD(s.c, m, tr); Mul4(m, inv, w);
        double id = 0; for (int i = 0; i < 16; ++i) id = std::max(id, std::fabs(w[i] - (i % 5 == 0 ? 1.0 : 0.0)));
        float wf[16], mf[16]; for (int i = 0; i < 16; ++i) wf[i] = (float)w[i];
        Mul4f(wf, vpf, mf); double md[16]; for (int i = 0; i < 16; ++i) md[i] = mf[i];
        const double rtErr = Rel(md, m);   // so precisao do float: sai pequeno mesmo com VP errada
        double wd = -1, wt = -1; if (s.wOk) { double x[16], y[16]; ToD(s.w, x, false); ToD(s.w, y, true); wd = Rel(w, x); wt = Rel(w, y); }
        double bErr = -1; if (s.palOk && s.fam == fSkin) { double x[12], y[12]; for (int i = 0; i < 12; ++i) { x[i] = s.bone[i]; y[i] = s.pal[i]; } bErr = Rel(x, y, 12); }
        St& t = st[s.fam]; ++t.n; t.own += s.own; t.ident += id < 1e-3; t.rt = std::max(t.rt, rtErr);
        if (s.wOk) { ++t.wN; t.wOk += wd < 1e-3; t.wT += wt < 1e-3; t.wErr = std::max(t.wErr, std::min(wd, wt)); }
        if (bErr >= 0) { ++t.bN; t.bOk += bErr < 1e-4; }
        if (detail && shown[s.vs + (s.own ? "+B" : "")]++ < 2) {
            Log("Albedo/sonda:   amostra vs=%s (%s%s%s): W = matFinal x inv(VP) %s det3 %.4f |W-I| %.2e | ida e volta float %.2e", s.vs.c_str(), kFamName[s.fam], s.own ? ", BRACOS" : "",
                s.dk == 1 ? ", skin" : s.dk == 2 ? ", rigido" : "", M4s(w).c_str(), Det3(w, 4), id, rtErr);
            if (s.wOk) { double x[16]; ToD(s.w, x, false); Log("Albedo/sonda:     mundo 0x6f6fd0 %s det3 %.4f | erro de W: direto %.2e, transposto %.2e", M4s(x).c_str(), Det3(x, 4), wd, wt); }
            if (s.palOk) { double p[12]; for (int i = 0; i < 12; ++i) p[i] = s.pal[i];
                Log("Albedo/sonda:     osso 0 da paleta [%.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g | %.4g %.4g %.4g %.4g] det3 %.4f | c9-c11 x paleta: erro %.2e", p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10], p[11], Det3(p, 4), bErr); }
        }
    }
    for (int f = 0; f < fCount; ++f) if (st[f].n)
        Log("Albedo/sonda: [%s] matrizes %s: %u desenhos (%u dos bracos), W~identidade %u, ida e volta float max %.2e | mundo 0x6f6fd0 confere %u (transposto %u) de %u, erro max %.2e | osso 0 em c9 = paleta %u de %u",
            label, kFamName[f], st[f].n, st[f].own, st[f].ident, st[f].rt, st[f].wOk, st[f].wT, st[f].wN, st[f].wErr, st[f].bOk, st[f].bN);
}
// Para a 8e-3: c0-c3 da sombra = matFinal x inv(VP do olho) x VP da lanterna. Aqui: duas VP do olho (camera do jogo e c0-c3 mais comum dos Static_*),
// W = matFinal x inv(VP) por familia, se W confere com o mundo da malha rigida (0x6f6fd0) e o osso 0 do skinning.
void Analyze() {
    double vpg[16] = {}, ref[16] = {}; bool tr = false;
    if (g_prCamOk) { double v[16], p[16]; ToD(g_prView, v, false); ToD(g_prProj, p, false); Mul4(v, p, vpg); }
    size_t best = 0; for (size_t i = 1; i < g_statMats.size(); ++i) if (g_statMats[i].second > g_statMats[best].second) best = i;
    g_refOk = !g_statMats.empty();
    if (g_refOk) memcpy(g_ref, g_statMats[best].first.data(), sizeof g_ref);
    { std::string cnt; for (auto& e : g_statMats) cnt += " " + std::to_string(e.second); Log("Albedo/sonda: c0-c3 distintos nos Static_*: %u (desenhos de cada:%s)", (unsigned)g_statMats.size(), cnt.c_str()); }
    if (g_refOk && g_prCamOk) {
        double rd[16], rt[16]; ToD(g_ref, rd, false); ToD(g_ref, rt, true);
        const double ed = Rel(rd, vpg), et = Rel(rt, vpg); tr = et < ed;
        Log("Albedo/sonda: c0-c3 do Static_* mais comum x vista*projecao da camera do jogo: erro relativo direto %.2e, transposto %.2e -> registradores = %s", ed, et, tr ? "COLUNAS (transposta)" : "LINHAS");
        Log("Albedo/sonda:   c0-c3 do cenario %s", M4s(tr ? rt : rd).c_str());
        Log("Albedo/sonda:   vista*projecao   %s", M4s(vpg).c_str());
        for (size_t i = 0; i < g_statMats.size(); ++i) if (i != best) { double x[16]; ToD(g_statMats[i].first.data(), x, tr); Log("Albedo/sonda:   outro c0-c3 de Static_* (%u desenhos) x vista*projecao: erro %.2e", g_statMats[i].second, Rel(x, vpg)); }
    } else Log("Albedo/sonda: comparacao incompleta: desenho Static_* %s, camera da passada %s", g_refOk ? "sim" : "NAO", g_prCamOk ? "sim" : "NAO");
    if (g_refOk) ToD(g_ref, ref, tr);
    if (g_prCamOk) AnalyzeWith("VP da camera", vpg, tr, true);
    if (g_refOk) AnalyzeWith("VP do cenario", ref, tr, !g_prCamOk);
    if (!g_prCamOk && !g_refOk) Log("Albedo/sonda: sem vista-projecao; matrizes nao analisadas (%u amostras)", (unsigned)g_samples.size());
}

void DumpProbe() {
    const bool full = g_prPass != 2;   // a 2a passada so com o resumo (a lista de grupos se repete)
    Log("Albedo/sonda: passada %d do quadro, olho %d: %u desenhos (%u no backbuffer), %u de cenario estatico, %u repetidos no buffer, %u com stencil ligado, %u outros que escrevem Z no backbuffer, %u limpezas do depth do jogo, %u leituras de c0-c3 falharam",
        g_prPass, g_prEye, g_pDraws, g_pBB, g_pStatic, g_pRep, g_pStencil, g_pZwOther, g_pClears, g_pConstFail);
    for (int f = 0; f < fCount; ++f) Log("Albedo/sonda:   familia %-8s %4u desenhos %7u prims, %u dos bracos, %u no backbuffer+INTZ sem mistura escrevendo Z", kFamName[f], g_fam[f], g_famPrims[f], g_famOwn[f], g_famZ[f]);
    if (full) {
        std::vector<std::pair<std::string, Agg>> v(g_agg.begin(), g_agg.end());
        std::sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second.draws > b.second.draws; });
        int n = 0;
        for (auto& e : v) { if (n++ >= 70) { Log("Albedo/sonda:   ... mais %d grupos", (int)v.size() - 70); break; }
            Log("Albedo/sonda:   %4u desenhos %6u prims (repetidos %u) | %s", e.second.draws, e.second.prims, e.second.rep, e.first.c_str()); Log("Albedo/sonda:        %s", e.second.first.c_str()); }
    }
    Analyze();
    g_agg.clear(); g_samples.clear();
}

// ---- estatistica de custo
LARGE_INTEGER g_qf; long long g_tick = 0; unsigned g_repEye[2], g_drawEye[2], g_statPasses = 0;

// kind: Kind do cenario (0-3) ou kObjNpc/kObjMov (8e-2, ps de base). mir: o desenho do jogo foi feito com o culling trocado (H_DIP, malha refletida).
enum { kObjNpc = 4, kObjMov = 5 };
unsigned g_repKind[3];   // cenario, NPCs, moveis (estatistica de 5 s)
void Repeat(IDirect3DDevice9* d, int kind, bool mir, bool lit, IDirect3DSurface9* rt, IDirect3DSurface9* ds, IDirect3DPixelShader9* ps, bool indexed, D3DPRIMITIVETYPE t, INT base, UINT mi, UINT nv, UINT start, UINT pc) {
    LARGE_INTEGER t0, t1; QueryPerformanceCounter(&t0);
    D3DVIEWPORT9 vp; d->GetViewport(&vp); RECT sr; d->GetScissorRect(&sr);
    DWORD fog = 0, srgb = 0, cw = 0xf; d->GetRenderState(D3DRS_FOGENABLE, &fog); d->GetRenderState(D3DRS_SRGBWRITEENABLE, &srgb); d->GetRenderState(D3DRS_COLORWRITEENABLE, &cw);
    // depth proprio (so cenario): sempre testa e escreve, mesmo que o jogo desenhe a cor com ZWRITE=0 ou ZFUNC=EQUAL depois de uma pre-passada de Z
    DWORD zen = 1, zw = 1, zf = D3DCMP_LESSEQUAL; d->GetRenderState(D3DRS_ZENABLE, &zen); d->GetRenderState(D3DRS_ZWRITEENABLE, &zw); d->GetRenderState(D3DRS_ZFUNC, &zf);
    d->SetRenderTarget(0, g_surf); d->SetDepthStencilSurface(g_dsurf);
    IDirect3DSurface9* rt1 = nullptr; bool mrt = g_mrt;   // 8e-4: 2o alvo (angulo da luz); todos os desenhos repetidos gravam nele
    if (mrt) { if (FAILED(d->GetRenderTarget(1, &rt1))) rt1 = nullptr;
        const HRESULT h = d->SetRenderTarget(1, g_surf2);
        if (FAILED(h)) { Log("Albedo: normal dos NPCs: SetRenderTarget(1) falhou 0x%08lx; fica a normal pela profundidade", h); g_mrt = mrt = false; g_npcCfg = 0; } }
    if (g_needClear) {   // primeira gravacao da passada: cor 0 e profundidade 1 (o viewport ja e o alvo inteiro, depois do SetRenderTarget)
        DWORD sc = 0; d->GetRenderState(D3DRS_SCISSORTESTENABLE, &sc); if (sc) d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
        d->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.0f, 0);
        if (sc) d->SetRenderState(D3DRS_SCISSORTESTENABLE, sc);
        g_needClear = false;
    }
    d->SetViewport(&vp); d->SetScissorRect(&sr);
    const bool det = kind == kLmapDetail || kind == kDiffuseDetail;
    bool npcN = false; float keep[36];
    if (mrt && kind == kObjNpc && lit && g_npcUser && shadow::LampWorld(g_lampW)) {
        // luz do vs do jogo: L = c89*dx + c91*dy + c93*dz + c87, com d = pos - c86 (mundo). c86 = 0, gradientes = -I, c87 = lanterna => L = lanterna - pos
        if (SUCCEEDED(d->GetVertexShaderConstantF(86, keep, 9))) {
            const float z4[4] = {0, 0, 0, 0}, lw[4] = {g_lampW[0], g_lampW[1], g_lampW[2], 1}, gx[4] = {-1, 0, 0, 0}, gy[4] = {0, -1, 0, 0}, gz[4] = {0, 0, -1, 0};
            d->SetVertexShaderConstantF(86, z4, 1); d->SetVertexShaderConstantF(87, lw, 1); d->SetVertexShaderConstantF(89, gx, 1); d->SetVertexShaderConstantF(91, gy, 1); d->SetVertexShaderConstantF(93, gz, 1);
            IDirect3DBaseTexture9* nt = nullptr; d->GetTexture(1, &nt);
            d->SetPixelShader(nt ? g_psNpcBump : g_psNpcFlat); if (nt) nt->Release();
            npcN = true; ++g_npcLit;
        }
    }
    if (!npcN) d->SetPixelShader(mrt ? (det ? g_psDetail2 : g_psBase2) : (det ? g_psDetail : g_psBase));
    if (fog) d->SetRenderState(D3DRS_FOGENABLE, FALSE);          // a neblina fixa tambem vale para ps_2_0
    if (srgb) d->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
    if (cw != 0xf) d->SetRenderState(D3DRS_COLORWRITEENABLE, 0xf);
    if (zen != D3DZB_TRUE) d->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    if (!zw) d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    if (zf != D3DCMP_LESSEQUAL) d->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    DWORD cull = D3DCULL_NONE; if (mir) d->GetRenderState(D3DRS_CULLMODE, &cull);
    if (cull != D3DCULL_NONE) d->SetRenderState(D3DRS_CULLMODE, cull == D3DCULL_CW ? D3DCULL_CCW : D3DCULL_CW);   // igual ao desenho do jogo em H_DIP
    if (indexed) o_dip(d, t, base, mi, nv, start, pc); else o_dp(d, t, start, pc);
    if (cull != D3DCULL_NONE) d->SetRenderState(D3DRS_CULLMODE, cull);
    if (npcN) d->SetVertexShaderConstantF(86, keep, 9);   // o jogo guarda as constantes em cache: voltam exatamente
    if (mrt) d->SetRenderTarget(1, rt1); if (rt1) rt1->Release();
    if (fog) d->SetRenderState(D3DRS_FOGENABLE, fog);
    if (srgb) d->SetRenderState(D3DRS_SRGBWRITEENABLE, srgb);
    if (cw != 0xf) d->SetRenderState(D3DRS_COLORWRITEENABLE, cw);
    if (zen != D3DZB_TRUE) d->SetRenderState(D3DRS_ZENABLE, zen);
    if (!zw) d->SetRenderState(D3DRS_ZWRITEENABLE, zw);
    if (zf != D3DCMP_LESSEQUAL) d->SetRenderState(D3DRS_ZFUNC, zf);
    d->SetPixelShader(ps);
    d->SetRenderTarget(0, rt); d->SetDepthStencilSurface(ds); d->SetViewport(&vp); d->SetScissorRect(&sr);
    g_has = true; ++g_repEye[g_eye & 1]; ++g_repKind[kind == kObjNpc ? 1 : kind == kObjMov ? 2 : 0];
    QueryPerformanceCounter(&t1); g_tick += t1.QuadPart - t0.QuadPart;
}
}  // namespace

void Init(const char* ini) {
    g_on = GetPrivateProfileIntA("Light", "Albedo", 1, ini);   // so vale depois de InstallHooks (sem ela, g_on fica 0)
    g_mask = GetPrivateProfileIntA("Light", "AlbedoShaders", 15, ini);
    g_objMask = GetPrivateProfileIntA("Light", "AlbedoObjects", 3, ini);
    g_npcCfg = GetPrivateProfileIntA("Light", "NpcNormal", 1, ini); g_npcKey = GetPrivateProfileIntA("Light", "NpcNormalKey", VK_F2, ini);
    Log("Albedo: [Light] NpcNormal=%d NpcNormalKey=%d", g_npcCfg, g_npcKey);
    g_viewKey = GetPrivateProfileIntA("Light", "AlbedoViewKey", VK_F5, ini);
    g_probeCfg = GetPrivateProfileIntA("Light", "AlbedoProbe", 1, ini);
    g_eps = GetPrivateProfileIntA("Light", "AlbedoEpsPpm", 1, ini) / 1e6f;
    QueryPerformanceFrequency(&g_qf);
    if (g_on && g_files.empty()) LoadShaderFiles();
    Log("Albedo: [Light] Albedo=%d AlbedoShaders=%d AlbedoObjects=%d AlbedoViewKey=%d AlbedoProbe=%d AlbedoEpsPpm=%.0f", g_on, g_mask, g_objMask, g_viewKey, g_probeCfg, g_eps * 1e6f);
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

void AfterDraw(IDirect3DDevice9* d, unsigned serial, int eye, bool indexed, bool mir, D3DPRIMITIVETYPE t, INT base, UINT mi, UINT nv, UINT start, UINT pc) {
    if (!g_on || !serial || !d) return;
    if (serial != g_serial) {          // passada nova (um olho)
        g_serial = serial; g_eye = eye; g_needClear = true; g_has = false; g_bb = nullptr; ++g_passes;
        if (Rec()) { DumpProbe(); g_probe = g_probe == 2 ? 3 : 0; }      // passada terminou sem passe de gamma no meio
        if (g_probe == 3) { StartProbe(eye); g_probe = 4; }
        else if ((g_probe == 1 || (g_probeCfg && !g_autoDone && g_passes >= g_autoAt)) && g_passNo == 1) {   // sempre as duas passadas do mesmo quadro
            if (g_passes >= g_autoAt) g_autoDone = true;
            StartProbe(eye); g_probe = 2;
        }
        if (++g_statPasses >= 600) {    // ~5 s
            Log("Albedo: por passada: olho esq %.0f repetidos de %.0f desenhos, olho dir %.0f de %.0f (cenario %.0f, NPCs %.0f [%.0f com a normal do vertice], moveis %.0f) | CPU das repeticoes %.2f ms por quadro (2 olhos)",
                g_repEye[0] * 2.0 / g_statPasses, g_drawEye[0] * 2.0 / g_statPasses, g_repEye[1] * 2.0 / g_statPasses, g_drawEye[1] * 2.0 / g_statPasses,
                g_repKind[0] * 1.0 / g_statPasses, g_repKind[1] * 1.0 / g_statPasses, g_npcLit * 1.0 / g_statPasses, g_repKind[2] * 1.0 / g_statPasses, g_tick * 1000.0 / g_qf.QuadPart / (g_statPasses / 2.0));
            g_statPasses = 0; g_tick = 0; g_repEye[0] = g_repEye[1] = g_drawEye[0] = g_drawEye[1] = 0; memset(g_repKind, 0, sizeof g_repKind); g_npcLit = 0;
        }
    }
    ++g_drawEye[eye & 1];
    if (shadow::Recording()) {   // 8e-3: projetores = cenario (vs Static_*), NPCs e moveis (como na 8e-2), opacos no backbuffer + INTZ do jogo; bracos e arma nunca
        IDirect3DVertexShader9* vs = nullptr; d->GetVertexShader(&vs);
        if (vs) {
            const ShInfo& vi = Info(vs, false); const int fam = vi.kind, vo = vi.obj; vs->Release();
            if (fam == fStatic || (vo && indexed && arms::DrawHooks() && !arms::OwnDraw())) {
                IDirect3DSurface9 *rt = nullptr, *ds = nullptr; d->GetRenderTarget(0, &rt); d->GetDepthStencilSurface(&ds);
                if (!g_bb) { IDirect3DSurface9* b = nullptr; if (SUCCEEDED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &b)) && b) { g_bb = b; b->Release(); } }
                DWORD blend = 0; d->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
                const bool cast = rt && rt == g_bb && ds && ds == vr::GameDepthSurface() && !blend;
                if (rt) rt->Release(); if (ds) ds->Release();
                if (cast) shadow::Draw(d, fam == fStatic, mir, indexed, t, base, mi, nv, start, pc);
            }
        }
    }
    IDirect3DPixelShader9* ps = nullptr; d->GetPixelShader(&ps);
    const ShInfo& pi = Info(ps, true); const int kind = pi.kind, psObj = pi.obj;
    // 8e-2: NPC = vs Skinning de cena + ps Skinning_0/BumpSpec; movel = vs Movable sem ps, textura no estagio 0. Bracos e arma (OwnDraw, so no DIP) ficam de fora
    int obj = 0; bool lit = false;
    if (kind < 0 && g_objMask && indexed && (!ps || psObj) && arms::DrawHooks() && !arms::OwnDraw()) {   // sem os ganchos (Hand=R) nao ha como separar os bracos
        IDirect3DVertexShader9* vs = nullptr; d->GetVertexShader(&vs);
        if (vs) { const ShInfo& vi = Info(vs, false); const int vo = vi.obj; const bool vl = vi.lit; vs->Release();
            if (vo == 1 && ps && (g_objMask & 1)) { obj = kObjNpc; lit = vl; }
            else if (vo == 2 && !ps && (g_objMask & 2) && FfUsesTex0(d)) obj = kObjMov; }
    }
    const bool want = (kind >= 0 && (g_mask >> kind & 1)) || obj;
    if (!want && !Rec()) { if (ps) ps->Release(); return; }
    IDirect3DSurface9 *rt = nullptr, *ds = nullptr; d->GetRenderTarget(0, &rt); d->GetDepthStencilSurface(&ds);
    if (!g_bb) { IDirect3DSurface9* b = nullptr; if (SUCCEEDED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &b)) && b) { g_bb = b; b->Release(); } }
    const bool bb = rt && rt == g_bb, gd = ds && ds == vr::GameDepthSurface();
    DWORD blend = 0; d->GetRenderState(D3DRS_ALPHABLENDENABLE, &blend);
    bool ok = want && bb && gd && !blend;
    if (ok && obj) {   // so opacos que escrevem Z, com a textura de cor presente
        DWORD at = 0, ze = 0, zw = 0; d->GetRenderState(D3DRS_ALPHATESTENABLE, &at); d->GetRenderState(D3DRS_ZENABLE, &ze); d->GetRenderState(D3DRS_ZWRITEENABLE, &zw);
        IDirect3DBaseTexture9* t0 = nullptr; d->GetTexture(0, &t0); ok = !at && ze && zw && t0; if (t0) t0->Release();
    }
    const bool rep = ok && Ensure(d);
    if (rep) Repeat(d, obj ? obj : kind, mir, lit, rt, ds, ps, indexed, t, base, mi, nv, start, pc);
    if (Rec()) Record(d, ps, kind, bb, gd, rep, indexed, pc);
    if (rt) rt->Release(); if (ds) ds->Release(); if (ps) ps->Release();
}

bool Consume(IDirect3DDevice9* dev, View* out) {
    const bool has = g_on && g_has && g_tex;
    if (Rec()) { DumpProbe(); g_probe = g_probe == 2 ? 3 : 0; }
    g_has = false; g_needClear = true;
    out->color = g_tex; out->depth = g_dtex; out->ps = nullptr; out->has = has; out->eps = g_eps; out->normal = has && g_mrt ? g_tex2 : nullptr;   // fase 8d-2: a luz nova le o buffer com ou sem a vista
    if (!g_view || !g_tex) return false;
    if (!g_psView && FAILED(dev->CreatePixelShader((const DWORD*)g_albedoViewPS, &g_psView))) { Log("Albedo: shader da vista falhou"); g_view = false; return false; }
    out->ps = g_psView;
    return true;
}

bool IsSky(IDirect3DDevice9* d) {
    IDirect3DVertexShader9* vs = nullptr; d->GetVertexShader(&vs);
    if (!vs) return false;
    const bool sky = Info(vs, false).name.find("Skydome") != std::string::npos; vs->Release();
    return sky;
}

void PollKeys() {
    static bool down = false;
    if (!g_on) return;
    const bool k = g_viewKey && (GetAsyncKeyState(g_viewKey) & 0x8000) != 0;
    if (k && !down) {
        g_view = !g_view;
        Log("Albedo: vista do buffer de cor %s%s", g_view ? "LIGADA" : "desligada", g_view && !g_tex ? " (buffer ainda nao criado: nenhum desenho de cenario repetido)" : "");
        if (g_view && g_probeCfg && g_probe == 0) g_probe = 1;
    }
    down = k;
    static bool nDown = false;   // 8e-4: liga/desliga a normal de vertice dos NPCs (comparar com a normal pela profundidade)
    const bool nk = g_npcKey && g_npcCfg && (GetAsyncKeyState(g_npcKey) & 0x8000) != 0;
    if (nk && !nDown) { g_npcUser = !g_npcUser; Log("Albedo: normal de vertice dos NPCs %s (tecla)", g_npcUser ? "LIGADA" : "desligada (normal pela profundidade)"); }
    nDown = nk;
}

void Release() {
    if (g_surf) { g_surf->Release(); g_surf = nullptr; } if (g_tex) { g_tex->Release(); g_tex = nullptr; }
    if (g_dsurf) { g_dsurf->Release(); g_dsurf = nullptr; } if (g_dtex) { g_dtex->Release(); g_dtex = nullptr; }
    if (g_surf2) { g_surf2->Release(); g_surf2 = nullptr; } if (g_tex2) { g_tex2->Release(); g_tex2 = nullptr; } g_mrt = false;
    g_bb = nullptr; g_has = false; g_needClear = true;
}

void SetPassCamera(int pass, int eye, const float view[16], const float proj[16]) {
    g_passNo = pass; g_camEye = eye; g_camOk = view && proj;
    if (g_camOk) { memcpy(g_cView, view, sizeof g_cView); memcpy(g_cProj, proj, sizeof g_cProj); }
}

void ProbeFormats(IDirect3DDevice9* dev) {
    static bool done = false;
    if (done || !g_probeCfg || !dev) return;
    done = true;
    IDirect3D9* d3d = nullptr; D3DDEVICE_CREATION_PARAMETERS cp{}; D3DDISPLAYMODE dm{}; D3DCAPS9 caps{};
    if (FAILED(dev->GetDirect3D(&d3d)) || !d3d) { Log("Sombra/sonda: sem IDirect3D9"); return; }
    dev->GetCreationParameters(&cp); dev->GetDisplayMode(0, &dm); dev->GetDeviceCaps(&caps);
    const D3DFORMAT af = dm.Format ? dm.Format : D3DFMT_X8R8G8B8;
    Log("Sombra/sonda: device flags 0x%lx (PUREDEVICE %d) | vs 0x%lx ps 0x%lx | MaxVertexShaderConst %lu | RTs simultaneos %lu | textura max %lux%lu | formato da tela %d",
        cp.BehaviorFlags, (cp.BehaviorFlags & D3DCREATE_PUREDEVICE) ? 1 : 0, caps.VertexShaderVersion, caps.PixelShaderVersion, caps.MaxVertexShaderConst, caps.NumSimultaneousRTs, caps.MaxTextureWidth, caps.MaxTextureHeight, (int)af);
    const D3DFORMAT kNull = (D3DFORMAT)MAKEFOURCC('N', 'U', 'L', 'L');
    struct T { const char* n; D3DFORMAT f; DWORD use; bool tex; };
    const T t[] = {{"NULL", kNull, D3DUSAGE_RENDERTARGET, false}, {"INTZ", kIntz, D3DUSAGE_DEPTHSTENCIL, true}, {"DF24", (D3DFORMAT)MAKEFOURCC('D', 'F', '2', '4'), D3DUSAGE_DEPTHSTENCIL, true},
                   {"DF16", (D3DFORMAT)MAKEFOURCC('D', 'F', '1', '6'), D3DUSAGE_DEPTHSTENCIL, true}, {"D24X8", D3DFMT_D24X8, D3DUSAGE_DEPTHSTENCIL, true}, {"D16", D3DFMT_D16, D3DUSAGE_DEPTHSTENCIL, true},
                   {"R32F", D3DFMT_R32F, D3DUSAGE_RENDERTARGET, true}, {"R16F", D3DFMT_R16F, D3DUSAGE_RENDERTARGET, true}};
    for (const T& e : t) {
        const HRESULT hc = d3d->CheckDeviceFormat(cp.AdapterOrdinal, cp.DeviceType, af, e.use, e.tex ? D3DRTYPE_TEXTURE : D3DRTYPE_SURFACE, e.f);
        char line[240]; int o = snprintf(line, sizeof line, "Sombra/sonda: %-5s %s: Check 0x%08lx", e.n, e.tex ? "textura" : "alvo", hc);
        if (e.use == D3DUSAGE_DEPTHSTENCIL) o += snprintf(line + o, sizeof line - o, ", com alvo NULL 0x%08lx", d3d->CheckDepthStencilMatch(cp.AdapterOrdinal, cp.DeviceType, af, kNull, e.f));
        for (UINT sz : {512u, 1024u, 2048u}) {
            HRESULT hr; IUnknown* u = nullptr;
            if (e.tex) { IDirect3DTexture9* x = nullptr; hr = dev->CreateTexture(sz, sz, 1, e.use, e.f, D3DPOOL_DEFAULT, &x, nullptr); u = x; }
            else { IDirect3DSurface9* x = nullptr; hr = dev->CreateRenderTarget(sz, sz, e.f, D3DMULTISAMPLE_NONE, 0, FALSE, &x, nullptr); u = x; }
            if (u) u->Release();
            o += snprintf(line + o, sizeof line - o, " | cria %u: 0x%08lx", sz, hr);
        }
        Log("%s", line);
    }
    // uso de verdade: alvo NULL + INTZ 1024, so profundidade
    IDirect3DSurface9 *nrt = nullptr, *zs = nullptr; IDirect3DTexture9* zt = nullptr;
    const HRESULT h1 = dev->CreateRenderTarget(1024, 1024, kNull, D3DMULTISAMPLE_NONE, 0, FALSE, &nrt, nullptr), h2 = dev->CreateTexture(1024, 1024, 1, D3DUSAGE_DEPTHSTENCIL, kIntz, D3DPOOL_DEFAULT, &zt, nullptr);
    HRESULT h3 = E_FAIL, h4 = E_FAIL, h5 = E_FAIL;
    if (SUCCEEDED(h1) && SUCCEEDED(h2) && SUCCEEDED(zt->GetSurfaceLevel(0, &zs))) {
        IDirect3DSurface9 *rt = nullptr, *ds = nullptr; D3DVIEWPORT9 vp; dev->GetViewport(&vp); dev->GetRenderTarget(0, &rt); dev->GetDepthStencilSurface(&ds);
        h3 = dev->SetRenderTarget(0, nrt); h4 = dev->SetDepthStencilSurface(zs); h5 = dev->Clear(0, nullptr, D3DCLEAR_ZBUFFER, 0, 1.0f, 0);
        dev->SetRenderTarget(0, rt); dev->SetDepthStencilSurface(ds); dev->SetViewport(&vp);
        if (rt) rt->Release(); if (ds) ds->Release();
    }
    Log("Sombra/sonda: alvo NULL 1024 + INTZ 1024: cria 0x%08lx / 0x%08lx, SetRenderTarget 0x%08lx, SetDepthStencilSurface 0x%08lx, Clear 0x%08lx", h1, h2, h3, h4, h5);
    if (zs) zs->Release(); if (zt) zt->Release(); if (nrt) nrt->Release();
    d3d->Release();
}
}  // namespace albedo
