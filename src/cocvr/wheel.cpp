// wheel.cpp - fase 10: roda de armas (docs/04, rodada 12).
// Teclas 1-8 (acoes 25..32): crowbar, knife, pistol, revolver, shotgun, carbine, tommy gun, lightning gun.
// Indice da arma (ArmsMain+0xa0 = CoCWeapons), medido no log: 1 revolver, 2 shotgun, 3 crowbar, 4 knife, 5 pistol, 6 tommy gun, 7 carbine, 8 lightning gun.
// NAO e o numero passado a 0x4b49b0 (docs/01). Textos desenhados no jogo sempre em ingles.
#include <windows.h>
#include <cstdio>
#include <vector>
#include "wheel.h"
#include "wheelmath.h"
#include "wheelart.h"
#include "lightmath.h"
#include "arms.h"

void Log(const char* fmt, ...);
bool LanternToggle();   // cocvr.cpp
bool LanternOn();

namespace wheel {
namespace {
const float kHoldS = 0.2f, kDead = 0.045f, kRadius = 0.18f, kW = 0.092f, kH = kW * wheelart::kCellH / wheelart::kCellW;
const int kHands = -1, kLamp = -2;
struct Item { int weapon, action; };   // weapon: indice em CoCWeapons; action: acao do jogo (bN). Nome e silhueta: wheelart.h
const Item kItem[wheelmath::kItems] = {   // posicao fixa, do alto em sentido horario
    {kHands, 7}, {1, 28}, {5, 27}, {2, 29}, {7, 30}, {kLamp, 0}, {6, 31}, {8, 32}, {3, 25}, {4, 26}};

int g_btn = -1; bool g_codeOk = false;
bool g_down = false, g_owned = false, g_open = false, g_anchored = false; double g_t0 = 0; unsigned g_seen = 0; bool g_seenInit = false;
int g_sel = -1; bool g_have[wheelmath::kItems];     // o que aparece; g_on_ = selecionavel
bool g_can[wheelmath::kItems];
float g_anchor[3], g_right[3]; vr::Stereo g_st{};
int g_cur = 0, g_prev = 0;                           // arma atual e a anterior (o jogo so guarda a anterior no ciclo dele)

int Hand() { return g_btn == vr::BtnX || g_btn == vr::BtnY || g_btn == vr::BtnLStick || g_btn == vr::BtnLTrig || g_btn == vr::BtnLGrip ? 0 : 1; }
bool Owned(int weapon) {                             // Inventario::Tem = 0x42a4b0 (o mesmo teste que o jogo faz antes de equipar)
    if (!g_codeOk) return false;
    typedef void*(__cdecl* Inv_t)(); typedef bool(__fastcall* Has_t)(void*, void*, int);
    __try { return ((Has_t)0x42a4b0)(((Inv_t)0x42add0)(), nullptr, weapon); } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool Visible() {                                     // arma na mao
    if (arms::Enabled()) return arms::WeaponId() >= 0;
    int i = 0; bool s = false; return arms::CurrentWeapon(&i, &s) && s;
}
void Track() {
    int i = 0; bool s = false; if (!arms::CurrentWeapon(&i, &s) || i <= 0 || i == g_cur) return;
    g_prev = g_cur; g_cur = i;
}
void Refresh() {
    const bool two = arms::TwoHanded();
    for (int i = 0; i < wheelmath::kItems; ++i) {
        const int w = kItem[i].weapon;
        g_have[i] = w < 0 || Owned(w);
        g_can[i] = g_have[i] && !(w == kLamp && two);
    }
}
int Select() {                                       // item escolhido -> acao do jogo (0 = nenhuma)
    if (g_sel < 0) { Log("Roda: fechada sem escolha"); return 0; }
    const Item& it = kItem[g_sel];
    if (it.weapon == kLamp) { const bool on = LanternToggle(); Log("Roda: lanterna %s", on ? "ligada" : "desligada"); return 0; }
    const bool vis = Visible();
    const bool need = it.weapon == kHands ? vis : !(vis && it.weapon == g_cur);
    Log("Roda: item %d (arma %d), atual %d %s -> %s %d", g_sel, it.weapon, g_cur, vis ? "na mao" : "guardada", need ? "acao" : "nada a fazer", need ? it.action : 0);
    return need ? it.action : 0;
}
}  // namespace

void Init(int button, bool codeOk) { g_btn = button; g_codeOk = codeOk; }
int Button() { return g_btn; }
bool Owns() { return g_owned; }

int Update(const vr::Pad& p, bool playing, double now, int acts[2]) {
    if (g_btn < 0) return 0;
    if (!g_seenInit) { g_seen = p.presses[g_btn]; g_seenInit = true; }
    const bool pressed = p.presses[g_btn] != g_seen; g_seen = p.presses[g_btn];
    const bool held = p.focused && p.btn[g_btn];
    if (playing) Track();
    if (!g_down && (held || (pressed && p.focused))) { g_down = true; g_t0 = now; g_owned = playing; }
    if (!g_down || !g_owned) { if (!held) g_down = false; return 0; }
    if (!playing || !p.focused) { if (g_open) Log("Roda: cancelada (menu/cena)"); g_open = false; if (!held) g_down = false; return 0; }
    if (held) {
        if (!g_open && now - g_t0 >= kHoldS) { g_open = true; g_anchored = false; g_sel = -1; Refresh(); }
        return 0;
    }
    g_down = false; int n = 0;
    if (g_open) { g_open = false; const int a = Select(); if (a) acts[n++] = a; return n; }
    // toque: pula a cena (sempre) e volta a ultima arma
    acts[n++] = 19;
    const int want = Visible() ? g_prev : g_cur;
    for (const Item& it : kItem) if (want > 0 && it.weapon == want && Owned(want)) { acts[n++] = it.action; break; }
    Log("Roda: toque (pular cena%s), arma atual %d anterior %d", n > 1 ? " + ultima arma" : "", g_cur, g_prev);
    return n;
}

void Frame(const vr::Stereo& st) {
    g_st = st;
    if (!g_open) return;
    const vr::HandPose& h = st.hand[Hand()];
    if (!h.valid) return;
    if (!g_anchored) {
        float head[3]; for (int i = 0; i < 3; ++i) { g_anchor[i] = h.p[i]; head[i] = (st.eye[0].p[i] + st.eye[1].p[i]) / 2; }
        wheelmath::Basis(g_anchor, head, g_right); g_anchored = true;
        char inv[24] = ""; int o = 0; for (int k = 0; k < wheelmath::kItems; ++k) if (g_have[k] && kItem[k].weapon > 0) o += snprintf(inv + o, sizeof inv - o, " %d", kItem[k].weapon);
        Log("Roda: aberta (mao %d, arma atual %d, lanterna %d, no inventario:%s)", Hand(), g_cur, (int)LanternOn(), inv);
    }
    int s = wheelmath::Sector(g_anchor, g_right, h.p, kDead);
    if (s >= 0 && !g_can[s]) s = -1;
    if (s != g_sel) { g_sel = s; if (s >= 0) { vr::Haptic(Hand(), 0.3f, 0.03f); Log("Roda: destaque %d", s); } }
}

// ---------------------------------------------------------------- desenho
namespace {
IDirect3DTexture9* g_tex = nullptr; IDirect3DDevice9* g_texDev = nullptr;
bool EnsureTex(IDirect3DDevice9* dev) {              // atlas desenhado uma vez (wheelart.h); MANAGED sobrevive ao Reset
    if (g_tex && g_texDev == dev) return true;
    static bool failed = false; if (failed) return false;
    const int W = wheelart::kCellW, H = wheelart::kCellH * wheelmath::kItems;
    std::vector<unsigned char> a; D3DLOCKED_RECT lr; bool ok = false;
    if (wheelart::Render(a) && SUCCEEDED(dev->CreateTexture(W, H, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_tex, nullptr)) && SUCCEEDED(g_tex->LockRect(0, &lr, nullptr, 0))) {
        for (int y = 0; y < H; ++y) { DWORD* d = (DWORD*)((BYTE*)lr.pBits + y * lr.Pitch); for (int x = 0; x < W; ++x) d[x] = ((DWORD)a[(size_t)y * W + x] << 24) | 0x00ffffff; }
        g_tex->UnlockRect(0); ok = true; g_texDev = dev;
    }
    if (!ok) { failed = true; Log("Roda: textura dos itens falhou"); }
    return ok;
}
struct V { float x, y, z, rhw; DWORD c; float u, v; };
}  // namespace

void Draw(IDirect3DDevice9* dev, int eye, unsigned w, unsigned h, float tanH, float tanV) {
    if (!g_open || !g_anchored || eye < 0 || eye > 1 || !(tanH > 0) || !(tanV > 0) || !EnsureTex(dev)) return;
    const vr::EyeView& ev = g_st.eye[eye];
    // quad no plano da roda: centro (cx, cy) em metros a partir da ancora, meia largura/altura
    auto quad = [&](float cx, float cy, float hw, float hh, DWORD color, int row) {
        V v[4];
        for (int k = 0; k < 4; ++k) {
            const float sx = (k & 1) ? 1.0f : -1.0f, sy = (k & 2) ? -1.0f : 1.0f, x = cx + sx * hw, y = cy + sy * hh;
            const float rel[3] = {g_anchor[0] + g_right[0] * x - ev.p[0], g_anchor[1] + y - ev.p[1], g_anchor[2] + g_right[2] * x - ev.p[2]};
            float p[3]; lightmath::RotInv(ev.q, rel, p);
            const float z = -p[2]; if (z < 0.05f) return;
            v[k] = {(0.5f + 0.5f * p[0] / (z * tanH)) * w - 0.5f, (0.5f - 0.5f * p[1] / (z * tanV)) * h - 0.5f, 0, 1 / z, color,
                    k & 1 ? 1.0f : 0.0f, row < 0 ? 0 : (row + (k & 2 ? 1.0f : 0.0f)) / wheelmath::kItems};
        }
        dev->SetTexture(0, row < 0 ? nullptr : g_tex);
        dev->SetTextureStageState(0, D3DTSS_COLOROP, row < 0 ? D3DTOP_SELECTARG2 : D3DTOP_MODULATE);
        dev->SetTextureStageState(0, D3DTSS_ALPHAOP, row < 0 ? D3DTOP_SELECTARG2 : D3DTOP_MODULATE);
        dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, v, sizeof(V));
    };
    dev->SetVertexShader(nullptr); dev->SetPixelShader(nullptr); dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    const DWORD rs[][2] = {{D3DRS_ZENABLE, 0}, {D3DRS_ZWRITEENABLE, 0}, {D3DRS_ALPHABLENDENABLE, 1}, {D3DRS_SRCBLEND, D3DBLEND_SRCALPHA}, {D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA},
                           {D3DRS_BLENDOP, D3DBLENDOP_ADD}, {D3DRS_ALPHATESTENABLE, 0}, {D3DRS_CULLMODE, D3DCULL_NONE}, {D3DRS_LIGHTING, 0}, {D3DRS_STENCILENABLE, 0}, {D3DRS_FOGENABLE, 0}};
    for (auto& r : rs) dev->SetRenderState((D3DRENDERSTATETYPE)r[0], r[1]);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE); dev->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE); dev->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_TEXCOORDINDEX, 0); dev->SetTextureStageState(0, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE); dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    dev->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR); dev->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    if (FAILED(dev->BeginScene())) return;
    quad(0, 0, 0.006f, 0.006f, 0xc0ffffff, -1);      // centro: soltar aqui cancela
    for (int i = 0; i < wheelmath::kItems; ++i) {
        if (!g_have[i]) continue;
        const float a = 6.2831853f * i / wheelmath::kItems, cx = std::sin(a) * kRadius, cy = std::cos(a) * kRadius, s = i == g_sel ? 1.25f : 1.0f;
        const bool lampOn = kItem[i].weapon == kLamp && LanternOn(), cur = kItem[i].weapon > 0 && kItem[i].weapon == g_cur;
        quad(cx, cy, kW / 2 * s, kH / 2 * s, i == g_sel ? 0xf0806018 : 0xb0101010, -1);
        quad(cx, cy, kW / 2 * s, kH / 2 * s, i == g_sel ? 0xffffffff : !g_can[i] ? 0xff606060 : cur || lampOn ? 0xffffd060 : 0xffc8c8c8, i);
    }
    dev->EndScene();
    dev->SetTexture(0, nullptr);
}
}  // namespace wheel
