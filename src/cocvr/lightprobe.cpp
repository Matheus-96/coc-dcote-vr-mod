#include "lightprobe.h"
#include "depth_ps.h"
#include <cstdio>
#include <cstring>
void Log(const char* fmt, ...);

namespace lightprobe {
namespace {
const D3DFORMAT kIntz = (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z'), kRawz = (D3DFORMAT)MAKEFOURCC('R', 'A', 'W', 'Z');
const D3DFORMAT kDf16 = (D3DFORMAT)MAKEFOURCC('D', 'F', '1', '6'), kDf24 = (D3DFORMAT)MAKEFOURCC('D', 'F', '2', '4');
struct Fmt { D3DFORMAT f; const char* n; };

bool Supports(IDirect3D9* d3d, D3DFORMAT adapter, D3DFORMAT f) {
    return SUCCEEDED(d3d->CheckDeviceFormat(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, adapter, D3DUSAGE_DEPTHSTENCIL, D3DRTYPE_TEXTURE, f));
}

// Teste funcional: desenha uma rampa de Z (0.25 -> 0.75) num INTZ, amostra o INTZ num passe e le o resultado de volta.
void FunctionalTest(IDirect3DDevice9* dev, D3DFORMAT zf, const char* name) {
    const UINT N = 64;
    IDirect3DTexture9 *zt = nullptr, *ct = nullptr; IDirect3DSurface9 *zs = nullptr, *cs = nullptr, *sys = nullptr, *oldRt = nullptr, *oldDs = nullptr;
    IDirect3DPixelShader9* ps = nullptr; IDirect3DStateBlock9* sb = nullptr; bool restore = false;
    HRESULT h = dev->CreateTexture(N, N, 1, D3DUSAGE_DEPTHSTENCIL, zf, D3DPOOL_DEFAULT, &zt, nullptr);
    if (FAILED(h)) { Log("Luz/sonda: CreateTexture %s falhou 0x%08lx", name, h); goto done; }
    if (FAILED(h = dev->CreateTexture(N, N, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &ct, nullptr))) { Log("Luz/sonda: textura de cor falhou 0x%08lx", h); goto done; }
    if (FAILED(h = dev->CreateOffscreenPlainSurface(N, N, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &sys, nullptr))) { Log("Luz/sonda: superficie de leitura falhou 0x%08lx", h); goto done; }
    if (FAILED(h = dev->CreatePixelShader((const DWORD*)g_depthPS, &ps))) { Log("Luz/sonda: pixel shader falhou 0x%08lx", h); goto done; }
    if (FAILED(h = dev->CreateStateBlock(D3DSBT_ALL, &sb))) { Log("Luz/sonda: state block falhou 0x%08lx", h); goto done; }
    zt->GetSurfaceLevel(0, &zs); ct->GetSurfaceLevel(0, &cs);
    sb->Capture(); dev->GetRenderTarget(0, &oldRt); dev->GetDepthStencilSurface(&oldDs); restore = true;
    {
        D3DVIEWPORT9 vp = {0, 0, N, N, 0, 1}; dev->SetViewport(&vp);
        dev->SetVertexShader(nullptr); dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
        const DWORD rs[][2] = {{D3DRS_ALPHABLENDENABLE, 0}, {D3DRS_ALPHATESTENABLE, 0}, {D3DRS_CULLMODE, D3DCULL_NONE}, {D3DRS_STENCILENABLE, 0}, {D3DRS_SCISSORTESTENABLE, 0},
                               {D3DRS_FOGENABLE, 0}, {D3DRS_SRGBWRITEENABLE, 0}, {D3DRS_COLORWRITEENABLE, 0xf}, {D3DRS_FILLMODE, D3DFILL_SOLID}, {D3DRS_CLIPPLANEENABLE, 0}};
        for (auto& r : rs) dev->SetRenderState((D3DRENDERSTATETYPE)r[0], r[1]);
        const float W = (float)N - 0.5f, H = (float)N - 0.5f;
        struct V { float x, y, z, w, u, v; };
        // passe 1: escreve Z (rampa) no INTZ; a cor vai para a textura de cor (descartada)
        dev->SetRenderTarget(0, cs); dev->SetDepthStencilSurface(zs);
        dev->SetPixelShader(nullptr); dev->SetTexture(0, nullptr);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_DISABLE); dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
        dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xff000000, 1.0f, 0);
        dev->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE); dev->SetRenderState(D3DRS_ZWRITEENABLE, TRUE); dev->SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS);
        V a[4] = {{-0.5f, -0.5f, 0.25f, 1, 0, 0}, {W, -0.5f, 0.75f, 1, 1, 0}, {-0.5f, H, 0.25f, 1, 0, 1}, {W, H, 0.75f, 1, 1, 1}};
        bool ok1 = SUCCEEDED(dev->BeginScene());
        if (ok1) { ok1 = SUCCEEDED(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, a, sizeof(V))); dev->EndScene(); }
        // passe 2: amostra o INTZ no pixel shader e escreve como cinza na textura de cor
        dev->SetDepthStencilSurface(nullptr); dev->SetRenderTarget(0, cs);
        dev->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE); dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        dev->SetPixelShader(ps); dev->SetTexture(0, zt);
        dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT); dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT); dev->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        dev->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP); dev->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        dev->Clear(0, nullptr, D3DCLEAR_TARGET, 0xffff00ff, 1.0f, 0);   // magenta: se continuar assim, o passe 2 nao desenhou
        bool ok2 = SUCCEEDED(dev->BeginScene());
        if (ok2) { ok2 = SUCCEEDED(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, a, sizeof(V))); dev->EndScene(); }
        D3DLOCKED_RECT lr;
        if (SUCCEEDED(h = dev->GetRenderTargetData(cs, sys)) && SUCCEEDED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
            const BYTE* row = (const BYTE*)lr.pBits + (size_t)(N / 2) * lr.Pitch;
            auto px = [&](UINT x) { const BYTE* p = row + x * 4; return (unsigned)p[2]; };   // canal vermelho
            Log("Luz/sonda: %s | passe1=%d passe2=%d | cinza em x=4/32/59 (esperado ~70/128/186 se a rampa 0.25..0.75 foi lida): %u %u %u | pixel (32): B=%u G=%u R=%u",
                name, (int)ok1, (int)ok2, px(4), px(32), px(59), row[32 * 4], row[32 * 4 + 1], row[32 * 4 + 2]);
            const bool magenta = row[32 * 4] == 255 && row[32 * 4 + 1] == 0 && row[32 * 4 + 2] == 255;
            const unsigned lo = px(4), mid = px(32), hi = px(59);
            Log("Luz/sonda: VEREDITO %s = %s", name, magenta ? "passe 2 nao desenhou" : (lo < mid && mid < hi && hi > 150 ? "profundidade LEGIVEL (rampa crescente)" : "profundidade ilegivel ou valores fora do esperado"));
            sys->UnlockRect();
        } else Log("Luz/sonda: leitura de volta falhou 0x%08lx", h);
    }
done:
    if (restore) { dev->SetRenderTarget(0, oldRt); dev->SetDepthStencilSurface(oldDs); sb->Apply(); }
    if (oldRt) oldRt->Release(); if (oldDs) oldDs->Release();
    if (sb) sb->Release(); if (ps) ps->Release(); if (sys) sys->Release(); if (cs) cs->Release(); if (zs) zs->Release(); if (ct) ct->Release(); if (zt) zt->Release();
}
}  // namespace

void Run(IDirect3DDevice9* dev) {
    IDirect3D9* d3d = nullptr; D3DDISPLAYMODE dm{}; D3DCAPS9 caps{};
    dev->GetDirect3D(&d3d); dev->GetDisplayMode(0, &dm); dev->GetDeviceCaps(&caps);
    IDirect3DSurface9 *ds = nullptr, *bb = nullptr;
    if (SUCCEEDED(dev->GetDepthStencilSurface(&ds)) && ds) { D3DSURFACE_DESC d; ds->GetDesc(&d); Log("Luz/sonda: depth do jogo %ux%u fmt %d multisample=%d (lockavel nao testado)", d.Width, d.Height, (int)d.Format, (int)d.MultiSampleType); ds->Release(); }
    else Log("Luz/sonda: o jogo nao tem depth ligado neste momento");
    if (SUCCEEDED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) { D3DSURFACE_DESC d; bb->GetDesc(&d); Log("Luz/sonda: backbuffer %ux%u fmt %d multisample=%d", d.Width, d.Height, (int)d.Format, (int)d.MultiSampleType); bb->Release(); }
    Log("Luz/sonda: PixelShaderVersion=0x%08lx adaptador fmt %d", caps.PixelShaderVersion, (int)dm.Format);
    if (!d3d) { Log("Luz/sonda: sem IDirect3D9"); return; }
    const Fmt fmts[] = {{kIntz, "INTZ"}, {kDf24, "DF24"}, {kDf16, "DF16"}, {kRawz, "RAWZ"}, {D3DFMT_D24S8, "D24S8"}, {D3DFMT_D16, "D16"}, {D3DFMT_D32F_LOCKABLE, "D32F_LOCKABLE"}};
    bool intz = false;
    for (auto& f : fmts) { const bool s = Supports(d3d, dm.Format, f.f); Log("Luz/sonda: CheckDeviceFormat textura-profundidade %s = %s", f.n, s ? "SIM" : "nao"); if (f.f == kIntz) intz = s; }
    d3d->Release();
    if (intz) FunctionalTest(dev, kIntz, "INTZ"); else Log("Luz/sonda: INTZ ausente; sem teste funcional (investigar Projector1 do jogo)");
}
}  // namespace lightprobe
