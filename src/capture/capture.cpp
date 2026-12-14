// cocvr-capture - fase 9b: captura de botoes para a GUI. 32-bit, OpenXR + D3D11, sem desenhar nada (0 camadas; o headset fica preto).
// Uso: cocvr-capture.exe [segundos=30]. Sai com qualquer byte no stdin, stdin fechado ou fim do prazo.
// stdout, uma linha por evento: "STATE <n>" | "READY" (sessao com foco) | "<Botao> down|up" | "END" | "ERR <texto>".
#include <windows.h>
#include <d3d11.h>
#include <dxgi.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <vector>

static void Say(const char* fmt, ...) { va_list ap; va_start(ap, fmt); vprintf(fmt, ap); va_end(ap); printf("\n"); fflush(stdout); }
#define XR_CHECK(call) do { XrResult r_ = (call); if (XR_FAILED(r_)) { Say("ERR %s (%d)", #call, (int)r_); return 2; } } while (0)

// mesmos nomes e caminhos de src/cocvr/vr.cpp (sem o Menu), mais o analogico direito na vertical
static const int kClicks = 10;
static const char* kName[kClicks] = {"A", "B", "X", "Y", "LStick", "RStick", "LTrig", "RTrig", "LGrip", "RGrip"};
static const char* kPath[kClicks] = {"/user/hand/right/input/a/click", "/user/hand/right/input/b/click", "/user/hand/left/input/x/click", "/user/hand/left/input/y/click",
    "/user/hand/left/input/thumbstick/click", "/user/hand/right/input/thumbstick/click",
    "/user/hand/left/input/trigger/value", "/user/hand/right/input/trigger/value", "/user/hand/left/input/squeeze/value", "/user/hand/right/input/squeeze/value"};

static bool StopAsked() {
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    if (GetFileType(in) != FILE_TYPE_PIPE) return false;
    DWORD n = 0;
    return !PeekNamedPipe(in, nullptr, 0, nullptr, &n, nullptr) || n > 0;
}

int main(int argc, char** argv) {
    const int seconds = argc > 1 ? atoi(argv[1]) : 30;
    const char* ext[] = {XR_KHR_D3D11_ENABLE_EXTENSION_NAME};
    XrInstanceCreateInfo ici{XR_TYPE_INSTANCE_CREATE_INFO};
    strcpy(ici.applicationInfo.applicationName, "cocvr-capture"); ici.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    ici.enabledExtensionCount = 1; ici.enabledExtensionNames = ext;
    XrInstance inst; XR_CHECK(xrCreateInstance(&ici, &inst));
    XrSystemGetInfo sgi{XR_TYPE_SYSTEM_GET_INFO}; sgi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId sys; XR_CHECK(xrGetSystem(inst, &sgi, &sys));

    PFN_xrGetD3D11GraphicsRequirementsKHR getReq = nullptr;
    XR_CHECK(xrGetInstanceProcAddr(inst, "xrGetD3D11GraphicsRequirementsKHR", (PFN_xrVoidFunction*)&getReq));
    XrGraphicsRequirementsD3D11KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR}; XR_CHECK(getReq(inst, sys, &req));
    IDXGIFactory1* fac = nullptr; if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&fac))) { Say("ERR CreateDXGIFactory1"); return 2; }
    IDXGIAdapter1* ad = nullptr;
    for (UINT i = 0; fac->EnumAdapters1(i, &ad) == S_OK; ++i) {
        DXGI_ADAPTER_DESC1 d; ad->GetDesc1(&d);
        if (d.AdapterLuid.LowPart == req.adapterLuid.LowPart && d.AdapterLuid.HighPart == req.adapterLuid.HighPart) break;
        ad->Release(); ad = nullptr;
    }
    ID3D11Device* dev = nullptr; D3D_FEATURE_LEVEL fl = req.minFeatureLevel;
    if (!ad || FAILED(D3D11CreateDevice(ad, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &dev, nullptr, nullptr))) { Say("ERR D3D11CreateDevice"); return 2; }
    XrGraphicsBindingD3D11KHR gb{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR}; gb.device = dev;
    XrSessionCreateInfo sci{XR_TYPE_SESSION_CREATE_INFO}; sci.next = &gb; sci.systemId = sys;
    XrSession sess; XR_CHECK(xrCreateSession(inst, &sci, &sess));

    XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO}; strcpy(si.actionSetName, "capture"); strcpy(si.localizedActionSetName, "Capture");
    XrActionSet aset; XR_CHECK(xrCreateActionSet(inst, &si, &aset));
    XrAction clicks[kClicks], turn;
    std::vector<XrActionSuggestedBinding> b;
    auto make = [&](const char* name, XrActionType t, const char* path, XrAction* out) {
        XrActionCreateInfo ci{XR_TYPE_ACTION_CREATE_INFO}; strcpy(ci.actionName, name); strcpy(ci.localizedActionName, name); ci.actionType = t;
        XrPath p = XR_NULL_PATH; xrStringToPath(inst, path, &p);
        XrResult r = xrCreateAction(aset, &ci, out); if (XR_SUCCEEDED(r)) b.push_back({*out, p});
        return r;
    };
    static const char* an[kClicks] = {"a", "b", "x", "y", "lstick", "rstick", "ltrig", "rtrig", "lgrip", "rgrip"};
    for (int i = 0; i < kClicks; ++i) XR_CHECK(make(an[i], XR_ACTION_TYPE_BOOLEAN_INPUT, kPath[i], &clicks[i]));
    XR_CHECK(make("turn", XR_ACTION_TYPE_VECTOR2F_INPUT, "/user/hand/right/input/thumbstick", &turn));
    XrInteractionProfileSuggestedBinding sb{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    xrStringToPath(inst, "/interaction_profiles/oculus/touch_controller", &sb.interactionProfile);
    sb.countSuggestedBindings = (uint32_t)b.size(); sb.suggestedBindings = b.data();
    XR_CHECK(xrSuggestInteractionProfileBindings(inst, &sb));
    XrSessionActionSetsAttachInfo at{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO}; at.countActionSets = 1; at.actionSets = &aset;
    XR_CHECK(xrAttachSessionActionSets(sess, &at));

    bool running = false, exiting = false, ready = false, seeded = false;
    bool was[kClicks + 2] = {};
    const ULONGLONG t0 = GetTickCount64();
    while (!exiting && !StopAsked() && GetTickCount64() - t0 < (ULONGLONG)seconds * 1000) {
        XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
        while (xrPollEvent(inst, &ev) == XR_SUCCESS) {
            if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                auto* s = (XrEventDataSessionStateChanged*)&ev; Say("STATE %d", (int)s->state);
                if (s->state == XR_SESSION_STATE_READY) {
                    XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO}; bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    XR_CHECK(xrBeginSession(sess, &bi)); running = true;
                } else if (s->state == XR_SESSION_STATE_STOPPING) { xrEndSession(sess); running = false; }
                else if (s->state == XR_SESSION_STATE_EXITING || s->state == XR_SESSION_STATE_LOSS_PENDING) exiting = true;
            }
            ev = {XR_TYPE_EVENT_DATA_BUFFER};
        }
        if (!running) { Sleep(10); continue; }
        XrFrameState fs{XR_TYPE_FRAME_STATE}; XR_CHECK(xrWaitFrame(sess, nullptr, &fs));
        XR_CHECK(xrBeginFrame(sess, nullptr));
        XrActiveActionSet as{aset, XR_NULL_PATH}; XrActionsSyncInfo syn{XR_TYPE_ACTIONS_SYNC_INFO}; syn.countActiveActionSets = 1; syn.activeActionSets = &as;
        if (xrSyncActions(sess, &syn) == XR_SUCCESS) {   // so com foco
            bool now[kClicks + 2] = {}; bool active = false;
            XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
            for (int i = 0; i < kClicks; ++i) {
                XrActionStateBoolean s{XR_TYPE_ACTION_STATE_BOOLEAN}; gi.action = clicks[i];
                if (XR_SUCCEEDED(xrGetActionStateBoolean(sess, &gi, &s)) && s.isActive) { active = true; now[i] = s.currentState != XR_FALSE; }
            }
            XrActionStateVector2f v{XR_TYPE_ACTION_STATE_VECTOR2F}; gi.action = turn;
            if (XR_SUCCEEDED(xrGetActionStateVector2f(sess, &gi, &v)) && v.isActive) { active = true; now[kClicks] = v.currentState.y > 0.7f; now[kClicks + 1] = v.currentState.y < -0.7f; }
            if (active) {
                if (!ready) { ready = true; Say("READY"); }
                for (int i = 0; i < kClicks + 2; ++i) if (now[i] != was[i]) {
                    was[i] = now[i];
                    if (seeded) Say("%s %s", i < kClicks ? kName[i] : i == kClicks ? "RStickUp" : "RStickDown", now[i] ? "down" : "up");
                }
                seeded = true;   // o que ja estava apertado ao abrir nao conta
            }
        }
        XrFrameEndInfo fe{XR_TYPE_FRAME_END_INFO}; fe.displayTime = fs.predictedDisplayTime; fe.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        XR_CHECK(xrEndFrame(sess, &fe));
    }
    Say("END");
    xrDestroySession(sess); xrDestroyInstance(inst);
    return 0;
}
