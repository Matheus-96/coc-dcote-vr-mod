#include "vr.h"
#include "wheel.h"
#include "panelray.h"
#include "gamma_ps.h"
#include "light_vs.h"
#include "light_ps.h"
#include "lightmath.h"
#include "lightprobe.h"
#include "albedo.h"
#include "shadow.h"
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#include <array>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include "subsart.h"
#include "vrbridge.h"

using Microsoft::WRL::ComPtr;
void Log(const char* fmt, ...);   // definido em cocvr.cpp

namespace vr {
namespace {
XrInstance g_inst = XR_NULL_HANDLE; XrSystemId g_sys = 0; XrSession g_sess = XR_NULL_HANDLE;
XrSpace g_local = XR_NULL_HANDLE, g_view = XR_NULL_HANDLE;
ComPtr<ID3D12Device> g_dev; ComPtr<ID3D12CommandQueue> g_q; ComPtr<ID3D12CommandAllocator> g_alloc;
ComPtr<ID3D12GraphicsCommandList> g_cl; ComPtr<ID3D12Fence> g_fence; HANDLE g_fev = nullptr; UINT64 g_fv = 0;

// swapchain mono (tela de cinema / janela) e estereo (dois olhos lado a lado: esquerdo em x=0, direito em x=w)
struct Sc { XrSwapchain h = XR_NULL_HANDLE; std::vector<XrSwapchainImageD3D12KHR> imgs; uint32_t w = 0, h_ = 0; };
Sc g_mono, g_st;
std::mutex g_mtx;                       // protege swapchains e o que a thread XR le da ultima imagem
std::atomic<bool> g_run{false}, g_sessRunning{false}, g_active{false};
bool g_imageReady = false, g_stereoReady = false;
XrPosef g_quadPose{{0, 0, 0, 1}, {0, 0, -2.0f}}; bool g_placed = false; std::atomic<bool> g_recenter{true};
float g_quadW = 3.2f, g_quadDist = 2.0f; int g_stageState = 0; int g_refresh = 0; int g_gammaOn = 1; int g_autoHeight = 1;
// fase 5b: painel curvo (XR_KHR_composition_layer_cylinder) para menus/inventario/cutscenes; centro = cabeca no recentrar
bool g_cylExt = false; int g_curved = 1; XrPosef g_cylPose{{0, 0, 0, 1}, {0, 0, 0}};
std::thread g_thread;
// pose publicada pela thread XR e dados da ultima imagem copiada
std::mutex g_poseMtx; Stereo g_cur{}; panelray::Panel g_panelSnap;   // g_panelSnap: painel visivel neste frame (cursor pelo controle)
std::atomic<float> g_refYaw{0.0f}; float g_refPos[3] = {0, 0, 0}; float g_tanH = 0, g_tanV = 0;
bool g_imgGameplay = false, g_prevGameplay = false, g_imgStereo = false, g_imgPanelHold = false; std::atomic<bool> g_placePanel{false}; HeadPose g_imgPose{{0, 0, 0, 1}, {0, 0, 0}, false}; float g_imgFov = 55.0f;
EyeView g_imgEyes[2]; float g_imgTanH = 1, g_imgTanV = 1;
// captura por olho (D3D9)
IDirect3DTexture9* g_eyeTex[2] = {}; IDirect3DSurface9* g_eyeSurf[2] = {}; IDirect3DTexture9* g_resolve = nullptr; IDirect3DSurface9* g_resolveSurf = nullptr;
IDirect3DTexture9* g_lut = nullptr; IDirect3DPixelShader9* g_ps = nullptr; IDirect3DStateBlock9* g_sb = nullptr;
// fase 8a: curva de escurecimento no passe de gamma ([Light] no ini); F12 liga/desliga para comparar
int g_darkOn = 1, g_darkKey = VK_F12; float g_darkExp = 1.0f, g_darkKnee = 0.6f; bool g_darkRt = true, g_depthProbe = false, g_probed = false;
// fase 8b: profundidade do jogo como textura INTZ (o jogo desenha nela) e feixe da lanterna por olho
IDirect3DTexture9* g_gameDepth = nullptr; IDirect3DSurface9* g_gameDepthSurf = nullptr; bool g_depthView = false; int g_depthViewKey = VK_F11;
// fase 8d-2: luz nova sobre a cor da textura (ps_3_0 + vs_3_0); BeamModel 0 = feixe aprovado da 8b/8c (gamma_ps), 1 = luz nova onde ha cenario gravado
int g_beamModel = 1, g_beamModelKey = VK_F4, g_normalPx = 1; float g_beamLight = 0.40f, g_beamObj = 0.5f, g_beamFall = 1.2f, g_beamVol = 0.12f; int g_beamVolSteps = 8, g_beamVolRange = 6, g_beamVolOn = 1, g_beamVolKey = VK_F10; std::string g_lightIni; bool g_light3Failed = false;
IDirect3DVertexShader9* g_vs3 = nullptr; IDirect3DPixelShader9* g_ps3 = nullptr; IDirect3DVertexDeclaration9* g_decl3 = nullptr;
EyeLight g_eyeLight[2] = {}; float g_beamTint[3] = {1.0f, 0.93f, 0.75f}, g_beamGain = 2.0f, g_beamFloor = 0.08f, g_beamLift = 0.0f, g_beamSat = 1.0f;
D3DGAMMARAMP g_ramp; bool g_haveRamp = false, g_rampDirty = false, g_captureFailed = false; UINT g_eyeW = 0, g_eyeH = 0;

void Rotate(const float q[4], float x, float y, float z, float out[3]) {   // out = q * v
    float tx = 2 * (q[1] * z - q[2] * y), ty = 2 * (q[2] * x - q[0] * z), tz = 2 * (q[0] * y - q[1] * x);
    out[0] = x + q[3] * tx + (q[1] * tz - q[2] * ty); out[1] = y + q[3] * ty + (q[2] * tx - q[0] * tz); out[2] = z + q[3] * tz + (q[0] * ty - q[1] * tx);
}
PFN_xrGetD3D12GraphicsRequirementsKHR pGetReq = nullptr;
PFN_xrEnumerateDisplayRefreshRatesFB pEnumRates = nullptr; PFN_xrRequestDisplayRefreshRateFB pReqRate = nullptr;
double g_msSum = 0; unsigned g_msN = 0; DWORD g_lastStat = 0;

bool Ok(XrResult r, const char* what) {
    if (XR_SUCCEEDED(r)) return true;
    char s[XR_MAX_RESULT_STRING_SIZE] = "?"; if (g_inst) xrResultToString(g_inst, r, s);
    Log("OpenXR FALHA %s -> %s (%d)", what, s, (int)r); return false;
}

void WaitFence() {
    if (g_fence->GetCompletedValue() < g_fv) { g_fence->SetEventOnCompletion(g_fv, g_fev); WaitForSingleObject(g_fev, 2000); }
}

// Volta ao gameplay: so a altura de referencia passa a ser a da cabeca agora (yaw e XZ ficam, o mundo nao gira).
void ResetRefHeightTo(float y) {
    std::lock_guard<std::mutex> pl(g_poseMtx);
    const float d = y - g_refPos[1]; g_refPos[1] = y;
    Log("Altura: referencia reposta na volta ao gameplay (%+.0f cm)", d * 100.0f);
}
void ResetRefHeight(XrTime t) {
    XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
    if (XR_FAILED(xrLocateSpace(g_view, g_local, t, &loc)) || !(loc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) return;
    ResetRefHeightTo(loc.pose.position.y);
}

// pose da cabeca (yaw apenas) -> tela virtual a g_quadDist metros a frente; tambem fixa yaw e posicao de referencia
// setRef = false: so move a tela/painel para a frente da cabeca (yaw/posicao de referencia do jogo ficam como estavam)
void PlaceQuadAt(const XrPosef& head, bool setRef) {
    XrQuaternionf q = head.orientation;
    float fx = -2 * (q.x * q.z + q.w * q.y), fz = -(1 - 2 * (q.x * q.x + q.y * q.y));   // R * (0,0,-1)
    float n = std::sqrt(fx * fx + fz * fz); if (n < 1e-4f) return; fx /= n; fz /= n;
    float th = std::atan2(-fx, -fz);
    g_quadPose.orientation = {0, std::sin(th / 2), 0, std::cos(th / 2)};
    g_quadPose.position = {head.position.x + fx * g_quadDist, head.position.y, head.position.z + fz * g_quadDist};
    g_cylPose.orientation = g_quadPose.orientation; g_cylPose.position = head.position;
    if (setRef) { std::lock_guard<std::mutex> pl(g_poseMtx); g_refPos[0] = head.position.x; g_refPos[1] = head.position.y; g_refPos[2] = head.position.z; }
    if (setRef) g_refYaw = th;
    g_placed = true; Log("VR: tela virtual posicionada (%.2f %.2f %.2f) yaw=%.1f graus%s", g_quadPose.position.x, g_quadPose.position.y, g_quadPose.position.z, th * 57.2958f, setRef ? " (recentrado)" : " (so o painel)");
}
void PlaceQuad(XrTime t, bool setRef) {
    XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
    if (XR_FAILED(xrLocateSpace(g_view, g_local, t, &loc))) return;
    if (!(loc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) || !(loc.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) return;
    PlaceQuadAt(loc.pose, setRef);
}

// ---- fase 5: acoes OpenXR (controles Touch)
XrActionSet g_aset = XR_NULL_HANDLE; XrAction g_aMove = XR_NULL_HANDLE, g_aTurn = XR_NULL_HANDLE, g_aBtn[BtnCount] = {};
XrAction g_aPose[2][2] = {}; XrAction g_aVal[2][2] = {};   // g_aVal: [mao][0 = gatilho, 1 = grip]
XrAction g_aHaptic[2] = {}; struct Buzz { float amp, sec; } g_buzz[2] = {};   // pedidos de vibracao (g_padMtx)
XrSpace g_sPose[2][2] = {};      // [mao][0 = grip, 1 = aim] (fase 7b)
bool g_actionsOk = false; std::mutex g_padMtx; Pad g_pad{};
XrPath P(const char* s) { XrPath p = XR_NULL_PATH; xrStringToPath(g_inst, s, &p); return p; }
bool MakeAction(const char* name, const char* loc, XrActionType t, XrAction* out) {
    XrActionCreateInfo ci{XR_TYPE_ACTION_CREATE_INFO}; strcpy(ci.actionName, name); strcpy(ci.localizedActionName, loc); ci.actionType = t;
    return Ok(xrCreateAction(g_aset, &ci, out), name);
}
bool InitActions() {
    XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO}; strcpy(si.actionSetName, "gameplay"); strcpy(si.localizedActionSetName, "Gameplay");
    if (!Ok(xrCreateActionSet(g_inst, &si, &g_aset), "xrCreateActionSet")) return false;
    static const char* names[BtnCount] = {"btn_a", "btn_b", "btn_x", "btn_y", "btn_menu", "btn_lstick", "btn_rstick", "btn_ltrig", "btn_rtrig", "btn_lgrip", "btn_rgrip"};
    static const char* paths[BtnCount] = {"/user/hand/right/input/a/click", "/user/hand/right/input/b/click", "/user/hand/left/input/x/click", "/user/hand/left/input/y/click",
        "/user/hand/left/input/menu/click", "/user/hand/left/input/thumbstick/click", "/user/hand/right/input/thumbstick/click",
        "/user/hand/left/input/trigger/value", "/user/hand/right/input/trigger/value", "/user/hand/left/input/squeeze/value", "/user/hand/right/input/squeeze/value"};
    if (!MakeAction("move", "Andar", XR_ACTION_TYPE_VECTOR2F_INPUT, &g_aMove) || !MakeAction("turn", "Girar", XR_ACTION_TYPE_VECTOR2F_INPUT, &g_aTurn)) return false;
    for (int i = 0; i < BtnCount; ++i) if (!MakeAction(names[i], names[i], XR_ACTION_TYPE_BOOLEAN_INPUT, &g_aBtn[i])) return false;
    std::vector<XrActionSuggestedBinding> b;
    b.push_back({g_aMove, P("/user/hand/left/input/thumbstick")}); b.push_back({g_aTurn, P("/user/hand/right/input/thumbstick")});
    for (int i = 0; i < BtnCount; ++i) b.push_back({g_aBtn[i], P(paths[i])});
    static const char* pn[2][2] = {{"grip_left", "aim_left"}, {"grip_right", "aim_right"}};
    static const char* pp[2][2] = {{"/user/hand/left/input/grip/pose", "/user/hand/left/input/aim/pose"}, {"/user/hand/right/input/grip/pose", "/user/hand/right/input/aim/pose"}};
    for (int h = 0; h < 2; ++h) for (int k = 0; k < 2; ++k) { if (!MakeAction(pn[h][k], pn[h][k], XR_ACTION_TYPE_POSE_INPUT, &g_aPose[h][k])) return false; b.push_back({g_aPose[h][k], P(pp[h][k])}); }
    static const char* vn[2][2] = {{"trigger_left", "squeeze_left"}, {"trigger_right", "squeeze_right"}};
    static const char* vp[2][2] = {{"/user/hand/left/input/trigger/value", "/user/hand/left/input/squeeze/value"}, {"/user/hand/right/input/trigger/value", "/user/hand/right/input/squeeze/value"}};
    for (int h = 0; h < 2; ++h) for (int k = 0; k < 2; ++k) { if (!MakeAction(vn[h][k], vn[h][k], XR_ACTION_TYPE_FLOAT_INPUT, &g_aVal[h][k])) return false; b.push_back({g_aVal[h][k], P(vp[h][k])}); }
    static const char* hn[2] = {"haptic_left", "haptic_right"}; static const char* hp[2] = {"/user/hand/left/output/haptic", "/user/hand/right/output/haptic"};
    for (int h = 0; h < 2; ++h) { if (!MakeAction(hn[h], hn[h], XR_ACTION_TYPE_VIBRATION_OUTPUT, &g_aHaptic[h])) return false; b.push_back({g_aHaptic[h], P(hp[h])}); }
    XrInteractionProfileSuggestedBinding sb{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    sb.interactionProfile = P("/interaction_profiles/oculus/touch_controller"); sb.countSuggestedBindings = (uint32_t)b.size(); sb.suggestedBindings = b.data();
    if (!Ok(xrSuggestInteractionProfileBindings(g_inst, &sb), "xrSuggestInteractionProfileBindings (touch)")) return false;
    XrSessionActionSetsAttachInfo ai{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO}; ai.countActionSets = 1; ai.actionSets = &g_aset;
    if (!Ok(xrAttachSessionActionSets(g_sess, &ai), "xrAttachSessionActionSets")) return false;
    for (int h = 0; h < 2; ++h) for (int k = 0; k < 2; ++k) {
        XrActionSpaceCreateInfo sc{XR_TYPE_ACTION_SPACE_CREATE_INFO}; sc.action = g_aPose[h][k]; sc.poseInActionSpace.orientation.w = 1;
        if (!Ok(xrCreateActionSpace(g_sess, &sc, &g_sPose[h][k]), "xrCreateActionSpace")) g_sPose[h][k] = XR_NULL_HANDLE;   // sem pose: so os bracos param
    }
    Log("VR: acoes dos controles Touch criadas");
    return true;
}
// Uma vez por frame do headset: le os controles e publica em g_pad (sem foco = tudo solto, contadores preservados)
void SyncPad() {
    if (!g_actionsOk) return;
    XrActiveActionSet as{g_aset, XR_NULL_PATH}; XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO}; si.countActiveActionSets = 1; si.activeActionSets = &as;
    XrResult r = xrSyncActions(g_sess, &si);
    Pad p{}; { std::lock_guard<std::mutex> l(g_padMtx); memcpy(p.presses, g_pad.presses, sizeof p.presses); }
    p.focused = r == XR_SUCCESS;
    if (p.focused) {
        XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
        XrActionStateVector2f v{XR_TYPE_ACTION_STATE_VECTOR2F};
        gi.action = g_aMove; if (XR_SUCCEEDED(xrGetActionStateVector2f(g_sess, &gi, &v)) && v.isActive) { p.lx = v.currentState.x; p.ly = v.currentState.y; }
        v = {XR_TYPE_ACTION_STATE_VECTOR2F};
        gi.action = g_aTurn; if (XR_SUCCEEDED(xrGetActionStateVector2f(g_sess, &gi, &v)) && v.isActive) { p.rx = v.currentState.x; p.ry = v.currentState.y; }
        for (int i = 0; i < BtnCount; ++i) {
            XrActionStateBoolean s{XR_TYPE_ACTION_STATE_BOOLEAN}; gi.action = g_aBtn[i];
            if (XR_SUCCEEDED(xrGetActionStateBoolean(g_sess, &gi, &s)) && s.isActive) {
                p.btn[i] = s.currentState != XR_FALSE;
                if (s.changedSinceLastSync && s.currentState) ++p.presses[i];
            }
        }
    }
    static bool lastFocus = true; if (p.focused != lastFocus) { lastFocus = p.focused; Log("VR: controles %s (xrSyncActions %d)", p.focused ? "com foco" : "SEM foco: entradas soltas", (int)r); }
    Buzz bz[2]; { std::lock_guard<std::mutex> l(g_padMtx); g_pad = p; memcpy(bz, g_buzz, sizeof bz); memset(g_buzz, 0, sizeof g_buzz); }
    for (int h = 0; h < 2 && p.focused; ++h) {
        if (bz[h].amp <= 0) continue;
        XrHapticActionInfo hi{XR_TYPE_HAPTIC_ACTION_INFO}; hi.action = g_aHaptic[h];
        XrHapticVibration hv{XR_TYPE_HAPTIC_VIBRATION}; hv.amplitude = bz[h].amp; hv.duration = (XrDuration)(bz[h].sec * 1e9); hv.frequency = XR_FREQUENCY_UNSPECIFIED;
        XrResult hr = xrApplyHapticFeedback(g_sess, &hi, (const XrHapticBaseHeader*)&hv); static int l = 0; if (l++ < 2 || (XR_FAILED(hr) && l < 12)) Log("VR: vibracao do controle %s -> %d", h ? "direito" : "esquerdo", (int)hr);
    }
}

// Poses dos dois controles no instante do display (mesma amostra dos olhos). Chamar depois de SyncPad.
void LocateHands(XrTime t, Stereo& st) {
    static int last[2] = {-1, -1}; static int logs = 0;
    for (int h = 0; h < 2; ++h) {
        HandPose& o = st.hand[h]; o.valid = false;
        for (int k = 0; k < 2 && g_actionsOk; ++k) {
            XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.action = g_aVal[h][k]; XrActionStateFloat v{XR_TYPE_ACTION_STATE_FLOAT};
            (k ? o.squeeze : o.trigger) = XR_SUCCEEDED(xrGetActionStateFloat(g_sess, &gi, &v)) && v.isActive ? v.currentState : 0.0f;
        }
        XrSpaceLocation g{XR_TYPE_SPACE_LOCATION}, a{XR_TYPE_SPACE_LOCATION};
        const XrSpaceLocationFlags need = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
        if (g_actionsOk && g_sPose[h][0] && g_sPose[h][1] && XR_SUCCEEDED(xrLocateSpace(g_sPose[h][0], g_local, t, &g)) && XR_SUCCEEDED(xrLocateSpace(g_sPose[h][1], g_local, t, &a)) &&
            (g.locationFlags & need) == need && (a.locationFlags & need) == need) {
            o.p[0] = g.pose.position.x; o.p[1] = g.pose.position.y; o.p[2] = g.pose.position.z;
            o.aimQ[0] = a.pose.orientation.x; o.aimQ[1] = a.pose.orientation.y; o.aimQ[2] = a.pose.orientation.z; o.aimQ[3] = a.pose.orientation.w; o.valid = true;
        }
        if ((int)o.valid != last[h]) { last[h] = o.valid; if (logs++ < 60) Log("VR: pose do controle %s %s", h ? "direito" : "esquerdo", o.valid ? "VALIDA" : "invalida"); }
    }
}

// ---- vinheta de conforto: quad preso a cabeca (espaco VIEW), preto com alfa radial; abrir/fechar = mudar o tamanho do quad
Sc g_vig; bool g_vigReady = false, g_vigFailed = false; std::atomic<float> g_vigTarget{0.0f}; float g_vigCur = 0;
const int kVigN = 512; const float kVigHalf = 2.0f;    // textura 512x512; quad com meia-largura 2 m a 1 m da cabeca (vinheta maxima)
const float kVigClear = 0.29f, kVigEdge = 0.44f;       // raio (fracao da meia-largura) totalmente limpo e totalmente escuro: ~30 e ~41 graus na vinheta maxima
bool InitVignette() {
    XrSwapchainCreateInfo c{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    c.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT; c.format = DXGI_FORMAT_R8G8B8A8_UNORM; c.sampleCount = 1;
    c.width = kVigN; c.height = kVigN; c.faceCount = 1; c.arraySize = 1; c.mipCount = 1;
    if (!Ok(xrCreateSwapchain(g_sess, &c, &g_vig.h), "xrCreateSwapchain (vinheta)")) return false;
    uint32_t n = 0; xrEnumerateSwapchainImages(g_vig.h, 0, &n, nullptr); g_vig.imgs.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
    xrEnumerateSwapchainImages(g_vig.h, n, &n, (XrSwapchainImageBaseHeader*)g_vig.imgs.data()); g_vig.w = g_vig.h_ = kVigN;
    // textura em buffer de upload (pre-multiplicada: cor 0, alfa radial)
    const UINT pitch = kVigN * 4; D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_UPLOAD}; D3D12_RESOURCE_DESC bd{};
    bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = (UINT64)pitch * kVigN; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1; bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    ComPtr<ID3D12Resource> up;
    if (FAILED(g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&up)))) return false;
    unsigned char* px = nullptr; if (FAILED(up->Map(0, nullptr, (void**)&px))) return false;
    for (int y = 0; y < kVigN; ++y) for (int x = 0; x < kVigN; ++x) {
        float u = (x + 0.5f) / kVigN * 2 - 1, v = (y + 0.5f) / kVigN * 2 - 1, r = std::sqrt(u * u + v * v);
        float t = (r - kVigClear) / (kVigEdge - kVigClear); t = t < 0 ? 0 : t > 1 ? 1 : t; t = t * t * (3 - 2 * t);
        unsigned char* o = px + (size_t)y * pitch + x * 4; o[0] = o[1] = o[2] = 0; o[3] = (unsigned char)(t * 255 + 0.5f);
    }
    up->Unmap(0, nullptr);
    uint32_t idx; XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO}; XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wi.timeout = 100 * 1000000LL;
    if (XR_FAILED(xrAcquireSwapchainImage(g_vig.h, &ai, &idx)) || xrWaitSwapchainImage(g_vig.h, &wi) != XR_SUCCESS) return false;
    WaitFence(); g_alloc->Reset(); g_cl->Reset(g_alloc.Get(), nullptr);
    ID3D12Resource* dst = g_vig.imgs[idx].texture;
    D3D12_RESOURCE_BARRIER br{}; br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; br.Transition.pResource = dst; br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    br.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET; br.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST; g_cl->ResourceBarrier(1, &br);
    D3D12_TEXTURE_COPY_LOCATION d{}, s{}; d.pResource = dst; d.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    s.pResource = up.Get(); s.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; s.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM, (UINT)kVigN, (UINT)kVigN, 1, pitch};
    g_cl->CopyTextureRegion(&d, 0, 0, 0, &s, nullptr);
    std::swap(br.Transition.StateBefore, br.Transition.StateAfter); g_cl->ResourceBarrier(1, &br);
    g_cl->Close(); ID3D12CommandList* cls[] = {g_cl.Get()}; g_q->ExecuteCommandLists(1, cls); g_q->Signal(g_fence.Get(), ++g_fv); WaitFence();
    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO}; xrReleaseSwapchainImage(g_vig.h, &ri);
    Log("VR: vinheta pronta");
    return true;
}

// ---- fase 11: legenda em quad no espaco LOCAL (nao e afetada por parede/luz). Segue a posicao da cabeca na hora; no giro, so
// depois de g_subFollow graus, deslizando ate a frente. Imagem refeita quando o texto ou o fade mudam.
Sc g_sub; std::atomic<bool> g_subFailed{false}; ComPtr<ID3D12Resource> g_subUp;
std::mutex g_subMtx; std::string g_subWho, g_subText; float g_subAlpha = 0; unsigned g_subSerial = 0;
int g_subOn = 1; float g_subDist = 1.2f, g_subPitch = 20.0f, g_subW = 0.9f, g_subFollow = 30.0f;
bool UploadSubtitle(const std::vector<unsigned char>& rgba) {
    const UINT pitch = subsart::kW * 4;                // 4096: multiplo de 256
    if (!g_sub.h) {
        XrSwapchainCreateInfo c{XR_TYPE_SWAPCHAIN_CREATE_INFO};
        c.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT; c.format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; c.sampleCount = 1;
        c.width = subsart::kW; c.height = subsart::kH; c.faceCount = 1; c.arraySize = 1; c.mipCount = 1;
        if (!Ok(xrCreateSwapchain(g_sess, &c, &g_sub.h), "xrCreateSwapchain (legenda)")) return false;
        uint32_t n = 0; xrEnumerateSwapchainImages(g_sub.h, 0, &n, nullptr); g_sub.imgs.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
        xrEnumerateSwapchainImages(g_sub.h, n, &n, (XrSwapchainImageBaseHeader*)g_sub.imgs.data()); g_sub.w = subsart::kW; g_sub.h_ = subsart::kH;
        D3D12_HEAP_PROPERTIES hp{D3D12_HEAP_TYPE_UPLOAD}; D3D12_RESOURCE_DESC bd{};
        bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = (UINT64)pitch * subsart::kH; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1; bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(g_dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&g_subUp)))) return false;
    }
    if (!g_subUp) return false;
    uint32_t idx; XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO}; XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wi.timeout = 100 * 1000000LL;
    if (XR_FAILED(xrAcquireSwapchainImage(g_sub.h, &ai, &idx)) || xrWaitSwapchainImage(g_sub.h, &wi) != XR_SUCCESS) return false;
    WaitFence();                                       // o buffer de upload pode estar em uso pela copia anterior
    unsigned char* px = nullptr; const bool mapped = SUCCEEDED(g_subUp->Map(0, nullptr, (void**)&px));
    if (mapped) { memcpy(px, rgba.data(), rgba.size()); g_subUp->Unmap(0, nullptr); }
    g_alloc->Reset(); g_cl->Reset(g_alloc.Get(), nullptr);
    ID3D12Resource* dst = g_sub.imgs[idx].texture;
    D3D12_RESOURCE_BARRIER br{}; br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; br.Transition.pResource = dst; br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    br.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET; br.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST; g_cl->ResourceBarrier(1, &br);
    D3D12_TEXTURE_COPY_LOCATION d{}, s{}; d.pResource = dst; d.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    s.pResource = g_subUp.Get(); s.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; s.PlacedFootprint.Footprint = {DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, (UINT)subsart::kW, (UINT)subsart::kH, 1, pitch};
    g_cl->CopyTextureRegion(&d, 0, 0, 0, &s, nullptr);
    std::swap(br.Transition.StateBefore, br.Transition.StateAfter); g_cl->ResourceBarrier(1, &br);
    g_cl->Close(); ID3D12CommandList* cls[] = {g_cl.Get()}; g_q->ExecuteCommandLists(1, cls); g_q->Signal(g_fence.Get(), ++g_fv);
    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO}; xrReleaseSwapchainImage(g_sub.h, &ri);
    return mapped;
}
// false = nada a mostrar neste frame
bool SubtitleLayer(const HeadPose& head, XrTime t, XrCompositionLayerQuad& q) {
    static unsigned done = 0; static float yaw = 0; static bool shown = false, following = false; static XrTime last = 0;
    const float dt = last ? (float)std::fmin(0.1, (t - last) * 1e-9) : 0.0f; last = t;
    std::string who, text; float alpha; unsigned serial;
    { std::lock_guard<std::mutex> l(g_subMtx); who = g_subWho; text = g_subText; alpha = g_subAlpha; serial = g_subSerial; }
    if (!g_subOn || g_subFailed || !head.valid || alpha <= 0 || text.empty()) { shown = false; return false; }
    float f[3]; Rotate(head.q, 0, 0, -1, f);
    const bool level = f[0] * f[0] + f[2] * f[2] > 0.05f;   // olhando quase na vertical: o yaw nao vale
    const float headYaw = level ? std::atan2(-f[0], -f[2]) : yaw;
    if (!shown) { yaw = headYaw; following = false; }
    float diff = headYaw - yaw; while (diff > 3.14159265f) diff -= 6.2831853f; while (diff < -3.14159265f) diff += 6.2831853f;
    if (std::fabs(diff) > g_subFollow / 57.29578f) following = true;
    if (following) { yaw += diff * (1.0f - std::exp(-4.0f * dt)); if (std::fabs(diff) < 0.05f) following = false; }
    if (serial != done) {
        // o texto so e redesenhado quando muda; no fade, a imagem guardada e apenas escalada (pre-multiplicada: os 4 canais)
        static std::string cWho, cText; static std::vector<unsigned char> full, faded;
        bool ok = true;
        if (full.empty() || who != cWho || text != cText) { cWho = who; cText = text; ok = subsart::Render(who.c_str(), text.c_str(), 1.0f, full); }
        const unsigned k = (unsigned)(alpha * 256 + 0.5f);
        if (ok && k < 256) { faded.resize(full.size()); for (size_t i = 0; i < full.size(); ++i) faded[i] = (unsigned char)(full[i] * k >> 8); }
        if (!ok || !UploadSubtitle(k < 256 ? faded : full)) { g_subFailed = true; Log("VR: legenda 3D desligada (falha ao criar a imagem)"); return false; }
        static bool logged = false; if (!logged) { logged = true; Log("VR: legenda 3D pronta"); }
        done = serial;
    }
    shown = true;
    const float p = g_subPitch / 57.29578f, hd = g_subDist * std::cos(p);
    q = {XR_TYPE_COMPOSITION_LAYER_QUAD};
    q.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT; q.space = g_local; q.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    q.subImage.swapchain = g_sub.h; q.subImage.imageRect = {{0, 0}, {subsart::kW, subsart::kH}};
    const float cy = std::cos(yaw / 2), sy = std::sin(yaw / 2), cp = std::cos(-p / 2), sp = std::sin(-p / 2);
    q.pose.orientation = {cy * sp, sy * cp, -sy * sp, cy * cp};       // yaw(Y) * inclinacao(X), de frente para a cabeca
    q.pose.position = {head.p[0] - std::sin(yaw) * hd, head.p[1] - g_subDist * std::sin(p), head.p[2] - std::cos(yaw) * hd};
    q.size = {g_subW, g_subW * subsart::kH / subsart::kW};
    return true;
}

void XrLoop() {
    Log("VR: thread OpenXR iniciada");
    XrTime lastTime = 0; bool loggedViews = false;
    while (g_run) {
        XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
        while (xrPollEvent(g_inst, &ev) == XR_SUCCESS) {
            if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                auto* s = (XrEventDataSessionStateChanged*)&ev; Log("VR: estado da sessao %d", (int)s->state);
                if (s->state == XR_SESSION_STATE_READY) {
                    XrSessionBeginInfo b{XR_TYPE_SESSION_BEGIN_INFO}; b.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    if (Ok(xrBeginSession(g_sess, &b), "xrBeginSession")) {
                        g_sessRunning = true;
                        if (g_refresh && pEnumRates && pReqRate) {
                            uint32_t n = 0; pEnumRates(g_sess, 0, &n, nullptr); std::vector<float> r(n); pEnumRates(g_sess, n, &n, r.data());
                            std::string l; for (float f : r) l += std::to_string((int)f) + " "; Log("VR: taxas suportadas: %s", l.c_str());
                            Ok(pReqRate(g_sess, (float)g_refresh), "xrRequestDisplayRefreshRateFB");
                        }
                    }
                } else if (s->state == XR_SESSION_STATE_STOPPING) { xrEndSession(g_sess); g_sessRunning = false; }
                else if (s->state == XR_SESSION_STATE_EXITING || s->state == XR_SESSION_STATE_LOSS_PENDING) { g_sessRunning = false; g_run = false; }
            }
            if (ev.type == XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED && g_actionsOk) {
                for (const char* hand : {"/user/hand/left", "/user/hand/right"}) {
                    XrInteractionProfileState ps{XR_TYPE_INTERACTION_PROFILE_STATE}; char buf[XR_MAX_PATH_LENGTH] = "(nenhum)"; uint32_t n = 0;
                    if (XR_SUCCEEDED(xrGetCurrentInteractionProfile(g_sess, P(hand), &ps)) && ps.interactionProfile != XR_NULL_PATH) xrPathToString(g_inst, ps.interactionProfile, sizeof buf, &n, buf);
                    Log("VR: perfil de controle %s = %s", hand, buf);
                }
            }
            ev = {XR_TYPE_EVENT_DATA_BUFFER};
        }
        if (!g_sessRunning) { Sleep(10); continue; }

        XrFrameState fs{XR_TYPE_FRAME_STATE};
        if (!Ok(xrWaitFrame(g_sess, nullptr, &fs), "xrWaitFrame")) break;
        if (!Ok(xrBeginFrame(g_sess, nullptr), "xrBeginFrame")) break;
        SyncPad();
        if (lastTime) { static double acc = 0; static int cnt = 0; acc += (fs.predictedDisplayTime - lastTime) * 1e-6; if (++cnt == 240) { Log("VR: periodo medio de display %.2f ms", acc / cnt); acc = 0; cnt = 0; } }
        lastTime = fs.predictedDisplayTime;
        Stereo st{}; st.head.q[3] = 1;
        {
            XrSpaceLocation hl{XR_TYPE_SPACE_LOCATION};
            if (XR_SUCCEEDED(xrLocateSpace(g_view, g_local, fs.predictedDisplayTime, &hl)) && (hl.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) {
                st.head.q[0] = hl.pose.orientation.x; st.head.q[1] = hl.pose.orientation.y; st.head.q[2] = hl.pose.orientation.z; st.head.q[3] = hl.pose.orientation.w;
                st.head.p[0] = hl.pose.position.x; st.head.p[1] = hl.pose.position.y; st.head.p[2] = hl.pose.position.z; st.head.valid = true;
            }
            XrViewLocateInfo vli{XR_TYPE_VIEW_LOCATE_INFO}; vli.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
            vli.displayTime = fs.predictedDisplayTime; vli.space = g_local;
            XrViewState vs{XR_TYPE_VIEW_STATE}; XrView v[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}}; uint32_t nv = 0;
            if (st.head.valid && XR_SUCCEEDED(xrLocateViews(g_sess, &vli, &vs, 2, &nv, v)) && nv == 2 &&
                (vs.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT) && (vs.viewStateFlags & XR_VIEW_STATE_POSITION_VALID_BIT)) {
                for (int e = 0; e < 2; ++e) {
                    EyeView& o = st.eye[e];
                    o.q[0] = v[e].pose.orientation.x; o.q[1] = v[e].pose.orientation.y; o.q[2] = v[e].pose.orientation.z; o.q[3] = v[e].pose.orientation.w;
                    o.p[0] = v[e].pose.position.x; o.p[1] = v[e].pose.position.y; o.p[2] = v[e].pose.position.z;
                    o.fov[0] = v[e].fov.angleLeft; o.fov[1] = v[e].fov.angleRight; o.fov[2] = v[e].fov.angleUp; o.fov[3] = v[e].fov.angleDown;
                }
                st.eyesValid = true;
                if (!loggedViews) {
                    loggedViews = true;
                    float dx = st.eye[1].p[0] - st.eye[0].p[0], dy = st.eye[1].p[1] - st.eye[0].p[1], dz = st.eye[1].p[2] - st.eye[0].p[2];
                    Log("VR: olhos: IPD=%.1f mm | fov E(%.1f %.1f %.1f %.1f) D(%.1f %.1f %.1f %.1f) graus", 1000 * std::sqrt(dx * dx + dy * dy + dz * dz),
                        st.eye[0].fov[0] * 57.2958f, st.eye[0].fov[1] * 57.2958f, st.eye[0].fov[2] * 57.2958f, st.eye[0].fov[3] * 57.2958f,
                        st.eye[1].fov[0] * 57.2958f, st.eye[1].fov[1] * 57.2958f, st.eye[1].fov[2] * 57.2958f, st.eye[1].fov[3] * 57.2958f);
                }
            }
            LocateHands(fs.predictedDisplayTime, st);
            std::lock_guard<std::mutex> pl(g_poseMtx); g_cur = st;
            if (st.eyesValid) {
                float th = 0, tv = 0;
                for (auto& e : st.eye) {
                    th = std::fmax(th, std::fmax(std::tan(-e.fov[0]), std::tan(e.fov[1])));
                    tv = std::fmax(tv, std::fmax(std::tan(e.fov[2]), std::tan(-e.fov[3])));
                }
                g_tanH = th; g_tanV = tv;
            }
        }
        const HeadPose& head = st.head;

        XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
        XrCompositionLayerProjection proj{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
        XrCompositionLayerProjectionView pv[2] = {{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}, {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
        XrCompositionLayerQuad vig{XR_TYPE_COMPOSITION_LAYER_QUAD};
        XrCompositionLayerCylinderKHR cyl{XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR};
        XrCompositionLayerQuad sub{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const XrCompositionLayerBaseHeader* layers[3]; uint32_t nl = 0; panelray::Panel snap;
        {
            std::lock_guard<std::mutex> lk(g_mtx);
            if (GetAsyncKeyState(VK_F8) & 1) g_recenter = true;
            // saiu do gameplay: painel a frente da cabeca. Menu principal/loading recentram tudo; pausa/inventario/cutscene
            // (camera do jogador viva) so movem o painel, senao o mundo giraria ao fechar o painel.
            if (g_prevGameplay && !g_imgGameplay) { if (g_imgPanelHold) g_placePanel = true; else g_recenter = true; }
            const bool backToGame = !g_prevGameplay && g_imgGameplay;
            g_prevGameplay = g_imgGameplay;
            if (g_recenter.exchange(false)) { g_placePanel = false; PlaceQuad(fs.predictedDisplayTime, true); }
            else if (g_placePanel.exchange(false)) PlaceQuad(fs.predictedDisplayTime, false);
            if (backToGame && g_autoHeight) ResetRefHeight(fs.predictedDisplayTime);
            if (fs.shouldRender && g_stereoReady && g_imgStereo && g_imgGameplay) {
                // estereo: cada metade do swapchain foi desenhada com a pose do olho em g_imgEyes; o compositor reprojeta
                float aH = std::atan(g_imgTanH), aV = std::atan(g_imgTanV);
                for (int e = 0; e < 2; ++e) {
                    const EyeView& ev = g_imgEyes[e];
                    pv[e].pose.orientation = {ev.q[0], ev.q[1], ev.q[2], ev.q[3]}; pv[e].pose.position = {ev.p[0], ev.p[1], ev.p[2]};
                    pv[e].fov = {-aH, aH, aV, -aV};
                    pv[e].subImage.swapchain = g_st.h; pv[e].subImage.imageArrayIndex = 0;
                    pv[e].subImage.imageRect = {{(int32_t)(e * g_st.w / 2), 0}, {(int32_t)(g_st.w / 2), (int32_t)g_st.h_}};
                }
                proj.space = g_local; proj.viewCount = 2; proj.views = pv;
                layers[0] = (XrCompositionLayerBaseHeader*)&proj; nl = 1;
            } else if (fs.shouldRender && g_imageReady && !g_imgStereo && g_imgGameplay && g_imgPose.valid && head.valid) {
                // modo janela: a imagem foi desenhada olhando na direcao da pose g_imgPose; o quad fica nessa direcao, seguindo so a posicao da cabeca
                // tamanho pela projecao com que o frame foi desenhado (nao pelo aspecto do backbuffer)
                float d = g_quadDist, h = 2 * d * g_imgTanV, w = 2 * d * g_imgTanH, f[3];
                Rotate(g_imgPose.q, 0, 0, -d, f);
                quad.layerFlags = 0; quad.space = g_local; quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                quad.subImage.swapchain = g_mono.h; quad.subImage.imageRect = {{0, 0}, {(int)g_mono.w, (int)g_mono.h_}};
                quad.pose.orientation = {g_imgPose.q[0], g_imgPose.q[1], g_imgPose.q[2], g_imgPose.q[3]};
                quad.pose.position = {head.p[0] + f[0], head.p[1] + f[1], head.p[2] + f[2]};
                quad.size = {w, h};
                layers[0] = (XrCompositionLayerBaseHeader*)&quad; nl = 1;
            } else if (fs.shouldRender && g_imageReady && !g_imgGameplay && g_placed && g_cylExt && g_curved) {
                // painel curvo: cilindro com eixo vertical passando pela cabeca do recentrar; arco = largura da tela, raio = distancia
                cyl.layerFlags = 0; cyl.space = g_local; cyl.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                cyl.subImage.swapchain = g_mono.h; cyl.subImage.imageRect = {{0, 0}, {(int)g_mono.w, (int)g_mono.h_}};
                cyl.pose = g_cylPose; cyl.radius = g_quadDist; cyl.centralAngle = 2 * std::atan(g_quadW / (2 * g_quadDist)); cyl.aspectRatio = (float)g_mono.w / g_mono.h_;
                layers[0] = (XrCompositionLayerBaseHeader*)&cyl; nl = 1;
                snap.ok = true; snap.curved = true; memcpy(snap.p, &g_cylPose.position, 12); memcpy(snap.q, &g_cylPose.orientation, 16); snap.r = cyl.radius; snap.ang = cyl.centralAngle; snap.aspect = cyl.aspectRatio; snap.pw = (int)g_mono.w; snap.ph = (int)g_mono.h_;
            } else if (fs.shouldRender && g_imageReady && !g_imgGameplay && g_placed) {
                quad.layerFlags = 0; quad.space = g_local; quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                quad.subImage.swapchain = g_mono.h; quad.subImage.imageRect = {{0, 0}, {(int)g_mono.w, (int)g_mono.h_}};
                quad.pose = g_quadPose; quad.size = {g_quadW, g_quadW * g_mono.h_ / g_mono.w};
                layers[0] = (XrCompositionLayerBaseHeader*)&quad; nl = 1;
                snap.ok = true; snap.curved = false; memcpy(snap.p, &g_quadPose.position, 12); memcpy(snap.q, &g_quadPose.orientation, 16); snap.w = g_quadW; snap.aspect = (float)g_mono.w / g_mono.h_; snap.pw = (int)g_mono.w; snap.ph = (int)g_mono.h_;
            }
            { std::lock_guard<std::mutex> pl(g_poseMtx); g_panelSnap = snap; }
            // vinheta por cima da cena de gameplay (some nos menus); abre/fecha suave
            { float t = g_vigTarget, step = 6.0f / 120.0f; g_vigCur += t > g_vigCur ? std::fmin(step, t - g_vigCur) : -std::fmin(step, g_vigCur - t); }
            const bool overGame = nl == 1 && g_imgGameplay;
            if (overGame && g_vigCur > 0.02f && !g_vigFailed) {
                if (!g_vigReady) { g_vigReady = InitVignette(); g_vigFailed = !g_vigReady; if (g_vigFailed) Log("VR: vinheta desligada (falha ao criar)"); }
                if (g_vigReady) {
                    float sc = 1.0f + (1.0f - g_vigCur) * 2.2f;      // 1 = vinheta maxima; ~3 = anel fora do campo de visao
                    vig.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT; vig.space = g_view; vig.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                    vig.subImage.swapchain = g_vig.h; vig.subImage.imageRect = {{0, 0}, {kVigN, kVigN}};
                    vig.pose.orientation = {0, 0, 0, 1}; vig.pose.position = {0, 0, -1.0f}; vig.size = {2 * kVigHalf * sc, 2 * kVigHalf * sc};
                    layers[nl++] = (XrCompositionLayerBaseHeader*)&vig;
                }
            }
            // legenda por cima de tudo (depois da vinheta, para nao escurecer)
            if (overGame && SubtitleLayer(head, fs.predictedDisplayTime, sub)) layers[nl++] = (XrCompositionLayerBaseHeader*)&sub;
            XrFrameEndInfo fe{XR_TYPE_FRAME_END_INFO}; fe.displayTime = fs.predictedDisplayTime;
            fe.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE; fe.layerCount = nl; fe.layers = layers;
            if (!Ok(xrEndFrame(g_sess, &fe), "xrEndFrame")) break;
        }
    }
    Log("VR: thread OpenXR encerrada"); g_active = false;
}

// Cria o swapchain na primeira vez (formato compativel com o recurso do jogo). false = tamanho diferente ou falha.
bool EnsureSwapchain(Sc& sc, const D3D12_RESOURCE_DESC& d, uint32_t w, uint32_t h, const char* name) {
    if (sc.h) return sc.w == w && sc.h_ == h;
    uint32_t n = 0; xrEnumerateSwapchainFormats(g_sess, 0, &n, nullptr); std::vector<int64_t> f(n); xrEnumerateSwapchainFormats(g_sess, n, &n, f.data());
    std::string l; for (auto x : f) l += std::to_string((long long)x) + " "; Log("VR: formatos do swapchain: %s", l.c_str());
    int64_t want[2] = {0, 0};
    if (d.Format == DXGI_FORMAT_B8G8R8A8_UNORM || d.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS || d.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) { want[0] = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB; want[1] = DXGI_FORMAT_B8G8R8A8_UNORM; }
    else { want[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; want[1] = DXGI_FORMAT_R8G8B8A8_UNORM; }
    int64_t fmt = 0; for (auto ww : want) { for (auto x : f) if (x == ww) { fmt = ww; break; } if (fmt) break; }
    if (!fmt) { Log("VR: nenhum formato de swapchain compativel com o recurso (DXGI %d)", (int)d.Format); return false; }
    XrSwapchainCreateInfo c{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    c.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT; c.format = fmt; c.sampleCount = 1;
    c.width = w; c.height = h; c.faceCount = 1; c.arraySize = 1; c.mipCount = 1;
    if (!Ok(xrCreateSwapchain(g_sess, &c, &sc.h), "xrCreateSwapchain")) return false;
    xrEnumerateSwapchainImages(sc.h, 0, &n, nullptr); sc.imgs.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
    xrEnumerateSwapchainImages(sc.h, n, &n, (XrSwapchainImageBaseHeader*)sc.imgs.data());
    sc.w = w; sc.h_ = h;
    Log("VR: swapchain %s %ux%u formato %d, %u imagens (recurso do jogo: DXGI %d)", name, w, h, (int)fmt, n, (int)d.Format);
    return true;
}

D3D12_RESOURCE_STATES SrcState() {
    return g_stageState == 1 ? D3D12_RESOURCE_STATE_RENDER_TARGET : g_stageState == 2 ? D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE : g_stageState == 3 ? D3D12_RESOURCE_STATE_COPY_SOURCE : D3D12_RESOURCE_STATE_COMMON;
}
// Grava na lista: barreiras, copia de cada fonte para (dst, x = dstX[i]) e barreiras de volta. Fila/fence/allocator ja prontos.
void RecordCopies(ID3D12Resource* dst, ID3D12Resource* const* src, const UINT* dstX, int n, bool whole) {
    D3D12_RESOURCE_STATES ss = SrcState();
    bool srcBarrier = ss != D3D12_RESOURCE_STATE_COPY_SOURCE && ss != D3D12_RESOURCE_STATE_COMMON;
    D3D12_RESOURCE_BARRIER b[3] = {}; int nb = 0;
    auto tr = [&](ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES z) {
        D3D12_RESOURCE_BARRIER& x = b[nb++]; x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition.pResource = r;
        x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; x.Transition.StateBefore = a; x.Transition.StateAfter = z; };
    tr(dst, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST);
    if (srcBarrier) for (int i = 0; i < n; ++i) tr(src[i], ss, D3D12_RESOURCE_STATE_COPY_SOURCE);
    g_cl->ResourceBarrier(nb, b);
    for (int i = 0; i < n; ++i) {
        if (whole) { g_cl->CopyResource(dst, src[i]); continue; }
        D3D12_TEXTURE_COPY_LOCATION d{}, s{};
        d.pResource = dst; d.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; d.SubresourceIndex = 0;
        s.pResource = src[i]; s.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; s.SubresourceIndex = 0;
        g_cl->CopyTextureRegion(&d, dstX[i], 0, 0, &s, nullptr);
    }
    for (int i = 0; i < nb; ++i) std::swap(b[i].Transition.StateBefore, b[i].Transition.StateAfter);
    g_cl->ResourceBarrier(nb, b);
}
// Copia (fila D3D12) as fontes desembrulhadas para uma imagem do swapchain e a libera. false = nao conseguiu imagem.
bool CopyToSwapchain(Sc& sc, ID3D12Resource* const* src, const UINT* dstX, int n, bool whole) {
    uint32_t idx; XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wi.timeout = 50 * 1000000LL;
    if (XR_FAILED(xrAcquireSwapchainImage(sc.h, &ai, &idx))) return false;
    if (xrWaitSwapchainImage(sc.h, &wi) != XR_SUCCESS) return false;
    WaitFence(); g_alloc->Reset(); g_cl->Reset(g_alloc.Get(), nullptr);
    RecordCopies(sc.imgs[idx].texture, src, dstX, n, whole);
    g_cl->Close();
    ID3D12CommandList* cls[] = {g_cl.Get()}; g_q->ExecuteCommandLists(1, cls);
    g_q->Signal(g_fence.Get(), ++g_fv);
    XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO}; xrReleaseSwapchainImage(sc.h, &ri);
    return true;
}

// ---- captura por olho (D3D9): backbuffer -> (resolve MSAA) -> passe de gamma -> textura do olho
bool EnsureEyeTargets(IDirect3DDevice9* dev, const D3DSURFACE_DESC& sd) {
    if (g_eyeTex[0]) return g_eyeW == sd.Width && g_eyeH == sd.Height;
    for (int e = 0; e < 2; ++e) {
        HRESULT h = dev->CreateTexture(sd.Width, sd.Height, 1, D3DUSAGE_RENDERTARGET, sd.Format, D3DPOOL_DEFAULT, &g_eyeTex[e], nullptr);
        if (FAILED(h)) { Log("VR: CreateTexture do olho %d falhou 0x%08lx", e, h); return false; }
        g_eyeTex[e]->GetSurfaceLevel(0, &g_eyeSurf[e]);
    }
    g_eyeW = sd.Width; g_eyeH = sd.Height;
    if (g_gammaOn) {
        bool ok = SUCCEEDED(dev->CreateTexture(sd.Width, sd.Height, 1, D3DUSAGE_RENDERTARGET, sd.Format, D3DPOOL_DEFAULT, &g_resolve, nullptr)) &&
                  SUCCEEDED(g_resolve->GetSurfaceLevel(0, &g_resolveSurf)) &&
                  SUCCEEDED(dev->CreateTexture(256, 1, 1, 0, D3DFMT_A8R8G8B8, D3DPOOL_MANAGED, &g_lut, nullptr)) &&
                  SUCCEEDED(dev->CreatePixelShader((const DWORD*)g_gammaPS, &g_ps)) &&
                  SUCCEEDED(dev->CreateStateBlock(D3DSBT_ALL, &g_sb));
        if (!ok) { Log("VR: recursos do passe de gamma falharam; olhos sem gamma"); g_gammaOn = 0; }
    }
    Log("VR: texturas dos olhos %ux%u fmt %d (multisample do backbuffer=%d) gamma=%d", sd.Width, sd.Height, (int)sd.Format, (int)sd.MultiSampleType, g_gammaOn);
    return true;
}

// Fase 8c: modelo da lanterna na mao livre. Desenhado depois do gamma, no alvo do olho, com teste de profundidade contra o INTZ do jogo
// (sem escrever): o braco e o cenario o escondem, e o escurecimento nao o atinge. Geometria no espaco do olho; projecao simetrica do frame.
std::string g_dumpDir;   // pasta do ini (com barra final)
// Malha da lanterna (torch.obj ao lado do ini). Unidades do arquivo: eixo Y = comprimento, lente em y = kLensY; vertices em ordem de grupo.
struct LampTri { float p[3][3]; DWORD c; };
std::vector<LampTri> g_lampMesh; bool g_lampMeshTried = false; float g_lampLenCm = 16.0f; const float kObjLen = 1.5f, kObjLensY = 1.42f;
void LoadLampMesh(const std::string& path) {
    g_lampMeshTried = true;
    FILE* f = fopen(path.c_str(), "rb"); if (!f) { Log("Luz: %s nao encontrado, lanterna de cilindro", path.c_str()); return; }
    std::vector<std::array<float, 3>> v; DWORD gc = 0xff383b40; char line[512];
    auto color = [](const char* g) -> DWORD { return strstr(g, "Lente") ? 0xffe8d49c : strstr(g, "Refletor") ? 0xff7c7c76 : strstr(g, "Botao") ? 0xff6e2620 : 0xff383b40; };
    const float L[3] = {0.4f, 0.55f, 0.75f};   // luz fixa no referencial do modelo (sombreamento plano)
    while (fgets(line, sizeof line, f)) {
        if (line[0] == 'v' && line[1] == ' ') { float x, y, z; if (sscanf(line + 2, "%f %f %f", &x, &y, &z) == 3) v.push_back({x, y, z}); }
        else if (line[0] == 'g' && line[1] == ' ') { char g[64] = {}; sscanf(line + 2, "%63s", g); gc = color(g); }
        else if (line[0] == 'f' && line[1] == ' ') {
            std::vector<int> ix; const char* q = line + 2; int k, used;
            while (sscanf(q, "%d%n", &k, &used) == 1) { ix.push_back(k < 0 ? (int)v.size() + k : k - 1); q += used; while (*q && *q != ' ' && *q != '\n' && *q != '\r') ++q; while (*q == ' ') ++q; }
            for (size_t i = 2; i < ix.size(); ++i) {
                const int a = ix[0], b = ix[i - 1], c = ix[i]; if (a < 0 || b < 0 || c < 0 || a >= (int)v.size() || b >= (int)v.size() || c >= (int)v.size()) continue;
                LampTri t; for (int j = 0; j < 3; ++j) { const auto& w = v[j == 0 ? a : j == 1 ? b : c]; t.p[j][0] = w[0]; t.p[j][1] = w[1]; t.p[j][2] = w[2]; }
                float e1[3], e2[3], n[3], m[3]; for (int j = 0; j < 3; ++j) { e1[j] = t.p[1][j] - t.p[0][j]; e2[j] = t.p[2][j] - t.p[0][j]; m[j] = (t.p[0][j] + t.p[1][j] + t.p[2][j]) / 3; }
                n[0] = e1[1] * e2[2] - e1[2] * e2[1]; n[1] = e1[2] * e2[0] - e1[0] * e2[2]; n[2] = e1[0] * e2[1] - e1[1] * e2[0];
                const float nl = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
                float sh = 1.0f;
                if (nl > 1e-9f && gc != 0xffe8d49c) {
                    const float o[3] = {m[0], m[1] - kObjLen / 2, m[2]};      // para fora a partir do eixo/centro
                    if (n[0] * o[0] + n[1] * o[1] + n[2] * o[2] < 0) for (int j = 0; j < 3; ++j) n[j] = -n[j];
                    const float d = (n[0] * L[0] + n[1] * L[1] + n[2] * L[2]) / nl; sh = 0.55f + 0.45f * (d > 0 ? d : 0);
                }
                DWORD c32 = 0xff000000; for (int s2 = 0; s2 < 24; s2 += 8) { float ch = (float)((gc >> s2) & 0xff) * sh; c32 |= (DWORD)(ch > 255 ? 255 : ch) << s2; }
                t.c = c32; g_lampMesh.push_back(t);
            }
        }
    }
    fclose(f);
    Log("Luz: lanterna %s: %u vertices, %u triangulos, comprimento %.0f cm", path.c_str(), (unsigned)v.size(), (unsigned)g_lampMesh.size(), g_lampLenCm);
}
int g_lampDepth = 1; float g_lampBias = 3.0f;   // [Light] LampBiasCm   // [Light] LampDepth: 1 = o modelo respeita o depth do jogo (o braco do jogo o esconde)
IDirect3DStateBlock9* g_sbLamp = nullptr; bool g_lampInPass[2] = {false, false}; int g_lampInPassCfg = 1;
// inPass = dentro da passada da cena do jogo (logo depois dos bracos): mesmo alvo, mesmo depth e mesma camera; escreve o depth e restaura o estado.
void DrawLampModel(IDirect3DDevice9* dev, const EyeLight& el, bool inPass = false) {
    if (!el.model || !el.on || (!inPass && (!g_gameDepth || !g_gameDepthSurf)) || el.p22 == 0 || !(el.tanH > 0) || !(el.tanV > 0)) return;
    struct V { float x, y, z; DWORD c; };
    static V vs[3000]; int n = 0;
    if (!g_lampMeshTried) LoadLampMesh(g_dumpDir + "torch.obj");
    const bool mesh = !g_lampMesh.empty();
    if (mesh) {      // modelo externo: Y do arquivo -> eixo da lanterna (dir), X/Z -> eixos da mao; a lente (y = kObjLensY) fica em lensT metros da palma
        const float sc = g_lampLenCm / 100.0f / kObjLen * el.unit, off = el.lensT * el.unit;
        for (const LampTri& t : g_lampMesh) for (int k = 0; k < 3 && n + 3 <= 3000; ++k) {
            const float x = t.p[k][0], y = t.p[k][1] - kObjLensY, z = t.p[k][2]; V& o = vs[n++]; float* d = &o.x;
            for (int j = 0; j < 3; ++j) d[j] = el.mp[j] + el.mx[j] * x * sc + el.my[j] * z * sc + el.dir[j] * (y * sc + off);
            o.c = t.c;
            // vies de profundidade: aproxima o vertice do olho ao longo do raio (a posicao na tela nao muda; so o z), para a parte enterrada na mao aparecer
            const float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]), kb = g_lampBias * el.unit / 100.0f; if (dl > kb && dl > 1e-3f) { const float f = (dl - kb) / dl; d[0] *= f; d[1] *= f; d[2] *= f; }
        }
    }
    if (!mesh) {
    const int kSeg = 16; const float kPi = 3.14159265f;
    // Perfil ao longo do eixo (t em metros a partir da palma, raio em metros): corpo, corte para a cabeca, cabeca aberta ate a lente.
    struct Ring { float t, r; DWORD c0, c1; };   // c0 = cor do lado de cima, c1 = do lado de baixo (da mao)
    const float L = el.lensT;
    const Ring rg[] = {{-0.075f, 0.016f, 0xff4a4e56, 0xff202328}, {0.010f, 0.016f, 0xff4a4e56, 0xff202328}, {0.014f, 0.020f, 0xff6a6e76, 0xff2c3036},
                       {L - 0.004f, 0.030f, 0xff8a8e96, 0xff3a3e44}, {L, 0.030f, 0xffb0a888, 0xff6a6450}};
    const int nr = (int)(sizeof rg / sizeof rg[0]);
    float ring[5][kSeg][3]; DWORD col[5][kSeg];
    const float* z = el.dir;
    for (int i = 0; i < nr; ++i) for (int k = 0; k < kSeg; ++k) {
        const float a = 2 * kPi * k / kSeg, cx = std::cos(a), sy = std::sin(a), r = rg[i].r;
        for (int j = 0; j < 3; ++j) ring[i][k][j] = el.mp[j] + (el.mx[j] * cx * r + el.my[j] * sy * r + z[j] * rg[i].t) * el.unit;
        const float w = 0.5f + 0.5f * sy;       // 1 = cima da mao
        DWORD c = 0xff000000; for (int sh = 0; sh < 24; sh += 8) { const float a0 = (float)((rg[i].c0 >> sh) & 0xff), a1 = (float)((rg[i].c1 >> sh) & 0xff); c |= (DWORD)(a1 + (a0 - a1) * w) << sh; }
        col[i][k] = c;
    }
    auto put = [&](int i, int k) { vs[n++] = {ring[i][k][0], ring[i][k][1], ring[i][k][2], col[i][k]}; };
    for (int i = 0; i + 1 < nr; ++i) for (int k = 0; k < kSeg; ++k) { const int k2 = (k + 1) % kSeg; put(i, k); put(i + 1, k); put(i, k2); put(i, k2); put(i + 1, k); put(i + 1, k2); }
    // Lente: leque no ultimo anel, centro mais claro (brilha quando acesa).
    float c0[3]; for (int j = 0; j < 3; ++j) c0[j] = el.mp[j] + z[j] * L * el.unit;
    for (int k = 0; k < kSeg; ++k) { const int k2 = (k + 1) % kSeg; vs[n++] = {c0[0], c0[1], c0[2], 0xfffff2c8}; put(nr - 1, k); put(nr - 1, k2); }
    // Fundo do corpo (tampa) para nao ficar oco por tras.
    { float b[3]; for (int j = 0; j < 3; ++j) b[j] = el.mp[j] + z[j] * rg[0].t * el.unit; for (int k = 0; k < kSeg; ++k) { const int k2 = (k + 1) % kSeg; vs[n++] = {b[0], b[1], b[2], 0xff303338}; put(0, k2); put(0, k); } }
    }
    if (inPass) { if (!g_sbLamp && FAILED(dev->CreateStateBlock(D3DSBT_ALL, &g_sbLamp))) return; g_sbLamp->Capture(); }
    D3DMATRIX id{}; id._11 = id._22 = id._33 = id._44 = 1;
    D3DMATRIX pr{}; pr._11 = 1 / el.tanH; pr._22 = 1 / el.tanV; pr._33 = el.p22; pr._34 = -1; pr._43 = el.p32;
    dev->SetTransform(D3DTS_WORLD, &id); dev->SetTransform(D3DTS_VIEW, &id); dev->SetTransform(D3DTS_PROJECTION, &pr);
    if (!inPass) { dev->SetRenderTarget(0, g_eyeSurf[&el - g_eyeLight]); dev->SetDepthStencilSurface(g_gameDepthSurf); D3DVIEWPORT9 vp = {0, 0, g_eyeW, g_eyeH, 0, 1}; dev->SetViewport(&vp); }
    dev->SetVertexShader(nullptr); dev->SetPixelShader(nullptr); dev->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE);
    dev->SetTexture(0, nullptr); dev->SetTexture(1, nullptr);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1); dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1); dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE); dev->SetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    const DWORD rs[][2] = {{D3DRS_ZENABLE, (DWORD)(inPass || g_lampDepth ? 1 : 0)}, {D3DRS_ZWRITEENABLE, (DWORD)(inPass ? 1 : 0)}, {D3DRS_ZFUNC, D3DCMP_LESSEQUAL}, {D3DRS_ALPHABLENDENABLE, 0}, {D3DRS_ALPHATESTENABLE, 0},
                           {D3DRS_CULLMODE, D3DCULL_NONE}, {D3DRS_LIGHTING, 0}, {D3DRS_STENCILENABLE, 0}, {D3DRS_SCISSORTESTENABLE, 0}, {D3DRS_FOGENABLE, 0},
                           {D3DRS_SRGBWRITEENABLE, 0}, {D3DRS_COLORWRITEENABLE, 0xf}, {D3DRS_FILLMODE, D3DFILL_SOLID}, {D3DRS_CLIPPLANEENABLE, 0}, {D3DRS_SPECULARENABLE, 0}};
    for (auto& r : rs) dev->SetRenderState((D3DRENDERSTATETYPE)r[0], r[1]);
    static int logged = 0;
    if (inPass) {
        const HRESULT h = dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, n / 3, vs, sizeof(V)); g_sbLamp->Apply();
        if (logged < 3) { ++logged; Log("Luz: lanterna desenhada NA PASSADA da cena (%d triangulos) hr=0x%08lx", n / 3, h); }
        return;
    }
    if (SUCCEEDED(dev->BeginScene())) {
        const HRESULT h = dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, n / 3, vs, sizeof(V)); dev->EndScene();
        if (logged < 3) { ++logged; Log("Luz: lanterna desenhada DEPOIS da cena, fallback (%d triangulos) hr=0x%08lx", n / 3, h); }
    }
}

// Valores da luz nova; relidos do ini a cada F4 (ajuste sem reiniciar o jogo)
void ReadLight3(const char* ini) {
    g_beamLight = GetPrivateProfileIntA("Light", "BeamLight", 40, ini) / 100.0f; g_beamObj = GetPrivateProfileIntA("Light", "BeamObj", 50, ini) / 100.0f;
    g_beamFall = GetPrivateProfileIntA("Light", "BeamFalloff", 120, ini) / 100.0f; if (g_beamFall < 0.2f) g_beamFall = 0.2f;   // fase 8f
    g_beamVol = GetPrivateProfileIntA("Light", "BeamVol", 12, ini) / 100.0f; g_beamVolSteps = (int)GetPrivateProfileIntA("Light", "BeamVolSteps", 8, ini); g_beamVolSteps = g_beamVolSteps < 1 ? 1 : g_beamVolSteps > 16 ? 16 : g_beamVolSteps;
    g_beamVolRange = (int)GetPrivateProfileIntA("Light", "BeamVolRangeM", 6, ini);   // 8f: alcance do facho no ar (m)
    g_normalPx = (int)GetPrivateProfileIntA("Light", "NormalPx", 1, ini); if (g_normalPx < 1) g_normalPx = 1;
    static bool first = true; if (!first) shadow::ReadTuning(); first = false;   // F4 rele tambem o vies e a suavidade das sombras
}
bool EnsureLight3(IDirect3DDevice9* dev) {
    if (g_ps3) return true;
    if (g_light3Failed) return false;
    const D3DVERTEXELEMENT9 el[] = {{0, 0, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0}, D3DDECL_END()};
    HRESULT h;
    if (FAILED(h = dev->CreateVertexDeclaration(el, &g_decl3)) || FAILED(h = dev->CreateVertexShader((const DWORD*)g_lightVS, &g_vs3)) || FAILED(h = dev->CreatePixelShader((const DWORD*)g_lightPS, &g_ps3))) {
        Log("Luz: shaders da luz nova (vs_3_0/ps_3_0) falharam 0x%08lx; fica o feixe aprovado", h); g_light3Failed = true;
        if (g_ps3) { g_ps3->Release(); g_ps3 = nullptr; } if (g_vs3) { g_vs3->Release(); g_vs3 = nullptr; } if (g_decl3) { g_decl3->Release(); g_decl3 = nullptr; }
        return false;
    }
    Log("Luz: shaders da luz nova criados (BeamModel=%d, BeamLight=%.2f, BeamObj=%.2f, NormalPx=%d)", g_beamModel, g_beamLight, g_beamObj, g_normalPx);
    return true;
}

bool GammaPass(IDirect3DDevice9* dev, IDirect3DSurface9* dst, int eye) {
    if (g_rampDirty) {
        D3DLOCKED_RECT lr;
        if (SUCCEEDED(g_lut->LockRect(0, &lr, nullptr, 0))) {
            DWORD* p = (DWORD*)lr.pBits;
            for (int i = 0; i < 256; ++i) p[i] = 0xff000000u | ((g_ramp.red[i] >> 8) << 16) | ((g_ramp.green[i] >> 8) << 8) | (g_ramp.blue[i] >> 8);
            g_lut->UnlockRect(0); g_rampDirty = false;
        }
    }
    IDirect3DSurface9 *oldRt = nullptr, *oldDs = nullptr;
    g_sb->Capture();
    dev->GetRenderTarget(0, &oldRt); dev->GetDepthStencilSurface(&oldDs);
    dev->SetRenderTarget(0, dst); dev->SetDepthStencilSurface(nullptr);
    D3DVIEWPORT9 vp = {0, 0, g_eyeW, g_eyeH, 0, 1}; dev->SetViewport(&vp);
    dev->SetVertexShader(nullptr); dev->SetPixelShader(g_ps); dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX2);
    dev->SetTexture(0, g_resolve); dev->SetTexture(1, g_lut);
    const EyeLight& el = g_eyeLight[eye]; const bool depthOk = g_gameDepth && (g_depthView || el.on);
    if (depthOk) dev->SetTexture(2, g_gameDepth);
    albedo::View av{}; const bool aview = albedo::Consume(dev, &av) && g_gameDepth && av.ps;   // fase 8d-1: vista do buffer de cor da textura (diagnostico)
    // fase 8d-2: luz nova so com a lanterna acesa e o buffer gravado nesta passada; senao, o shader aprovado (gamma_ps) sem mudanca
    const bool light3 = !aview && g_beamModel && el.on && depthOk && !g_depthView && av.has && av.color && av.depth && EnsureLight3(dev);
    if (aview) {
        dev->SetPixelShader(av.ps); dev->SetTexture(1, av.color); dev->SetTexture(2, g_gameDepth); dev->SetTexture(3, av.depth);
        const float a0[4] = {av.eps, av.has ? 1.0f : 0.0f, 0, 0}; dev->SetPixelShaderConstantF(0, a0, 1);
    } else
    {
        const float zd = depthOk ? 1.0f : 0.0f;
        const float p22 = el.p22, p32 = el.p32;
        const float c0[4] = {g_darkOn && g_darkRt ? g_darkExp : 0.0f, 1.0f / g_darkKnee, g_depthView && depthOk ? 1.0f : 0.0f, el.on && depthOk ? 1.0f : 0.0f};
        const float c1[4] = {p22, p32 != 0 ? p32 : 1.0f, 1.0f / 2000.0f, el.invRange};
        const float c2[4] = {el.pos[0], el.pos[1], el.pos[2], el.cosOut};
        const float c3[4] = {el.dir[0], el.dir[1], el.dir[2], 1.0f / (el.cosIn - el.cosOut > 0.0001f ? el.cosIn - el.cosOut : 0.0001f)};
        const float c4[4] = {g_beamTint[0], g_beamTint[1], g_beamTint[2], g_beamFloor};
        const float c5[4] = {g_beamGain, g_beamLift, g_beamSat, zd};
        dev->SetPixelShaderConstantF(0, c0, 1); dev->SetPixelShaderConstantF(1, c1, 1); dev->SetPixelShaderConstantF(2, c2, 1);
        dev->SetPixelShaderConstantF(3, c3, 1); dev->SetPixelShaderConstantF(4, c4, 1); dev->SetPixelShaderConstantF(5, c5, 1);
        if (light3) {
            const float c6[4] = {1.0f / g_eyeW, 1.0f / g_eyeH, el.tanH, el.tanV};
            const float c7[4] = {g_beamTint[0] * g_beamLight, g_beamTint[1] * g_beamLight, g_beamTint[2] * g_beamLight, av.eps};
            const float c8[4] = {1.0f, (float)g_normalPx, g_beamObj, av.normal ? 1.0f : 0.0f};   // w: 8e-4, angulo dos NPCs em s6
            dev->SetPixelShaderConstantF(6, c6, 1); dev->SetPixelShaderConstantF(7, c7, 1); dev->SetPixelShaderConstantF(8, c8, 1);
            dev->SetVertexShader(g_vs3); dev->SetVertexDeclaration(g_decl3); dev->SetPixelShader(g_ps3);
            dev->SetTexture(3, av.color); dev->SetTexture(4, av.depth);
            float S[16], s13[4], s14[4]; IDirect3DTexture9* st = nullptr;   // fase 8e-3: mapa de sombras da lanterna (c13.y = 0: sem sombra)
            if (shadow::ForEye(eye, S, s13, s14, &st)) dev->SetTexture(5, st);
            if (av.normal) dev->SetTexture(6, av.normal);
            dev->SetPixelShaderConstantF(9, S, 4); dev->SetPixelShaderConstantF(13, s13, 1); dev->SetPixelShaderConstantF(14, s14, 1);
            const float c15[4] = {g_beamFall, g_beamVolOn ? g_beamVol : 0.0f, (float)g_beamVolSteps, std::fmin(1.0f, (float)g_beamVolRange / std::fmax(1.0f, (float)GetPrivateProfileIntA("Light", "RangeM", 18, g_lightIni.c_str())))};   // fase 8f
            dev->SetPixelShaderConstantF(15, c15, 1);
            static int logged = 0; if (logged < 2) { ++logged; Log("Luz: luz nova (8d-2) no olho %d", eye); }
        }
    }
    for (DWORD s = 0; s < 7; ++s) {
        dev->SetSamplerState(s, D3DSAMP_MINFILTER, D3DTEXF_POINT); dev->SetSamplerState(s, D3DSAMP_MAGFILTER, s == 1 && !aview ? D3DTEXF_LINEAR : D3DTEXF_POINT);
        dev->SetSamplerState(s, D3DSAMP_MIPFILTER, D3DTEXF_NONE); dev->SetSamplerState(s, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        dev->SetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); dev->SetSamplerState(s, D3DSAMP_SRGBTEXTURE, 0);
    }
    const DWORD rs[][2] = {{D3DRS_ZENABLE, 0}, {D3DRS_ZWRITEENABLE, 0}, {D3DRS_ALPHABLENDENABLE, 0}, {D3DRS_ALPHATESTENABLE, 0}, {D3DRS_CULLMODE, D3DCULL_NONE},
                           {D3DRS_STENCILENABLE, 0}, {D3DRS_SCISSORTESTENABLE, 0}, {D3DRS_FOGENABLE, 0}, {D3DRS_SRGBWRITEENABLE, 0},
                           {D3DRS_COLORWRITEENABLE, 0xf}, {D3DRS_FILLMODE, D3DFILL_SOLID}, {D3DRS_CLIPPLANEENABLE, 0}};
    for (auto& r : rs) dev->SetRenderState((D3DRENDERSTATETYPE)r[0], r[1]);
    float W = (float)g_eyeW - 0.5f, H = (float)g_eyeH - 0.5f;
    // texcoord 1 = raio da vista do canto (x,y em unidades por metro de profundidade; z = -1 implicito no shader); projecao simetrica do frame
    const float tx = el.tanH, ty = el.tanV;
    struct V { float x, y, z, w, u, v, rx, ry; } q[4] = {{-0.5f, -0.5f, 0, 1, 0, 0, -tx, ty}, {W, -0.5f, 0, 1, 1, 0, tx, ty}, {-0.5f, H, 0, 1, 0, 1, -tx, -ty}, {W, H, 0, 1, 1, 1, tx, -ty}};
    const float q3[4][4] = {{-1, 1, 0, 1}, {1, 1, 0, 1}, {-1, -1, 0, 1}, {1, -1, 0, 1}};   // luz nova: espaco de recorte; o shader acha o uv pelo VPOS
    bool ok = SUCCEEDED(dev->BeginScene());
    if (ok) { ok = SUCCEEDED(light3 ? dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q3, sizeof q3[0]) : dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(V))); dev->EndScene(); }
    dev->SetTexture(2, nullptr);                  // o INTZ volta a ser so a profundidade do jogo
    if (aview || light3) { dev->SetTexture(1, nullptr); dev->SetTexture(3, nullptr); dev->SetTexture(4, nullptr); dev->SetTexture(5, nullptr); dev->SetTexture(6, nullptr); }   // o INTZ do buffer (e o mapa de sombras, e o 2o alvo) volta a ser depth na proxima passada
    if (ok && el.model && !g_lampInPass[eye]) DrawLampModel(dev, el);
    g_lampInPass[eye] = false;
    if (ok) { dev->SetRenderTarget(0, dst); dev->SetViewport(&vp); wheel::Draw(dev, eye, g_eyeW, g_eyeH, el.tanH, el.tanV); }   // fase 10: roda por cima de tudo
    dev->SetRenderTarget(0, oldRt); dev->SetDepthStencilSurface(oldDs);
    if (oldRt) oldRt->Release(); if (oldDs) oldDs->Release();
    g_sb->Apply();
    return ok;
}
// Diagnostico: grava a textura de um olho em BMP (24 bits) e devolve os pixels para comparar os olhos.
bool DumpEye(IDirect3DDevice9* dev, int e, const char* path, std::vector<unsigned char>& px) {
    IDirect3DSurface9* sys = nullptr; D3DSURFACE_DESC sd; g_eyeSurf[e]->GetDesc(&sd);
    if (FAILED(dev->CreateOffscreenPlainSurface(sd.Width, sd.Height, sd.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr))) return false;
    bool ok = false; D3DLOCKED_RECT lr;
    if (SUCCEEDED(dev->GetRenderTargetData(g_eyeSurf[e], sys)) && SUCCEEDED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
        UINT w = sd.Width, h = sd.Height, row = (w * 3 + 3) & ~3u; px.assign((size_t)row * h, 0);
        for (UINT y = 0; y < h; ++y) { const BYTE* s = (const BYTE*)lr.pBits + (size_t)(h - 1 - y) * lr.Pitch; BYTE* d = &px[(size_t)y * row]; for (UINT x = 0; x < w; ++x) { d[x * 3] = s[x * 4]; d[x * 3 + 1] = s[x * 4 + 1]; d[x * 3 + 2] = s[x * 4 + 2]; } }
        sys->UnlockRect();
        FILE* f = fopen(path, "wb");
        if (f) {
            BITMAPFILEHEADER fh{}; BITMAPINFOHEADER ih{}; fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + (DWORD)px.size();
            ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = h; ih.biPlanes = 1; ih.biBitCount = 24;
            fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f); fwrite(px.data(), 1, px.size(), f); fclose(f); ok = true;
        }
    }
    sys->Release(); return ok;
}

// PNG sem compressao (blocos "stored" do deflate): grava px (BGR, linhas de baixo para cima, alinhadas a 4 bytes, como sai de DumpEye).
bool WritePng(const char* path, const std::vector<unsigned char>& px, UINT w, UINT h) {
    static unsigned crcT[256]; if (!crcT[1]) for (unsigned n = 0; n < 256; ++n) { unsigned c = n; for (int k = 0; k < 8; ++k) c = c & 1 ? 0xedb88320u ^ (c >> 1) : c >> 1; crcT[n] = c; }
    auto crc = [&](const unsigned char* d, size_t n, unsigned c) { c = ~c; for (size_t i = 0; i < n; ++i) c = crcT[(c ^ d[i]) & 0xff] ^ (c >> 8); return ~c; };
    const size_t row = (w * 3 + 3) & ~3u, rawRow = 1 + (size_t)w * 3; std::vector<unsigned char> raw(rawRow * h);
    for (UINT y = 0; y < h; ++y) { unsigned char* d = &raw[rawRow * y]; const unsigned char* s2 = &px[row * (h - 1 - y)]; d[0] = 0; for (UINT x = 0; x < w; ++x) { d[1 + x * 3] = s2[x * 3 + 2]; d[2 + x * 3] = s2[x * 3 + 1]; d[3 + x * 3] = s2[x * 3]; } }
    std::vector<unsigned char> z = {0x78, 0x01}; unsigned a = 1, b = 0;
    for (size_t o = 0; o < raw.size(); o += 65535) {
        const size_t n = std::min<size_t>(65535, raw.size() - o); z.push_back(o + n >= raw.size() ? 1 : 0);
        z.push_back(n & 0xff); z.push_back(n >> 8); z.push_back(~n & 0xff); z.push_back((~n >> 8) & 0xff); z.insert(z.end(), raw.begin() + o, raw.begin() + o + n);
    }
    for (unsigned char ch : raw) { a = (a + ch) % 65521; b = (b + a) % 65521; }
    const unsigned ad = (b << 16) | a; for (int k = 3; k >= 0; --k) z.push_back((ad >> (8 * k)) & 0xff);
    FILE* f = fopen(path, "wb"); if (!f) return false;
    auto be = [&](unsigned v) { unsigned char t[4] = {(unsigned char)(v >> 24), (unsigned char)(v >> 16), (unsigned char)(v >> 8), (unsigned char)v}; fwrite(t, 1, 4, f); };
    auto chunk = [&](const char* ty, const unsigned char* d, size_t n) { be((unsigned)n); fwrite(ty, 1, 4, f); if (n) fwrite(d, 1, n, f); unsigned c = crc((const unsigned char*)ty, 4, 0); be(crc(d, n, c)); };
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    unsigned char ih[13] = {(unsigned char)(w >> 24), (unsigned char)(w >> 16), (unsigned char)(w >> 8), (unsigned char)w, (unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), (unsigned char)h, 8, 2, 0, 0, 0};
    chunk("IHDR", ih, 13); chunk("IDAT", z.data(), z.size()); chunk("IEND", nullptr, 0);
    fclose(f); return true;
}
// Atalho de print ([VR] ShotKey, padrao F9): grava o olho esquerdo (a imagem do headset, ja com gamma/escurecimento/lanterna) em prints\print_AAAAMMDD_HHMMSS.png ao lado do ini.
int g_shotKey = VK_F9, g_shotBtn = BtnRStick;   // g_shotBtn: botao do controle que tambem tira o print (-1 = nenhum)
void TakeShot(IDirect3DDevice9* dev) {
    static bool down = false; const bool k = g_shotKey && (GetAsyncKeyState(g_shotKey) & 0x8000) != 0; bool fire = k && !down; down = k;
    { static unsigned last = 0; static bool have = false; Pad pad; if (g_shotBtn >= 0 && GetPad(&pad)) { if (have && pad.presses[g_shotBtn] != last) fire = true; last = pad.presses[g_shotBtn]; have = true; } }
    if (!fire) return;
    CreateDirectoryA((g_dumpDir + "prints").c_str(), nullptr);
    SYSTEMTIME t; GetLocalTime(&t); char path[300]; snprintf(path, sizeof path, "%sprints\\print_%04d%02d%02d_%02d%02d%02d.png", g_dumpDir.c_str(), t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    std::vector<unsigned char> px; char bmp[300]; snprintf(bmp, sizeof bmp, "%sprints\\tmp.bmp", g_dumpDir.c_str());
    const bool ok = DumpEye(dev, 0, bmp, px) && WritePng(path, px, g_eyeW, g_eyeH); DeleteFileA(bmp);
    Log("Print: %s %s", ok ? "gravado" : "FALHOU", path);
    { const EyeLight& el = g_eyeLight[0];   // onde a lanterna cai na tela do olho esquerdo (pixels da imagem do print)
      if (el.model && el.on && el.tanH > 0 && el.tanV > 0) {
          auto scr = [&](const float p[3], float* x, float* y, float* z) { *z = -p[2]; *x = *z > 0.01f ? (0.5f + 0.5f * p[0] / (*z * el.tanH)) * g_eyeW : -1; *y = *z > 0.01f ? (0.5f - 0.5f * p[1] / (*z * el.tanV)) * g_eyeH : -1; };
          float x0, y0, z0, x1, y1, z1, tail[3], lens[3];
          for (int j = 0; j < 3; ++j) { lens[j] = el.mp[j] + el.dir[j] * el.lensT * el.unit; tail[j] = el.mp[j] - el.dir[j] * (g_lampLenCm / 100.0f - el.lensT) * el.unit; }
          scr(tail, &x0, &y0, &z0); scr(lens, &x1, &y1, &z1);
          float xp, yp, zp; scr(el.mp, &xp, &yp, &zp);
          Log("Print: lanterna na tela: palma (%.0f,%.0f) a %.1f u | lente (%.0f,%.0f) a %.1f u | traseira (%.0f,%.0f) a %.1f u | dir (%.2f %.2f %.2f) | depth=%d vies=%.1f", xp, yp, zp, x1, y1, z1, x0, y0, z0, el.dir[0], el.dir[1], el.dir[2], g_lampDepth, g_lampBias);
      } else Log("Print: lanterna sem modelo neste quadro (model=%d on=%d)", (int)el.model, (int)el.on); } if (ok) Haptic(0, 0.3f, 0.05f);
}

// ---- Q3 (CoC Standalone): ponte TCP com o app Android (fork do Winlator) no lugar do OpenXR/D3D9On12.
// A pose e os controles chegam por vrbridge; os olhos vao lado a lado no backbuffer do jogo, com a faixa do quadro na ultima linha.
bool g_bridge = false; int g_bridgeWide = 1; uint32_t g_bridgeSeq = 0; std::atomic<int> g_bridgePerf{-1};   // rodada 20: nivel de clock que o app pediu (bits 5-7 do flags)

// Roda na thread da ponte a cada quadro novo do headset: publica pose/olhos/controles e faz o recentrar e o painel (como o XrLoop).
void BridgeState(const Q3State& s) {
    auto pose = [](const float* a, float q[4], float p[3]) { p[0] = a[0]; p[1] = a[1]; p[2] = a[2]; q[0] = a[3]; q[1] = a[4]; q[2] = a[5]; q[3] = a[6]; };
    Stereo st{}; st.head.q[3] = 1;
    g_bridgePerf = (int)((s.flags >> 5) & 7) - 1;
    if (s.flags & 1) {
        pose(s.head, st.head.q, st.head.p); st.head.valid = true;
        for (int e = 0; e < 2; ++e) { pose(s.eye[e], st.eye[e].q, st.eye[e].p); memcpy(st.eye[e].fov, s.fov[e], sizeof st.eye[e].fov); }
        st.eyesValid = true;
    }
    for (int h = 0; h < 2; ++h) {   // Q4: grip (posicao) + aim (orientacao), como o LocateHands do PC
        HandPose& o = st.hand[h]; o.trigger = s.trigger[h]; o.squeeze = s.squeeze[h];
        o.valid = (s.flags >> (3 + h) & 1) != 0;
        if (o.valid) { memcpy(o.p, s.hand[h], 12); memcpy(o.aimQ, s.hand[h] + 3, 16); }
        static int last[2] = {-1, -1}, logs = 0;
        if ((int)o.valid != last[h]) { last[h] = o.valid; if (logs++ < 60) Log("Ponte: pose do controle %s %s", h ? "direito" : "esquerdo", o.valid ? "VALIDA" : "invalida"); }
    }
    Pad p{}; p.lx = s.stick[0]; p.ly = s.stick[1]; p.rx = s.stick[2]; p.ry = s.stick[3]; p.focused = (s.flags & 4) != 0;
    for (int i = 0; i < BtnCount && i < Q3_BTN_COUNT; ++i) { p.btn[i] = ((s.buttons >> i) & 1) != 0; p.presses[i] = s.presses[i]; }
    static bool lastFocus = false; if (p.focused != lastFocus) { lastFocus = p.focused; Log("Ponte: controles %s", p.focused ? "com foco" : "SEM foco"); }
    { std::lock_guard<std::mutex> l(g_padMtx); g_pad = p; }
    {
        std::lock_guard<std::mutex> pl(g_poseMtx); g_cur = st;
        if (st.eyesValid) {
            float th = 0, tv = 0;
            for (auto& e : st.eye) { th = std::fmax(th, std::fmax(std::tan(-e.fov[0]), std::tan(e.fov[1]))); tv = std::fmax(tv, std::fmax(std::tan(e.fov[2]), std::tan(-e.fov[3]))); }
            g_tanH = th; g_tanV = tv;
        }
    }
    static bool loggedViews = false;
    if (!loggedViews && st.eyesValid) {
        loggedViews = true; const EyeView* e = st.eye;
        float dx = e[1].p[0] - e[0].p[0], dy = e[1].p[1] - e[0].p[1], dz = e[1].p[2] - e[0].p[2];
        Log("Ponte: olhos: IPD=%.1f mm | fov E(%.1f %.1f %.1f %.1f) D(%.1f %.1f %.1f %.1f) graus", 1000 * std::sqrt(dx * dx + dy * dy + dz * dz),
            e[0].fov[0] * 57.2958f, e[0].fov[1] * 57.2958f, e[0].fov[2] * 57.2958f, e[0].fov[3] * 57.2958f, e[1].fov[0] * 57.2958f, e[1].fov[1] * 57.2958f, e[1].fov[2] * 57.2958f, e[1].fov[3] * 57.2958f);
    }
    if (!st.head.valid) return;
    XrPosef hp{{st.head.q[0], st.head.q[1], st.head.q[2], st.head.q[3]}, {st.head.p[0], st.head.p[1], st.head.p[2]}};
    std::lock_guard<std::mutex> lk(g_mtx);
    if (GetAsyncKeyState(VK_F8) & 1) g_recenter = true;
    if (g_prevGameplay && !g_imgGameplay) { if (g_imgPanelHold) g_placePanel = true; else g_recenter = true; }
    const bool backToGame = !g_prevGameplay && g_imgGameplay;
    g_prevGameplay = g_imgGameplay;
    if (g_recenter.exchange(false)) { g_placePanel = false; PlaceQuadAt(hp, true); }
    else if (g_placePanel.exchange(false)) PlaceQuadAt(hp, false);
    if (backToGame && g_autoHeight) ResetRefHeightTo(hp.position.y);
}

bool InitBridge() {
    g_bridge = true; g_actionsOk = true;   // Q6: a legenda 3D vai ao app (SetSubtitle -> vrbridge::SendSub)
    if (!vrbridge::Start(BridgeState)) return false;
    g_active = true;
    Log("VR: modo ponte (CoC Standalone): pose e controles pelo app Android em 127.0.0.1:%d; olhos lado a lado %s; painel %.2f m a %.2f m", Q3_PORT,
        g_bridgeWide ? "na janela dos olhos 2WxH (BridgeWide=1)" : "espremidos no backbuffer (BridgeWide=0)", g_quadW, g_quadDist);
    return true;
}

// Qp-A: janela propria 2W x H com swapchain extra do D3D9: cada olho na largura cheia, sem espremer. O app mostra a maior janela
// visivel do Wine, que passa a ser esta. Sem a janela (falha ou [VR] BridgeWide=0), o caminho da Q3 (lado a lado no backbuffer do jogo).
HWND g_wideWnd = nullptr; IDirect3DSwapChain9* g_wideSc = nullptr; bool g_wideOff = false; unsigned g_wideFails = 0;
LRESULT CALLBACK WideProc(HWND h, UINT m, WPARAM w, LPARAM l) { return m == WM_MOUSEACTIVATE ? MA_NOACTIVATE : DefWindowProcA(h, m, w, l); }
void DropWide(const char* why) {
    if (g_wideSc) { g_wideSc->Release(); g_wideSc = nullptr; }
    if (g_wideWnd) { DestroyWindow(g_wideWnd); g_wideWnd = nullptr; }
    g_wideOff = true; Log("Ponte: janela dos olhos DESLIGADA (%s); olhos espremidos no backbuffer do jogo", why);
}
bool EnsureWide(IDirect3DDevice9* dev, const D3DSURFACE_DESC& sd) {
    if (g_wideSc) return true;
    if (g_wideOff || !g_bridgeWide) return false;
    g_wideOff = true;   // uma tentativa so
    const UINT w = sd.Width * 2, h = sd.Height;
    WNDCLASSA wc{}; wc.lpfnWndProc = WideProc; wc.hInstance = GetModuleHandleA(nullptr); wc.lpszClassName = "cocvr_olhos"; wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    RegisterClassA(&wc);
    D3DDEVICE_CREATION_PARAMETERS cp{}; dev->GetCreationParameters(&cp);
    const HWND fg = GetForegroundWindow();
    g_wideWnd = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "cocvr_olhos", "cocvr olhos", WS_POPUP, 0, 0, (int)w, (int)h, nullptr, nullptr, wc.hInstance, nullptr);
    if (!g_wideWnd) { Log("Ponte: CreateWindow da janela dos olhos falhou (%lu)", GetLastError()); return false; }
    ShowWindow(g_wideWnd, SW_SHOWNOACTIVATE);
    SetWindowPos(g_wideWnd, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);   // atras da janela do jogo: a tela 2D segue mostrando o jogo
    if (fg && GetForegroundWindow() != fg) { SetForegroundWindow(fg); Log("Ponte: janela dos olhos pegou o foco; devolvido ao jogo"); }
    D3DPRESENT_PARAMETERS pp{}; pp.BackBufferWidth = w; pp.BackBufferHeight = h; pp.BackBufferFormat = sd.Format; pp.BackBufferCount = 1;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = g_wideWnd; pp.Windowed = TRUE; pp.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;   // a trava de 36 fica no Present do jogo
    const HRESULT hr = dev->CreateAdditionalSwapChain(&pp, &g_wideSc);
    RECT rc{}; GetClientRect(g_wideWnd, &rc);
    if (FAILED(hr)) { g_wideSc = nullptr; Log("Ponte: CreateAdditionalSwapChain %ux%u falhou 0x%08lx", w, h, hr); DestroyWindow(g_wideWnd); g_wideWnd = nullptr; return false; }
    g_wideOff = false;
    Log("Ponte: janela dos olhos %ux%u (cliente %ldx%ld, fmt %d, janela do jogo %p): cada olho %ux%u sem espremer", w, h, rc.right, rc.bottom, (int)sd.Format, cp.hFocusWindow, sd.Width, sd.Height);
    return true;
}

// Present no modo ponte: estereo = os dois olhos (ja com gamma) lado a lado na janela dos olhos (ou espremidos no backbuffer); senao o quadro do jogo vira painel.
void BridgePresent(IDirect3DDevice9* dev, const FrameInfo& fi) {
    static unsigned frames = 0, stFrames = 0; static bool stripFail = false;
    IDirect3DSurface9* bb = nullptr;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return;
    D3DSURFACE_DESC sd; bb->GetDesc(&sd);
    IDirect3DSurface9* wb = nullptr;
    if (EnsureWide(dev, sd) && FAILED(g_wideSc->GetBackBuffer(0, D3DBACKBUFFER_TYPE_MONO, &wb))) wb = nullptr;
    IDirect3DSurface9* dst = wb ? wb : bb; D3DSURFACE_DESC dd; dst->GetDesc(&dd);
    Q3Frame f{}; f.magic = Q3_FRAME_MAGIC; f.seq = ++g_bridgeSeq;
    bool stereo = false;
    if (fi.stereo && g_eyeSurf[0] && g_eyeSurf[1]) {
        TakeShot(dev);
        const LONG hw = (LONG)dd.Width / 2;
        RECT l = {0, 0, hw, (LONG)dd.Height}, r = {hw, 0, 2 * hw, (LONG)dd.Height};
        HRESULT h0 = dev->StretchRect(g_eyeSurf[0], nullptr, dst, &l, D3DTEXF_LINEAR), h1 = SUCCEEDED(h0) ? dev->StretchRect(g_eyeSurf[1], nullptr, dst, &r, D3DTEXF_LINEAR) : h0;
        stereo = SUCCEEDED(h0) && SUCCEEDED(h1);
        if (!stereo) { static int n = 0; if (n++ < 5) Log("Ponte: StretchRect dos olhos falhou 0x%08lx 0x%08lx", h0, h1); }
    }
    if (wb && !stereo) {   // painel: o quadro do jogo esticado na janela dos olhos (o app ajusta o aspecto pelo quadSize)
        const HRESULT h = dev->StretchRect(bb, nullptr, wb, nullptr, D3DTEXF_LINEAR);
        if (FAILED(h)) { static int n = 0; if (n++ < 5) Log("Ponte: StretchRect do painel na janela dos olhos falhou 0x%08lx", h); }
    }
    if (stereo) {
        f.mode = Q3_MODE_STEREO; ++stFrames;
        for (int e = 0; e < 2; ++e) { const EyeView& ev = fi.eyes[e]; memcpy(f.eye[e], ev.p, 12); memcpy(f.eye[e] + 3, ev.q, 16); }
        f.tanH = fi.tanH; f.tanV = fi.tanV;
    }
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        if (!stereo) {
            f.mode = Q3_MODE_PANEL;
            f.quad[0] = g_quadPose.position.x; f.quad[1] = g_quadPose.position.y; f.quad[2] = g_quadPose.position.z;
            f.quad[3] = g_quadPose.orientation.x; f.quad[4] = g_quadPose.orientation.y; f.quad[5] = g_quadPose.orientation.z; f.quad[6] = g_quadPose.orientation.w;
            f.quadSize[0] = g_quadW; f.quadSize[1] = g_quadW * sd.Height / sd.Width;
        }
        g_imgGameplay = fi.gameplay; g_imgPanelHold = !stereo && fi.panelHold; g_imgStereo = stereo;
    }
    // Q4: painel que o app vai mostrar = o do cursor apontado (mesma pose e tamanho do Q3Frame)
    {
        panelray::Panel snap;
        if (!stereo) {
            snap.ok = true; snap.curved = false; memcpy(snap.p, f.quad, 12); memcpy(snap.q, f.quad + 3, 16);
            snap.w = f.quadSize[0]; snap.aspect = (float)sd.Width / sd.Height; snap.pw = (int)sd.Width; snap.ph = (int)sd.Height;
        }
        std::lock_guard<std::mutex> pl(g_poseMtx); g_panelSnap = snap;
    }
    f.vignette = stereo && fi.gameplay ? (float)g_vigTarget : 0.0f;
    vrbridge::SendFrame(f);
    if (!vrbridge::WriteStrip(dev, dst, dd.Width, dd.Height, f.seq) && !stripFail) { stripFail = true; Log("Ponte: ColorFill da faixa falhou"); }
    if (wb) {
        wb->Release();
        const HRESULT h = g_wideSc->Present(nullptr, nullptr, nullptr, nullptr, 0);
        if (FAILED(h)) { if (g_wideFails < 5) Log("Ponte: Present da janela dos olhos falhou 0x%08lx", h); if (++g_wideFails >= 30) DropWide("Present falhando"); }
        else g_wideFails = 0;
    }
    bb->Release();
    if (frames++ < 3 || (stereo && stFrames <= 3)) Log("Ponte: quadro %u %s | backbuffer %ux%u | destino %ux%u | tan H=%.3f V=%.3f | conectada=%d", f.seq, stereo ? "ESTEREO" : "painel", sd.Width, sd.Height, dd.Width, dd.Height, f.tanH, f.tanV, (int)vrbridge::Connected());
}
}  // namespace

bool Active() { return g_active; }
bool Bridge() { return g_bridge; }
int BridgePerfLevel() { return g_bridgePerf; }
void Haptic(int hand, float amp, float sec) {
    if (!g_actionsOk || hand < 0 || hand > 1 || !(amp > 0)) return;
    if (g_bridge) { vrbridge::SendHaptic(hand, amp > 1 ? 1.0f : amp, sec); return; }
    std::lock_guard<std::mutex> l(g_padMtx); g_buzz[hand] = {amp > 1 ? 1.0f : amp, sec};
}
bool GetPad(Pad* out) { if (!g_actionsOk) return false; std::lock_guard<std::mutex> l(g_padMtx); *out = g_pad; return true; }
void Recenter() { g_recenter = true; }
void SetVignette(float a) { g_vigTarget = a < 0 ? 0 : a > 1 ? 1 : a; }
bool SubtitleOk() { return g_subOn && !g_subFailed; }
void SetSubtitle(const char* who, const char* text, float alpha) {
    alpha = std::floor((alpha < 0 ? 0 : alpha > 1 ? 1 : alpha) * 10 + 0.5f) / 10;   // fade em 10 passos: a imagem e refeita a cada um
    if (g_bridge) {                                       // Q6: a imagem (so quando o texto muda) e a transparencia vao ao app, que desenha a camada
        static std::string cw, ct; static float ca = -1; static bool have = false; static unsigned serial = 0;
        if (!g_subOn || g_subFailed) return;
        if (who != cw || text != ct) { cw = who; ct = text; have = false; ca = -1; }
        if (alpha == ca && (have || alpha <= 0 || !*text)) return;
        std::vector<unsigned char> img;
        if (!have && alpha > 0 && *text) {
            if (!subsart::Render(who, text, 1.0f, img)) { g_subFailed = true; Log("Ponte: legenda 3D desligada (falha ao desenhar a imagem)"); return; }
            have = true;
        }
        Q3Sub h{Q3_SUB_MAGIC, ++serial, alpha, (uint32_t)img.size(), (uint32_t)subsart::kW, (uint32_t)subsart::kH, g_subDist, g_subPitch, g_subW, g_subFollow};
        if (!vrbridge::SendSub(h, img.data(), img.size())) { have = false; ca = -1; return; }   // sem conexao: tenta de novo no proximo pedido
        ca = alpha;
        static unsigned logs = 0; if (logs++ < 40) Log("Ponte: legenda 3D enviada [%s] \"%s\" alpha %.1f imagem %u bytes", who, text, alpha, h.bytes);
        return;
    }
    std::lock_guard<std::mutex> l(g_subMtx);
    if (g_subWho == who && g_subText == text && g_subAlpha == alpha) return;
    g_subWho = who; g_subText = text; g_subAlpha = alpha; ++g_subSerial;
}
bool GetHead(HeadPose* out) { std::lock_guard<std::mutex> l(g_poseMtx); *out = g_cur.head; return g_cur.head.valid; }
bool PanelPoint(int hand, float* u, float* v, int* pw, int* ph) {
    std::lock_guard<std::mutex> l(g_poseMtx);
    if (hand < 0 || hand > 1 || !g_cur.hand[hand].valid) return false;
    if (pw) *pw = g_panelSnap.pw; if (ph) *ph = g_panelSnap.ph;
    return panelray::Hit(g_panelSnap, g_cur.hand[hand].p, g_cur.hand[hand].aimQ, u, v);
}
bool GetStereo(Stereo* out) { std::lock_guard<std::mutex> l(g_poseMtx); *out = g_cur; return g_cur.head.valid; }
bool StereoTan(float* h, float* v) { std::lock_guard<std::mutex> l(g_poseMtx); *h = g_tanH; *v = g_tanV; return g_tanH > 0 && g_tanV > 0; }
float RefYaw() { return g_refYaw; }
void AddRefYaw(float rad) { g_refYaw = g_refYaw.load() + rad; }
void RefPos(float o[3]) { std::lock_guard<std::mutex> l(g_poseMtx); memcpy(o, g_refPos, sizeof g_refPos); }
void ShiftRefXZ(float dx, float dz) { std::lock_guard<std::mutex> l(g_poseMtx); g_refPos[0] += dx; g_refPos[2] += dz; }
void SetGammaRamp(const D3DGAMMARAMP* r) {
    if (!r) return;
    if (!g_haveRamp) Log("VR: rampa de gamma do jogo capturada (vermelho 0/64/128/192/255 -> %u %u %u %u %u)", r->red[0], r->red[64], r->red[128], r->red[192], r->red[255]);
    g_ramp = *r; g_haveRamp = true; g_rampDirty = true;
}

void DrawLampInPass(IDirect3DDevice9* dev, int eye) {
    if (!g_lampInPassCfg || eye < 0 || eye > 1 || !g_eyeLight[eye].model || !g_eyeLight[eye].on) return;
    DrawLampModel(dev, g_eyeLight[eye], true); g_lampInPass[eye] = true;
}
void SetEyeLight(int eye, const EyeLight* l) { if (eye < 0 || eye > 1) return; if (l) g_eyeLight[eye] = *l; else g_eyeLight[eye].on = false; }
bool GameDepthReady() { return g_gameDepth != nullptr; }
IDirect3DSurface9* GameDepthSurface() { return g_gameDepthSurf; }
// Troca o depth do jogo por uma textura INTZ do tamanho do backbuffer (sem MSAA). O jogo passa a ler/desenhar nela via GetDepthStencilSurface.
bool CreateGameDepth(IDirect3DDevice9* dev) {
    if (g_gameDepth) return true;
    IDirect3DSurface9* bb = nullptr; if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return false;
    D3DSURFACE_DESC sd; bb->GetDesc(&sd); bb->Release();
    if (sd.MultiSampleType != D3DMULTISAMPLE_NONE) { Log("Luz: depth INTZ nao instalado (backbuffer multisample %d)", (int)sd.MultiSampleType); return false; }
    HRESULT h = dev->CreateTexture(sd.Width, sd.Height, 1, D3DUSAGE_DEPTHSTENCIL, (D3DFORMAT)MAKEFOURCC('I', 'N', 'T', 'Z'), D3DPOOL_DEFAULT, &g_gameDepth, nullptr);
    if (FAILED(h)) { Log("Luz: CreateTexture INTZ %ux%u falhou 0x%08lx", sd.Width, sd.Height, h); g_gameDepth = nullptr; return false; }
    g_gameDepth->GetSurfaceLevel(0, &g_gameDepthSurf);
    h = dev->SetDepthStencilSurface(g_gameDepthSurf);
    if (FAILED(h)) { Log("Luz: SetDepthStencilSurface(INTZ) falhou 0x%08lx", h); g_gameDepthSurf->Release(); g_gameDepthSurf = nullptr; g_gameDepth->Release(); g_gameDepth = nullptr; return false; }
    Log("Luz: depth do jogo agora e INTZ %ux%u (tex %p)", sd.Width, sd.Height, g_gameDepth);
    return true;
}
// Antes de um Reset: solta o INTZ. true = havia um.
bool ReleaseGameDepth(IDirect3DDevice9* dev) {
    if (!g_gameDepth) return false;
    dev->SetDepthStencilSurface(nullptr);
    g_gameDepthSurf->Release(); g_gameDepthSurf = nullptr; g_gameDepth->Release(); g_gameDepth = nullptr;
    return true;
}

bool CaptureEye(IDirect3DDevice9* dev, int eye) {
    if (!g_active || g_captureFailed || eye < 0 || eye > 1) return false;
    IDirect3DSurface9* bb = nullptr;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return false;
    D3DSURFACE_DESC sd; bb->GetDesc(&sd);
    if (!EnsureEyeTargets(dev, sd)) { bb->Release(); if (!g_eyeTex[0] || g_eyeW != sd.Width) { Log("VR: captura por olho desligada (backbuffer %ux%u)", sd.Width, sd.Height); g_captureFailed = true; } return false; }
    if (g_depthProbe && !g_probed) { g_probed = true; lightprobe::Run(dev); }
    bool ok;
    if (g_gammaOn && g_haveRamp) ok = SUCCEEDED(dev->StretchRect(bb, nullptr, g_resolveSurf, nullptr, D3DTEXF_NONE)) && GammaPass(dev, g_eyeSurf[eye], eye);
    else ok = SUCCEEDED(dev->StretchRect(bb, nullptr, g_eyeSurf[eye], nullptr, D3DTEXF_NONE));
    bb->Release();
    static int logged = 0; if (!ok && logged++ < 5) Log("VR: CaptureEye(%d) falhou", eye);
    return ok;
}

void FillOn12Args(D3D9ON12_ARGS* a) {
    a->Enable9On12 = TRUE; a->pD3D12Device = g_dev.Get(); a->ppD3D12Queues[0] = g_q.Get(); a->NumQueues = 1; a->NodeMask = 0;
}

bool Init(const char* ini) {
    g_quadW = (float)GetPrivateProfileIntA("VR", "ScreenWidthCm", 320, ini) / 100.0f;
    g_quadDist = (float)GetPrivateProfileIntA("VR", "ScreenDistCm", 200, ini) / 100.0f;
    g_subOn = (int)GetPrivateProfileIntA("Subtitles", "Enable", 1, ini);
    g_subDist = (float)GetPrivateProfileIntA("Subtitles", "DistanceCm", 120, ini) / 100.0f;
    g_subPitch = (float)(int)GetPrivateProfileIntA("Subtitles", "PitchDeg", 20, ini);
    g_subW = (float)GetPrivateProfileIntA("Subtitles", "WidthCm", 90, ini) / 100.0f;
    g_subFollow = (float)GetPrivateProfileIntA("Subtitles", "FollowDeg", 30, ini);
    g_stageState = (int)GetPrivateProfileIntA("VR", "StageState", 0, ini);
    g_refresh = (int)GetPrivateProfileIntA("VR", "RefreshRate", 0, ini);
    g_gammaOn = (int)GetPrivateProfileIntA("VR", "EyeGamma", 1, ini);
    g_curved = (int)GetPrivateProfileIntA("VR", "PanelCurved", 1, ini);
    g_autoHeight = (int)GetPrivateProfileIntA("VR", "AutoHeightReset", 1, ini);
    g_darkOn = (int)GetPrivateProfileIntA("Light", "Darken", 1, ini);
    g_darkExp = (float)GetPrivateProfileIntA("Light", "DarkStrength", 150, ini) / 100.0f;      // expoente - 1
    g_darkKnee = (float)GetPrivateProfileIntA("Light", "DarkKnee", 40, ini) / 100.0f; if (g_darkKnee < 0.05f) g_darkKnee = 0.05f;
    g_darkKey = (int)GetPrivateProfileIntA("Light", "DarkKey", VK_F12, ini);
    g_depthProbe = GetPrivateProfileIntA("Light", "DepthProbe", 1, ini) != 0;
    g_shotKey = (int)GetPrivateProfileIntA("VR", "ShotKey", VK_F9, ini);
    { char b[32]; GetPrivateProfileStringA("VR", "ShotButton", "RStick", b, sizeof b, ini); static const char* nm[BtnCount] = {"A", "B", "X", "Y", "Menu", "LStick", "RStick", "LTrig", "RTrig", "LGrip", "RGrip"};
      g_shotBtn = -1; for (int i = 0; i < BtnCount; ++i) if (!_stricmp(b, nm[i])) g_shotBtn = i; }
    g_lampBias = (float)GetPrivateProfileIntA("Light", "LampBiasCm", 1, ini); g_lampInPassCfg = (int)GetPrivateProfileIntA("Light", "LampInPass", 1, ini);
    g_lampLenCm = (float)GetPrivateProfileIntA("Light", "LampLenCm", 16, ini);
    g_lampDepth = (int)GetPrivateProfileIntA("Light", "LampDepth", 1, ini);
    g_depthViewKey = (int)GetPrivateProfileIntA("Light", "DepthViewKey", VK_F11, ini);
    g_beamTint[0] = GetPrivateProfileIntA("Light", "BeamR", 100, ini) / 100.0f; g_beamTint[1] = GetPrivateProfileIntA("Light", "BeamG", 93, ini) / 100.0f; g_beamTint[2] = GetPrivateProfileIntA("Light", "BeamB", 52, ini) / 100.0f;
    g_beamModel = (int)GetPrivateProfileIntA("Light", "BeamModel", 1, ini); g_beamModelKey = (int)GetPrivateProfileIntA("Light", "BeamModelKey", VK_F4, ini);
    g_beamVolOn = (int)GetPrivateProfileIntA("Light", "BeamVolOn", 1, ini); g_beamVolKey = (int)GetPrivateProfileIntA("Light", "BeamVolKey", VK_F10, ini);
    g_lightIni = ini; ReadLight3(ini);
    g_beamGain = GetPrivateProfileIntA("Light", "BeamGain", 75, ini) / 100.0f; g_beamFloor = GetPrivateProfileIntA("Light", "BeamFloor", 1, ini) / 100.0f; g_beamLift = GetPrivateProfileIntA("Light", "BeamLift", 25, ini) / 100.0f; g_beamSat = GetPrivateProfileIntA("Light", "BeamSat", 140, ini) / 100.0f;
    g_dumpDir = ini; g_dumpDir = g_dumpDir.substr(0, g_dumpDir.find_last_of("\\/") + 1);
    g_bridgeWide = (int)GetPrivateProfileIntA("VR", "BridgeWide", 1, ini);   // Qp-A: so vale no modo ponte
    { char b[16]; GetPrivateProfileStringA("VR", "Backend", "OpenXR", b, sizeof b, ini); if (!_stricmp(b, "Bridge")) return InitBridge(); }   // Q3: Quest sem PC

    uint32_t ne = 0; if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, 0, &ne, nullptr))) { Log("VR: sem runtime OpenXR 32-bit; jogo segue plano"); return false; }
    std::vector<XrExtensionProperties> ex(ne, {XR_TYPE_EXTENSION_PROPERTIES}); xrEnumerateInstanceExtensionProperties(nullptr, ne, &ne, ex.data());
    bool d12 = false, rate = false;
    for (auto& e : ex) {
        if (!strcmp(e.extensionName, XR_KHR_D3D12_ENABLE_EXTENSION_NAME)) d12 = true; if (!strcmp(e.extensionName, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME)) rate = true;
        if (!strcmp(e.extensionName, XR_KHR_COMPOSITION_LAYER_CYLINDER_EXTENSION_NAME)) g_cylExt = true;
    }
    if (!d12) { Log("VR: runtime sem XR_KHR_D3D12_enable"); return false; }
    std::vector<const char*> en = {XR_KHR_D3D12_ENABLE_EXTENSION_NAME}; if (rate) en.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    if (g_cylExt) en.push_back(XR_KHR_COMPOSITION_LAYER_CYLINDER_EXTENSION_NAME);
    XrInstanceCreateInfo ici{XR_TYPE_INSTANCE_CREATE_INFO}; strcpy(ici.applicationInfo.applicationName, "cocvr"); ici.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    ici.enabledExtensionCount = (uint32_t)en.size(); ici.enabledExtensionNames = en.data();
    if (!Ok(xrCreateInstance(&ici, &g_inst), "xrCreateInstance")) return false;
    XrInstanceProperties ip{XR_TYPE_INSTANCE_PROPERTIES}; xrGetInstanceProperties(g_inst, &ip); Log("VR: runtime %s", ip.runtimeName);
    XrSystemGetInfo sgi{XR_TYPE_SYSTEM_GET_INFO}; sgi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    if (!Ok(xrGetSystem(g_inst, &sgi, &g_sys), "xrGetSystem (headset conectado?)")) return false;
    xrGetInstanceProcAddr(g_inst, "xrGetD3D12GraphicsRequirementsKHR", (PFN_xrVoidFunction*)&pGetReq);
    if (rate) { xrGetInstanceProcAddr(g_inst, "xrEnumerateDisplayRefreshRatesFB", (PFN_xrVoidFunction*)&pEnumRates); xrGetInstanceProcAddr(g_inst, "xrRequestDisplayRefreshRateFB", (PFN_xrVoidFunction*)&pReqRate); }
    XrGraphicsRequirementsD3D12KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR};
    if (!pGetReq || !Ok(pGetReq(g_inst, g_sys, &req), "xrGetD3D12GraphicsRequirementsKHR")) return false;

    ComPtr<IDXGIFactory4> fac; ComPtr<IDXGIAdapter1> ad;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&fac))) || FAILED(fac->EnumAdapterByLuid(req.adapterLuid, IID_PPV_ARGS(&ad)))) { Log("VR: adaptador do runtime nao encontrado"); return false; }
    DXGI_ADAPTER_DESC1 dd; ad->GetDesc1(&dd); Log("VR: adaptador %ls | D3D12 minimo FL 0x%x", dd.Description, (unsigned)req.minFeatureLevel);
    HRESULT hr = D3D12CreateDevice(ad.Get(), req.minFeatureLevel, IID_PPV_ARGS(&g_dev));
    if (FAILED(hr)) { Log("VR: D3D12CreateDevice 0x%08lx", hr); return false; }
    D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    if (FAILED(g_dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&g_q))) || FAILED(g_dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&g_alloc))) ||
        FAILED(g_dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_alloc.Get(), nullptr, IID_PPV_ARGS(&g_cl))) || FAILED(g_dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&g_fence)))) { Log("VR: falha criando fila/lista/fence D3D12"); return false; }
    g_cl->Close(); g_fev = CreateEventA(nullptr, FALSE, FALSE, nullptr);

    XrGraphicsBindingD3D12KHR gb{XR_TYPE_GRAPHICS_BINDING_D3D12_KHR}; gb.device = g_dev.Get(); gb.queue = g_q.Get();
    XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO}; sci.next = &gb; sci.systemId = g_sys;
    if (!Ok(xrCreateSession(g_inst, &sci, &g_sess), "xrCreateSession")) return false;
    XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO}; rs.poseInReferenceSpace.orientation.w = 1;
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; if (!Ok(xrCreateReferenceSpace(g_sess, &rs, &g_local), "space LOCAL")) return false;
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW; if (!Ok(xrCreateReferenceSpace(g_sess, &rs, &g_view), "space VIEW")) return false;

    g_actionsOk = InitActions();
    if (!g_actionsOk) Log("VR: sem acoes OpenXR: controles Touch desligados");
    g_run = true; g_active = true; g_thread = std::thread(XrLoop); g_thread.detach();
    Log("VR: inicializado (tela virtual %.2f m a %.2f m, StageState=%d, RefreshRate=%d, EyeGamma=%d, painel %s)", g_quadW, g_quadDist, g_stageState, g_refresh, g_gammaOn,
        g_cylExt && g_curved ? "CURVO" : g_cylExt ? "plano (PanelCurved=0)" : "plano (runtime sem XR_KHR_composition_layer_cylinder)");
    return true;
}

void OnPresent(IDirect3DDevice9* dev, const FrameInfo& fi) {
    static IDirect3DTexture9* stage = nullptr; static IDirect3DSurface9* stageSurf = nullptr; static IDirect3DDevice9On12* on12 = nullptr;
    static bool failed = false; static unsigned frame = 0, stFrames = 0;
    if (!g_active || failed || (!g_bridge && !g_sessRunning)) return;
    LARGE_INTEGER t0, t1, fq; QueryPerformanceCounter(&t0); QueryPerformanceFrequency(&fq);
    if (!g_bridge && !on12) { if (FAILED(dev->QueryInterface(__uuidof(IDirect3DDevice9On12), (void**)&on12))) { Log("VR: device sem D3D9On12"); failed = true; return; } }

    static bool darkDown = false;      // F12: liga/desliga o escurecimento (uma leitura por frame, nao por olho)
    if (g_darkKey) { const bool k = (GetAsyncKeyState(g_darkKey) & 0x8000) != 0; if (k && !darkDown) { g_darkRt = !g_darkRt; Log("Luz: escurecimento %s (F12)", g_darkRt ? "LIGADO" : "desligado"); } darkDown = k; }

    albedo::PollKeys(); shadow::PollKeys();               // fase 8d-1: vista do buffer de cor da textura
    static bool bmDown = false;       // fase 8d-2: feixe aprovado <-> luz nova
    if (g_beamVolKey) { static bool bvDown = false; const bool k = (GetAsyncKeyState(g_beamVolKey) & 0x8000) != 0; if (k && !bvDown) { g_beamVolOn = !g_beamVolOn; ReadLight3(g_lightIni.c_str()); Log("Luz: facho no ar %s (BeamVol=%.2f, %d amostras, BeamFalloff=%.2f)", g_beamVolOn ? "ligado" : "desligado", g_beamVol, g_beamVolSteps, g_beamFall); } bvDown = k; }
    if (g_beamModelKey) { const bool k = (GetAsyncKeyState(g_beamModelKey) & 0x8000) != 0; if (k && !bmDown) { g_beamModel = !g_beamModel; ReadLight3(g_lightIni.c_str()); Log("Luz: BeamModel=%d (%s) | relido do ini: BeamLight=%.2f BeamObj=%.2f NormalPx=%d", g_beamModel, g_beamModel ? "luz nova sobre a cor da textura" : "feixe aprovado da 8c", g_beamLight, g_beamObj, g_normalPx); } bmDown = k; }
    static bool dvDown = false;       // F11: mostra a profundidade lida em cinza (diagnostico da 8b)
    if (g_depthViewKey) { const bool k = (GetAsyncKeyState(g_depthViewKey) & 0x8000) != 0; if (k && !dvDown) { g_depthView = !g_depthView; Log("Luz: vista de profundidade %s", g_depthView ? (g_gameDepth ? "LIGADA" : "LIGADA (mas o jogo nao tem depth INTZ)") : "desligada"); } dvDown = k; }

    bool good = false; HRESULT h;
    if (g_bridge) { BridgePresent(dev, fi); good = true; }
    else if (fi.stereo && g_eyeTex[0] && g_eyeTex[1]) {
        // diagnostico: no 300o frame estereo e a cada F9, grava os dois olhos e mede a diferenca entre eles
        TakeShot(dev);
        if (stFrames == 300) {
            static int n = 0; std::vector<unsigned char> a, b; char p0[300], p1[300];
            snprintf(p0, sizeof p0, "%scocvr_olho%d_esq.bmp", g_dumpDir.c_str(), n); snprintf(p1, sizeof p1, "%scocvr_olho%d_dir.bmp", g_dumpDir.c_str(), n); ++n;
            if (DumpEye(dev, 0, p0, a) && DumpEye(dev, 1, p1, b) && a.size() == b.size()) {
                double sum = 0; size_t diff = 0; for (size_t i = 0; i < a.size(); ++i) { int d = abs((int)a[i] - (int)b[i]); sum += d; if (d > 8) ++diff; }
                Log("VR: olhos gravados (%s): diferenca media %.2f/255, %.1f%% dos canais diferem > 8", p0, sum / a.size(), 100.0 * diff / a.size());
            } else Log("VR: falha gravando os olhos");
        }
        // estereo: as duas texturas dos olhos (ja com gamma) vao lado a lado no swapchain estereo
        ComPtr<ID3D12Resource> res[2];
        for (int e = 0; e < 2; ++e) {
            h = on12->UnwrapUnderlyingResource(g_eyeTex[e], g_q.Get(), IID_PPV_ARGS(&res[e]));
            if (FAILED(h)) { Log("VR: UnwrapUnderlyingResource (olho %d) 0x%08lx", e, h); if (e) { ID3D12Fence* f0[1] = {g_fence.Get()}; UINT64 v0[1] = {g_fv}; on12->ReturnUnderlyingResource(g_eyeTex[0], 1, v0, f0); } failed = true; return; }
        }
        D3D12_RESOURCE_DESC rd = res[0]->GetDesc();
        {
            std::lock_guard<std::mutex> lk(g_mtx);
            ID3D12Resource* src[2] = {res[0].Get(), res[1].Get()}; UINT x[2] = {0, (UINT)rd.Width};
            if (EnsureSwapchain(g_st, rd, (uint32_t)rd.Width * 2, rd.Height, "estereo") && CopyToSwapchain(g_st, src, x, 2, false)) {
                g_stereoReady = true; good = true; g_imgStereo = true; g_imgGameplay = fi.gameplay; g_imgPanelHold = false; g_imgPose = fi.pose; g_imgFov = fi.fovV;
                memcpy(g_imgEyes, fi.eyes, sizeof g_imgEyes); g_imgTanH = fi.tanH; g_imgTanV = fi.tanV;
            }
        }
        ID3D12Fence* fences[1] = {g_fence.Get()}; UINT64 vals[1] = {g_fv};
        for (int e = 0; e < 2; ++e) { h = on12->ReturnUnderlyingResource(g_eyeTex[e], 1, vals, fences); if (FAILED(h)) { Log("VR: ReturnUnderlyingResource (olho %d) 0x%08lx", e, h); failed = true; return; } }
        if (stFrames++ < 3) Log("VR: frame estereo %u copiado=%d (olho %llux%u, tan H=%.3f V=%.3f)", stFrames, (int)good, (unsigned long long)rd.Width, rd.Height, fi.tanH, fi.tanV);
    } else {
        IDirect3DSurface9* bb = nullptr;
        if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return;
        D3DSURFACE_DESC sd; bb->GetDesc(&sd);
        if (!stage) {
            h = dev->CreateTexture(sd.Width, sd.Height, 1, D3DUSAGE_RENDERTARGET, sd.Format, D3DPOOL_DEFAULT, &stage, nullptr);
            if (FAILED(h)) { Log("VR: CreateTexture do estagio falhou 0x%08lx (%ux%u fmt %d)", h, sd.Width, sd.Height, (int)sd.Format); failed = true; bb->Release(); return; }
            stage->GetSurfaceLevel(0, &stageSurf);
            Log("VR: estagio D3D9 %ux%u fmt %d (backbuffer multisample=%d)", sd.Width, sd.Height, (int)sd.Format, (int)sd.MultiSampleType);
        }
        h = dev->StretchRect(bb, nullptr, stageSurf, nullptr, D3DTEXF_NONE); bb->Release();
        if (FAILED(h)) { if (frame++ < 3) Log("VR: StretchRect 0x%08lx", h); return; }
        ComPtr<ID3D12Resource> res;
        h = on12->UnwrapUnderlyingResource(stage, g_q.Get(), IID_PPV_ARGS(&res));
        if (FAILED(h)) { Log("VR: UnwrapUnderlyingResource 0x%08lx", h); failed = true; return; }
        D3D12_RESOURCE_DESC rd = res->GetDesc();
        {
            std::lock_guard<std::mutex> lk(g_mtx);
            ID3D12Resource* src[1] = {res.Get()}; UINT x[1] = {0};
            if (EnsureSwapchain(g_mono, rd, (uint32_t)rd.Width, rd.Height, "mono") && CopyToSwapchain(g_mono, src, x, 1, true)) {
                g_imageReady = true; good = true; g_imgStereo = false; g_imgGameplay = fi.gameplay; g_imgPanelHold = fi.panelHold; g_imgPose = fi.pose; g_imgFov = fi.fovV;
                g_imgTanH = fi.tanH > 0 ? fi.tanH : 1.7778f * std::tan(fi.fovV * 0.5f / 57.29578f); g_imgTanV = fi.tanV > 0 ? fi.tanV : std::tan(fi.fovV * 0.5f / 57.29578f);
            }
        }
        ID3D12Fence* fences[1] = {g_fence.Get()}; UINT64 vals[1] = {g_fv};
        h = on12->ReturnUnderlyingResource(stage, 1, vals, fences);
        if (FAILED(h)) { Log("VR: ReturnUnderlyingResource 0x%08lx", h); failed = true; return; }
        if (frame < 3 || (!good && frame < 20)) Log("VR: frame %u copiado=%d", frame, (int)good);
    }
    ++frame;
    QueryPerformanceCounter(&t1); g_msSum += (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / fq.QuadPart; ++g_msN;
    DWORD now = GetTickCount();
    if (now - g_lastStat > 5000) { if (g_lastStat) Log("VR: custo medio da ponte %.2f ms/frame (%u frames, %u estereo no total)", g_msSum / g_msN, g_msN, stFrames); g_msSum = 0; g_msN = 0; g_lastStat = now; }
}
}  // namespace vr
