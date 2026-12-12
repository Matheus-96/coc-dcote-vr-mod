#include "vr.h"
#include "panelray.h"
#include "gamma_ps.h"
#include "lightprobe.h"
#include <d3d12.h>
#include <dxgi1_4.h>
#include <wrl/client.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#include <string>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstring>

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
float g_quadW = 3.2f, g_quadDist = 2.0f; int g_stageState = 0; int g_refresh = 0; int g_gammaOn = 1;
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

// pose da cabeca (yaw apenas) -> tela virtual a g_quadDist metros a frente; tambem fixa yaw e posicao de referencia
// setRef = false: so move a tela/painel para a frente da cabeca (yaw/posicao de referencia do jogo ficam como estavam)
void PlaceQuad(XrTime t, bool setRef) {
    XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
    if (XR_FAILED(xrLocateSpace(g_view, g_local, t, &loc))) return;
    if (!(loc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) || !(loc.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) return;
    XrQuaternionf q = loc.pose.orientation;
    float fx = -2 * (q.x * q.z + q.w * q.y), fz = -(1 - 2 * (q.x * q.x + q.y * q.y));   // R * (0,0,-1)
    float n = std::sqrt(fx * fx + fz * fz); if (n < 1e-4f) return; fx /= n; fz /= n;
    float th = std::atan2(-fx, -fz);
    g_quadPose.orientation = {0, std::sin(th / 2), 0, std::cos(th / 2)};
    g_quadPose.position = {loc.pose.position.x + fx * g_quadDist, loc.pose.position.y, loc.pose.position.z + fz * g_quadDist};
    g_cylPose.orientation = g_quadPose.orientation; g_cylPose.position = loc.pose.position;
    if (setRef) { std::lock_guard<std::mutex> pl(g_poseMtx); g_refPos[0] = loc.pose.position.x; g_refPos[1] = loc.pose.position.y; g_refPos[2] = loc.pose.position.z; }
    if (setRef) g_refYaw = th;
    g_placed = true; Log("VR: tela virtual posicionada (%.2f %.2f %.2f) yaw=%.1f graus%s", g_quadPose.position.x, g_quadPose.position.y, g_quadPose.position.z, th * 57.2958f, setRef ? " (recentrado)" : " (so o painel)");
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
        const XrCompositionLayerBaseHeader* layers[2]; uint32_t nl = 0; panelray::Panel snap;
        {
            std::lock_guard<std::mutex> lk(g_mtx);
            if (GetAsyncKeyState(VK_F8) & 1) g_recenter = true;
            // saiu do gameplay: painel a frente da cabeca. Menu principal/loading recentram tudo; pausa/inventario/cutscene
            // (camera do jogador viva) so movem o painel, senao o mundo giraria ao fechar o painel.
            if (g_prevGameplay && !g_imgGameplay) { if (g_imgPanelHold) g_placePanel = true; else g_recenter = true; }
            g_prevGameplay = g_imgGameplay;
            if (g_recenter.exchange(false)) { g_placePanel = false; PlaceQuad(fs.predictedDisplayTime, true); }
            else if (g_placePanel.exchange(false)) PlaceQuad(fs.predictedDisplayTime, false);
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
            if (nl == 1 && g_imgGameplay && g_vigCur > 0.02f && !g_vigFailed) {
                if (!g_vigReady) { g_vigReady = InitVignette(); g_vigFailed = !g_vigReady; if (g_vigFailed) Log("VR: vinheta desligada (falha ao criar)"); }
                if (g_vigReady) {
                    float sc = 1.0f + (1.0f - g_vigCur) * 2.2f;      // 1 = vinheta maxima; ~3 = anel fora do campo de visao
                    vig.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT; vig.space = g_view; vig.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                    vig.subImage.swapchain = g_vig.h; vig.subImage.imageRect = {{0, 0}, {kVigN, kVigN}};
                    vig.pose.orientation = {0, 0, 0, 1}; vig.pose.position = {0, 0, -1.0f}; vig.size = {2 * kVigHalf * sc, 2 * kVigHalf * sc};
                    layers[nl++] = (XrCompositionLayerBaseHeader*)&vig;
                }
            }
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

bool GammaPass(IDirect3DDevice9* dev, IDirect3DSurface9* dst) {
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
    dev->SetVertexShader(nullptr); dev->SetPixelShader(g_ps); dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
    dev->SetTexture(0, g_resolve); dev->SetTexture(1, g_lut);
    { const float c0[4] = {g_darkOn && g_darkRt ? g_darkExp : 0.0f, 1.0f / g_darkKnee, 0, 0}; dev->SetPixelShaderConstantF(0, c0, 1); }
    for (DWORD s = 0; s < 2; ++s) {
        dev->SetSamplerState(s, D3DSAMP_MINFILTER, D3DTEXF_POINT); dev->SetSamplerState(s, D3DSAMP_MAGFILTER, s ? D3DTEXF_LINEAR : D3DTEXF_POINT);
        dev->SetSamplerState(s, D3DSAMP_MIPFILTER, D3DTEXF_NONE); dev->SetSamplerState(s, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        dev->SetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP); dev->SetSamplerState(s, D3DSAMP_SRGBTEXTURE, 0);
    }
    const DWORD rs[][2] = {{D3DRS_ZENABLE, 0}, {D3DRS_ZWRITEENABLE, 0}, {D3DRS_ALPHABLENDENABLE, 0}, {D3DRS_ALPHATESTENABLE, 0}, {D3DRS_CULLMODE, D3DCULL_NONE},
                           {D3DRS_STENCILENABLE, 0}, {D3DRS_SCISSORTESTENABLE, 0}, {D3DRS_FOGENABLE, 0}, {D3DRS_SRGBWRITEENABLE, 0},
                           {D3DRS_COLORWRITEENABLE, 0xf}, {D3DRS_FILLMODE, D3DFILL_SOLID}, {D3DRS_CLIPPLANEENABLE, 0}};
    for (auto& r : rs) dev->SetRenderState((D3DRENDERSTATETYPE)r[0], r[1]);
    float W = (float)g_eyeW - 0.5f, H = (float)g_eyeH - 0.5f;
    struct V { float x, y, z, w, u, v; } q[4] = {{-0.5f, -0.5f, 0, 1, 0, 0}, {W, -0.5f, 0, 1, 1, 0}, {-0.5f, H, 0, 1, 0, 1}, {W, H, 0, 1, 1, 1}};
    bool ok = SUCCEEDED(dev->BeginScene());
    if (ok) { ok = SUCCEEDED(dev->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, q, sizeof(V))); dev->EndScene(); }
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
std::string g_dumpDir;

}  // namespace

bool Active() { return g_active; }
void Haptic(int hand, float amp, float sec) {
    if (!g_actionsOk || hand < 0 || hand > 1 || !(amp > 0)) return;
    std::lock_guard<std::mutex> l(g_padMtx); g_buzz[hand] = {amp > 1 ? 1.0f : amp, sec};
}
bool GetPad(Pad* out) { if (!g_actionsOk) return false; std::lock_guard<std::mutex> l(g_padMtx); *out = g_pad; return true; }
void Recenter() { g_recenter = true; }
void SetVignette(float a) { g_vigTarget = a < 0 ? 0 : a > 1 ? 1 : a; }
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
void RefPos(float o[3]) { std::lock_guard<std::mutex> l(g_poseMtx); memcpy(o, g_refPos, sizeof g_refPos); }
void SetGammaRamp(const D3DGAMMARAMP* r) {
    if (!r) return;
    if (!g_haveRamp) Log("VR: rampa de gamma do jogo capturada (vermelho 0/64/128/192/255 -> %u %u %u %u %u)", r->red[0], r->red[64], r->red[128], r->red[192], r->red[255]);
    g_ramp = *r; g_haveRamp = true; g_rampDirty = true;
}

bool CaptureEye(IDirect3DDevice9* dev, int eye) {
    if (!g_active || g_captureFailed || eye < 0 || eye > 1) return false;
    IDirect3DSurface9* bb = nullptr;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return false;
    D3DSURFACE_DESC sd; bb->GetDesc(&sd);
    if (!EnsureEyeTargets(dev, sd)) { bb->Release(); if (!g_eyeTex[0] || g_eyeW != sd.Width) { Log("VR: captura por olho desligada (backbuffer %ux%u)", sd.Width, sd.Height); g_captureFailed = true; } return false; }
    if (g_depthProbe && !g_probed) { g_probed = true; lightprobe::Run(dev); }
    bool ok;
    if (g_gammaOn && g_haveRamp) ok = SUCCEEDED(dev->StretchRect(bb, nullptr, g_resolveSurf, nullptr, D3DTEXF_NONE)) && GammaPass(dev, g_eyeSurf[eye]);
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
    g_stageState = (int)GetPrivateProfileIntA("VR", "StageState", 0, ini);
    g_refresh = (int)GetPrivateProfileIntA("VR", "RefreshRate", 0, ini);
    g_gammaOn = (int)GetPrivateProfileIntA("VR", "EyeGamma", 1, ini);
    g_curved = (int)GetPrivateProfileIntA("VR", "PanelCurved", 1, ini);
    g_darkOn = (int)GetPrivateProfileIntA("Light", "Darken", 1, ini);
    g_darkExp = (float)GetPrivateProfileIntA("Light", "DarkStrength", 150, ini) / 100.0f;      // expoente - 1
    g_darkKnee = (float)GetPrivateProfileIntA("Light", "DarkKnee", 40, ini) / 100.0f; if (g_darkKnee < 0.05f) g_darkKnee = 0.05f;
    g_darkKey = (int)GetPrivateProfileIntA("Light", "DarkKey", VK_F12, ini);
    g_depthProbe = GetPrivateProfileIntA("Light", "DepthProbe", 1, ini) != 0;
    g_dumpDir = ini; g_dumpDir = g_dumpDir.substr(0, g_dumpDir.find_last_of("\\/") + 1);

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
    if (!g_active || failed || !g_sessRunning) return;
    LARGE_INTEGER t0, t1, fq; QueryPerformanceCounter(&t0); QueryPerformanceFrequency(&fq);
    if (!on12) { if (FAILED(dev->QueryInterface(__uuidof(IDirect3DDevice9On12), (void**)&on12))) { Log("VR: device sem D3D9On12"); failed = true; return; } }

    static bool darkDown = false;      // F12: liga/desliga o escurecimento (uma leitura por frame, nao por olho)
    if (g_darkKey) { const bool k = (GetAsyncKeyState(g_darkKey) & 0x8000) != 0; if (k && !darkDown) { g_darkRt = !g_darkRt; Log("Luz: escurecimento %s (F12)", g_darkRt ? "LIGADO" : "desligado"); } darkDown = k; }

    bool good = false; HRESULT h;
    if (fi.stereo && g_eyeTex[0] && g_eyeTex[1]) {
        // diagnostico: no 300o frame estereo e a cada F9, grava os dois olhos e mede a diferenca entre eles
        if (stFrames == 300 || (GetAsyncKeyState(VK_F9) & 1)) {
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
