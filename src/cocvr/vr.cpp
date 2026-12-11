#include "vr.h"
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

XrSwapchain g_sc = XR_NULL_HANDLE; std::vector<XrSwapchainImageD3D12KHR> g_imgs;
uint32_t g_w = 0, g_h = 0;
std::mutex g_mtx;                       // protege swapchain e quad
std::atomic<bool> g_run{false}, g_sessRunning{false}, g_active{false};
bool g_imageReady = false;
XrPosef g_quadPose{{0, 0, 0, 1}, {0, 0, -2.0f}}; bool g_placed = false; std::atomic<bool> g_recenter{true};
float g_quadW = 3.2f, g_quadDist = 2.0f; int g_stageState = 0; int g_refresh = 0;
std::thread g_thread;
// --- fase 3: pose da cabeca publicada pela thread XR e modo do ultimo frame copiado
std::mutex g_poseMtx; HeadPose g_head{{0, 0, 0, 1}, {0, 0, 0}, false};
std::atomic<float> g_refYaw{0.0f};
bool g_imgGameplay = false, g_prevGameplay = false; HeadPose g_imgPose{{0, 0, 0, 1}, {0, 0, 0}, false}; float g_imgFov = 55.0f;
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

// pose da cabeca (yaw apenas) -> tela virtual a g_quadDist metros a frente
void PlaceQuad(XrTime t) {
    XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
    if (XR_FAILED(xrLocateSpace(g_view, g_local, t, &loc))) return;
    if (!(loc.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) || !(loc.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) return;
    XrQuaternionf q = loc.pose.orientation;
    float fx = -2 * (q.x * q.z + q.w * q.y), fz = -(1 - 2 * (q.x * q.x + q.y * q.y));   // R * (0,0,-1)
    float n = std::sqrt(fx * fx + fz * fz); if (n < 1e-4f) return; fx /= n; fz /= n;
    float th = std::atan2(-fx, -fz);
    g_quadPose.orientation = {0, std::sin(th / 2), 0, std::cos(th / 2)};
    g_quadPose.position = {loc.pose.position.x + fx * g_quadDist, loc.pose.position.y, loc.pose.position.z + fz * g_quadDist};
    g_refYaw = th; g_placed = true; Log("VR: tela virtual posicionada (%.2f %.2f %.2f) yaw=%.1f graus", g_quadPose.position.x, g_quadPose.position.y, g_quadPose.position.z, th * 57.2958f);
}

void XrLoop() {
    Log("VR: thread OpenXR iniciada");
    XrTime lastTime = 0;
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
            ev = {XR_TYPE_EVENT_DATA_BUFFER};
        }
        if (!g_sessRunning) { Sleep(10); continue; }

        XrFrameState fs{XR_TYPE_FRAME_STATE};
        if (!Ok(xrWaitFrame(g_sess, nullptr, &fs), "xrWaitFrame")) break;
        if (!Ok(xrBeginFrame(g_sess, nullptr), "xrBeginFrame")) break;
        if (lastTime) { static double acc = 0; static int cnt = 0; acc += (fs.predictedDisplayTime - lastTime) * 1e-6; if (++cnt == 240) { Log("VR: periodo medio de display %.2f ms", acc / cnt); acc = 0; cnt = 0; } }
        lastTime = fs.predictedDisplayTime;
        HeadPose head{{0, 0, 0, 1}, {0, 0, 0}, false};
        {
            XrSpaceLocation hl{XR_TYPE_SPACE_LOCATION};
            if (XR_SUCCEEDED(xrLocateSpace(g_view, g_local, fs.predictedDisplayTime, &hl)) && (hl.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT)) {
                head.q[0] = hl.pose.orientation.x; head.q[1] = hl.pose.orientation.y; head.q[2] = hl.pose.orientation.z; head.q[3] = hl.pose.orientation.w;
                head.p[0] = hl.pose.position.x; head.p[1] = hl.pose.position.y; head.p[2] = hl.pose.position.z; head.valid = true;
            }
            std::lock_guard<std::mutex> pl(g_poseMtx); g_head = head;
        }

        XrCompositionLayerQuad quad{XR_TYPE_COMPOSITION_LAYER_QUAD};
        const XrCompositionLayerBaseHeader* layers[1]; uint32_t nl = 0;
        {
            std::lock_guard<std::mutex> lk(g_mtx);
            if (GetAsyncKeyState(VK_F8) & 1) g_recenter = true;
            if (g_prevGameplay && !g_imgGameplay) g_recenter = true;      // voltou ao menu/loading: tela de cinema a frente da cabeca
            g_prevGameplay = g_imgGameplay;
            if (g_recenter.exchange(false)) PlaceQuad(fs.predictedDisplayTime);
            if (fs.shouldRender && g_imageReady && g_imgGameplay && g_imgPose.valid && head.valid) {
                // modo janela: a imagem foi desenhada olhando na direcao da pose g_imgPose; o quad fica nessa direcao, seguindo so a posicao da cabeca
                float d = g_quadDist, th = std::tan(g_imgFov * 0.5f * 3.14159265f / 180.0f), h = 2 * d * th, w = h * g_w / g_h, f[3];
                Rotate(g_imgPose.q, 0, 0, -d, f);
                quad.layerFlags = 0; quad.space = g_local; quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                quad.subImage.swapchain = g_sc; quad.subImage.imageRect = {{0, 0}, {(int)g_w, (int)g_h}};
                quad.pose.orientation = {g_imgPose.q[0], g_imgPose.q[1], g_imgPose.q[2], g_imgPose.q[3]};
                quad.pose.position = {head.p[0] + f[0], head.p[1] + f[1], head.p[2] + f[2]};
                quad.size = {w, h};
                layers[0] = (XrCompositionLayerBaseHeader*)&quad; nl = 1;
            } else if (fs.shouldRender && g_imageReady && !g_imgGameplay && g_placed) {
                quad.layerFlags = 0; quad.space = g_local; quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
                quad.subImage.swapchain = g_sc; quad.subImage.imageRect = {{0, 0}, {(int)g_w, (int)g_h}};
                quad.pose = g_quadPose; quad.size = {g_quadW, g_quadW * g_h / g_w};
                layers[0] = (XrCompositionLayerBaseHeader*)&quad; nl = 1;
            }
            XrFrameEndInfo fe{XR_TYPE_FRAME_END_INFO}; fe.displayTime = fs.predictedDisplayTime;
            fe.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE; fe.layerCount = nl; fe.layers = layers;
            if (!Ok(xrEndFrame(g_sess, &fe), "xrEndFrame")) break;
        }
    }
    Log("VR: thread OpenXR encerrada"); g_active = false;
}

bool EnsureSwapchain(const D3D12_RESOURCE_DESC& d) {
    if (g_sc) return g_w == (uint32_t)d.Width && g_h == d.Height;
    uint32_t n = 0; xrEnumerateSwapchainFormats(g_sess, 0, &n, nullptr); std::vector<int64_t> f(n); xrEnumerateSwapchainFormats(g_sess, n, &n, f.data());
    std::string l; for (auto x : f) l += std::to_string((long long)x) + " "; Log("VR: formatos do swapchain: %s", l.c_str());
    int64_t want[2] = {0, 0};
    if (d.Format == DXGI_FORMAT_B8G8R8A8_UNORM || d.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS || d.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) { want[0] = DXGI_FORMAT_B8G8R8A8_UNORM_SRGB; want[1] = DXGI_FORMAT_B8G8R8A8_UNORM; }
    else { want[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB; want[1] = DXGI_FORMAT_R8G8B8A8_UNORM; }
    int64_t fmt = 0; for (auto w : want) { for (auto x : f) if (x == w) { fmt = w; break; } if (fmt) break; }
    if (!fmt) { Log("VR: nenhum formato de swapchain compativel com o recurso (DXGI %d)", (int)d.Format); return false; }
    XrSwapchainCreateInfo c{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    c.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT; c.format = fmt; c.sampleCount = 1;
    c.width = (uint32_t)d.Width; c.height = d.Height; c.faceCount = 1; c.arraySize = 1; c.mipCount = 1;
    if (!Ok(xrCreateSwapchain(g_sess, &c, &g_sc), "xrCreateSwapchain")) return false;
    xrEnumerateSwapchainImages(g_sc, 0, &n, nullptr); g_imgs.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
    xrEnumerateSwapchainImages(g_sc, n, &n, (XrSwapchainImageBaseHeader*)g_imgs.data());
    g_w = (uint32_t)d.Width; g_h = d.Height;
    Log("VR: swapchain %ux%u formato %d, %u imagens (recurso do jogo: DXGI %d)", g_w, g_h, (int)fmt, n, (int)d.Format);
    return true;
}
}  // namespace

bool Active() { return g_active; }
bool GetHead(HeadPose* out) { std::lock_guard<std::mutex> l(g_poseMtx); *out = g_head; return g_head.valid; }
float RefYaw() { return g_refYaw; }

void FillOn12Args(D3D9ON12_ARGS* a) {
    a->Enable9On12 = TRUE; a->pD3D12Device = g_dev.Get(); a->ppD3D12Queues[0] = g_q.Get(); a->NumQueues = 1; a->NodeMask = 0;
}

bool Init(const char* ini) {
    g_quadW = (float)GetPrivateProfileIntA("VR", "ScreenWidthCm", 320, ini) / 100.0f;
    g_quadDist = (float)GetPrivateProfileIntA("VR", "ScreenDistCm", 200, ini) / 100.0f;
    g_stageState = (int)GetPrivateProfileIntA("VR", "StageState", 0, ini);
    g_refresh = (int)GetPrivateProfileIntA("VR", "RefreshRate", 0, ini);

    uint32_t ne = 0; if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr, 0, &ne, nullptr))) { Log("VR: sem runtime OpenXR 32-bit; jogo segue plano"); return false; }
    std::vector<XrExtensionProperties> ex(ne, {XR_TYPE_EXTENSION_PROPERTIES}); xrEnumerateInstanceExtensionProperties(nullptr, ne, &ne, ex.data());
    bool d12 = false, rate = false;
    for (auto& e : ex) { if (!strcmp(e.extensionName, XR_KHR_D3D12_ENABLE_EXTENSION_NAME)) d12 = true; if (!strcmp(e.extensionName, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME)) rate = true; }
    if (!d12) { Log("VR: runtime sem XR_KHR_D3D12_enable"); return false; }
    std::vector<const char*> en = {XR_KHR_D3D12_ENABLE_EXTENSION_NAME}; if (rate) en.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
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

    g_run = true; g_active = true; g_thread = std::thread(XrLoop); g_thread.detach();
    Log("VR: inicializado (tela virtual %.2f m a %.2f m, StageState=%d, RefreshRate=%d)", g_quadW, g_quadDist, g_stageState, g_refresh);
    return true;
}

void OnPresent(IDirect3DDevice9* dev, const FrameInfo& fi) {
    static IDirect3DTexture9* stage = nullptr; static IDirect3DSurface9* stageSurf = nullptr; static IDirect3DDevice9On12* on12 = nullptr;
    static bool failed = false; static unsigned frame = 0;
    if (!g_active || failed || !g_sessRunning) return;
    LARGE_INTEGER t0, t1, fq; QueryPerformanceCounter(&t0); QueryPerformanceFrequency(&fq);

    if (!on12) { if (FAILED(dev->QueryInterface(__uuidof(IDirect3DDevice9On12), (void**)&on12))) { Log("VR: device sem D3D9On12"); failed = true; return; } }
    IDirect3DSurface9* bb = nullptr;
    if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &bb))) return;
    D3DSURFACE_DESC sd; bb->GetDesc(&sd);
    if (!stage) {
        HRESULT h = dev->CreateTexture(sd.Width, sd.Height, 1, D3DUSAGE_RENDERTARGET, sd.Format, D3DPOOL_DEFAULT, &stage, nullptr);
        if (FAILED(h)) { Log("VR: CreateTexture do estagio falhou 0x%08lx (%ux%u fmt %d)", h, sd.Width, sd.Height, (int)sd.Format); failed = true; bb->Release(); return; }
        stage->GetSurfaceLevel(0, &stageSurf);
        Log("VR: estagio D3D9 %ux%u fmt %d (backbuffer multisample=%d)", sd.Width, sd.Height, (int)sd.Format, (int)sd.MultiSampleType);
    }
    HRESULT h = dev->StretchRect(bb, nullptr, stageSurf, nullptr, D3DTEXF_NONE); bb->Release();
    if (FAILED(h)) { if (frame++ < 3) Log("VR: StretchRect 0x%08lx", h); return; }

    ComPtr<ID3D12Resource> res;
    h = on12->UnwrapUnderlyingResource(stage, g_q.Get(), IID_PPV_ARGS(&res));
    if (FAILED(h)) { Log("VR: UnwrapUnderlyingResource 0x%08lx", h); failed = true; return; }
    D3D12_RESOURCE_DESC rd = res->GetDesc();
    bool good = false;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        if (EnsureSwapchain(rd)) {
            uint32_t idx; XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
            XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; wi.timeout = 50 * 1000000LL;
            if (XR_SUCCEEDED(xrAcquireSwapchainImage(g_sc, &ai, &idx)) && xrWaitSwapchainImage(g_sc, &wi) == XR_SUCCESS) {
                ID3D12Resource* dst = g_imgs[idx].texture;
                WaitFence(); g_alloc->Reset(); g_cl->Reset(g_alloc.Get(), nullptr);
                D3D12_RESOURCE_STATES srcState = g_stageState == 1 ? D3D12_RESOURCE_STATE_RENDER_TARGET : g_stageState == 2 ? D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE : g_stageState == 3 ? D3D12_RESOURCE_STATE_COPY_SOURCE : D3D12_RESOURCE_STATE_COMMON;
                D3D12_RESOURCE_BARRIER b[2] = {};
                b[0].Type = b[1].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
                b[0].Transition.pResource = dst; b[0].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
                b[0].Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET; b[0].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
                b[1].Transition.pResource = res.Get(); b[1].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
                b[1].Transition.StateBefore = srcState; b[1].Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
                bool srcBarrier = srcState != D3D12_RESOURCE_STATE_COPY_SOURCE && srcState != D3D12_RESOURCE_STATE_COMMON;
                g_cl->ResourceBarrier(srcBarrier ? 2 : 1, b);
                g_cl->CopyResource(dst, res.Get());
                std::swap(b[0].Transition.StateBefore, b[0].Transition.StateAfter);
                std::swap(b[1].Transition.StateBefore, b[1].Transition.StateAfter);
                g_cl->ResourceBarrier(srcBarrier ? 2 : 1, b);
                g_cl->Close();
                ID3D12CommandList* cls[] = {g_cl.Get()}; g_q->ExecuteCommandLists(1, cls);
                g_q->Signal(g_fence.Get(), ++g_fv);
                XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO}; xrReleaseSwapchainImage(g_sc, &ri);
                g_imageReady = true; good = true; g_imgGameplay = fi.gameplay; g_imgPose = fi.pose; g_imgFov = fi.fovV;
            }
        }
    }
    ID3D12Fence* fences[1] = {g_fence.Get()}; UINT64 vals[1] = {g_fv};
    h = on12->ReturnUnderlyingResource(stage, 1, vals, fences);
    if (FAILED(h)) { Log("VR: ReturnUnderlyingResource 0x%08lx", h); failed = true; return; }
    if (frame < 3 || (!good && frame < 20)) Log("VR: frame %u copiado=%d", frame, (int)good);
    ++frame;
    QueryPerformanceCounter(&t1); g_msSum += (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / fq.QuadPart; ++g_msN;
    DWORD now = GetTickCount();
    if (now - g_lastStat > 5000) { if (g_lastStat) Log("VR: custo medio da ponte %.2f ms/frame (%u frames)", g_msSum / g_msN, g_msN); g_msSum = 0; g_msN = 0; g_lastStat = now; }
}
}  // namespace vr
