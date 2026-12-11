// cocvr.asi - fase 1: observa a camera do jogo (HfeCamera) e o Present, escreve cocvr.log.
// Alvo: CoCMainWin32.exe GOG 1.0(A). Enderecos: docs/01-alvo-e-engenharia-reversa.md
// Carregado pelo Ultimate ASI Loader (Engine\dinput8.dll) a partir de Engine\scripts\.
#include <windows.h>
#include <d3d9.h>
#include <d3d9on12.h>
#include <MinHook.h>
#include "vr.h"
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>
#include <intrin.h>

// ---------------------------------------------------------------- log / config
static FILE* g_log = nullptr;
static CRITICAL_SECTION g_lock;
static std::string g_dir;
static int g_fovOverride = 0;
static int g_vr = 0;
static std::string g_ini;
static int g_exProbe = 0;      // 0 = off | 2 = testa textura compartilhada no device normal | 3 = roda o jogo sobre D3D9On12 (1 = D3D9Ex: descartado, crasha o jogo)

void Log(const char* fmt, ...) {
    if (!g_log) return;
    char buf[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    EnterCriticalSection(&g_lock);
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(g_log, "%02d:%02d:%02d.%03d %s\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, buf);
    fflush(g_log);
    LeaveCriticalSection(&g_lock);
}

// ---------------------------------------------------------------- camera (HfeCamera)
// Offsets: docs/01-alvo-e-engenharia-reversa.md
struct CamStat { void* self; unsigned updates, projCalls, totalUpdates, projSec; };
static CamStat g_cams[64];
static int g_camCount = 0;
static bool g_sawUpdateView = false;

static CamStat* Stat(void* self) {
    for (int i = 0; i < g_camCount; ++i) if (g_cams[i].self == self) return &g_cams[i];
    if (g_camCount >= 64) return nullptr;
    g_cams[g_camCount] = { self, 0, 0, 0, 0 };
    return &g_cams[g_camCount++];
}
static bool ReadFloats(const void* base, int off, float* out, int n) {
    __try { memcpy(out, (const char*)base + off, n * sizeof(float)); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

typedef void(__fastcall* SetProj_t)(void* self, void* edx, float fovDeg, float aspect);     // 0x4347c0
typedef void(__fastcall* UpdView_t)(void* self, void* edx);                                  // 0x434ca0
static SetProj_t o_SetProj; static UpdView_t o_UpdView;

static bool g_uvThisFrame = false, g_tracing = false; static unsigned g_gameFrames = 0, g_traceDone = 0, g_draws = 0;
static char g_trace[3000]; static int g_traceLen = 0;
static void Tr(const char* fmt, ...) {
    if (!g_tracing || g_traceLen > 2800) return;
    va_list ap; va_start(ap, fmt); g_traceLen += vsnprintf(g_trace + g_traceLen, sizeof g_trace - g_traceLen, fmt, ap); va_end(ap);
}
static void __fastcall H_SetProj(void* self, void* edx, float fov, float aspect) {
    EnterCriticalSection(&g_lock);
    CamStat* s = Stat(self);
    if (s) { ++s->projCalls; ++s->projSec; if (s->projCalls <= 3) Log("SetProjection cam=%p fov=%.2f aspect=%.4f%s", self, fov, aspect, g_fovOverride > 0 ? " (override ativo)" : ""); }
    LeaveCriticalSection(&g_lock);
    Tr("SP(%p,%.0f) ", self, fov);
    if (g_fovOverride > 0) fov = (float)g_fovOverride;
    o_SetProj(self, edx, fov, aspect);
}
static void __fastcall H_UpdView(void* self, void* edx) {
    o_UpdView(self, edx);
    EnterCriticalSection(&g_lock);
    CamStat* s = Stat(self);
    if (s) { ++s->updates; ++s->totalUpdates; }
    g_sawUpdateView = true; g_uvThisFrame = true; Tr("UV(%p) ", self);
    LeaveCriticalSection(&g_lock);
}

// ---------------------------------------------------------------- D3D9
typedef HRESULT(STDMETHODCALLTYPE* Present_t)(IDirect3DDevice9*, const RECT*, const RECT*, HWND, const RGNDATA*);
typedef HRESULT(STDMETHODCALLTYPE* CreateDevice_t)(IDirect3D9*, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS*, IDirect3DDevice9**);
typedef IDirect3D9*(WINAPI* Create9_t)(UINT);
static Present_t o_Present; static CreateDevice_t o_CreateDevice; static Create9_t o_Create9;
static bool g_presentHooked = false, g_createDeviceHooked = false;

typedef HRESULT(STDMETHODCALLTYPE* Scene_t)(IDirect3DDevice9*);
static Scene_t o_BeginScene, o_EndScene;
static unsigned g_bsInFrame = 0, g_loggedFrames = 0;
static HMODULE g_exe = nullptr;

static void LogStack(const char* tag, void* const* fr, int n) {
    char line[600]; int o = 0;
    DWORD base = (DWORD)g_exe;
    for (int i = 0; i < n && o < 560; ++i) {
        DWORD a = (DWORD)fr[i];
        if (a >= base && a < base + 0x4e0000) o += snprintf(line + o, sizeof line - o, "exe+%05x ", a - base);
        else o += snprintf(line + o, sizeof line - o, "%08x ", a);
    }
    Log("  %s: %s", tag, line);
}
// Varredura heuristica da pilha: o exe nao usa frame pointers, entao CaptureStackBackTrace para cedo.
// Aceita valores que apontam para .text do exe logo depois de uma instrucao CALL.
static void ScanStack(const char* tag, void* sp) {
    DWORD base = (DWORD)g_exe, lo = base + 0x1000, hi = base + 0x228000;
    DWORD* p = (DWORD*)sp; char line[700]; int o = 0, found = 0;
    for (int i = 0; i < 2048 && found < 16 && o < 640; ++i) {
        DWORD v; __try { v = p[i]; } __except (EXCEPTION_EXECUTE_HANDLER) { break; }
        if (v < lo || v >= hi) continue;
        const BYTE* c = (const BYTE*)v;
        if (c[-5] == 0xE8 || c[-2] == 0xFF || c[-3] == 0xFF || c[-6] == 0xFF) { o += snprintf(line + o, sizeof line - o, "+%05x(%d) ", v - base, i); ++found; }
    }
    Log("  %s: %s", tag, line);
}
static HRESULT STDMETHODCALLTYPE H_BeginScene(IDirect3DDevice9* d) {
    ++g_bsInFrame; g_draws = 0;
    if (g_tracing) { char t[40]; snprintf(t, sizeof t, "BeginScene #%u ret=+%05x", g_bsInFrame, (unsigned)((DWORD)_ReturnAddress() - (DWORD)g_exe)); ScanStack(t, _AddressOfReturnAddress()); Tr("BS "); }
    return o_BeginScene(d);
}
static HRESULT STDMETHODCALLTYPE H_EndScene(IDirect3DDevice9* d) { Tr("ES[draws=%u] ", g_draws); if (g_tracing) { char t[40]; snprintf(t, sizeof t, "EndScene ret=+%05x", (unsigned)((DWORD)_ReturnAddress() - (DWORD)g_exe)); ScanStack(t, _AddressOfReturnAddress()); } return o_EndScene(d); }
typedef HRESULT(STDMETHODCALLTYPE* Draw_t)(IDirect3DDevice9*, ...);
static HRESULT(STDMETHODCALLTYPE* o_DIP)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
static HRESULT(STDMETHODCALLTYPE* o_DP)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);
static HRESULT STDMETHODCALLTYPE H_DIP(IDirect3DDevice9* d, D3DPRIMITIVETYPE t, INT b, UINT mi, UINT nv, UINT si, UINT pc) { ++g_draws; return o_DIP(d, t, b, mi, nv, si, pc); }
static HRESULT STDMETHODCALLTYPE H_DP(IDirect3DDevice9* d, D3DPRIMITIVETYPE t, UINT sv, UINT pc) { ++g_draws; return o_DP(d, t, sv, pc); }

static unsigned g_frames = 0; static DWORD g_lastReport = 0; static unsigned g_reports = 0; static bool g_sharedTested = false; static unsigned g_totalFrames = 0;

static void SharedTextureTest(IDirect3DDevice9* dev);

static HRESULT STDMETHODCALLTYPE H_Present(IDirect3DDevice9* dev, const RECT* a, const RECT* b, HWND w, const RGNDATA* c) {
    if (g_tracing) { Tr("PRESENT"); Log("TRACE frame %u: %s", g_traceDone, g_trace); ++g_traceDone; g_tracing = false; }
    if (g_uvThisFrame) { ++g_gameFrames; g_uvThisFrame = false; } 
    g_traceLen = 0; g_trace[0] = 0; g_bsInFrame = 0;
    if (g_gameFrames >= 600 && g_traceDone < 3) g_tracing = true;
    ++g_frames; ++g_totalFrames;
    if (vr::Active()) vr::OnPresent(dev);
    if (g_exProbe && !g_sharedTested && g_totalFrames >= 120) { g_sharedTested = true; SharedTextureTest(dev); }
    DWORD now = GetTickCount();
    if (!g_lastReport) g_lastReport = now;
    if (now - g_lastReport >= 1000) {
        EnterCriticalSection(&g_lock);
        bool dumpM = (g_reports++ % 5) == 0;
        Log("--- 1s: %u Present | cameras vistas: %d", g_frames, g_camCount);
        for (int i = 0; i < g_camCount; ++i) {
            CamStat& s = g_cams[i];
            if (!s.updates && !s.projSec) continue;
            float proj[2] = {0, 0}, pos[3] = {0, 0, 0}, fwd[3] = {0, 0, 0}, ptrs[4] = {0, 0, 0, 0}, vm[16] = {0}, pm[16] = {0};
            ReadFloats(s.self, 0x48, proj, 2); ReadFloats(s.self, 0x04, pos, 3); ReadFloats(s.self, 0x10, fwd, 3);
            void *pProj = nullptr, *pView = nullptr, *node = nullptr; float far_ = 0;
            ReadFloats(s.self, 0x110, (float*)&pProj, 1); ReadFloats(s.self, 0x114, (float*)&pView, 1);
            ReadFloats(s.self, 0x120, (float*)&node, 1); ReadFloats(s.self, 0x164, &far_, 1);
            if (!dumpM) { Log("  cam %p: view-updates/s=%u setProj/s=%u fov=%.2f pos(%.1f %.1f %.1f) fwd(%.3f %.3f %.3f)", s.self, s.updates, s.projSec, proj[0], pos[0], pos[1], pos[2], fwd[0], fwd[1], fwd[2]); s.updates = 0; s.projSec = 0; continue; }
            if (pView) ReadFloats(pView, 0, vm, 16);
            if (pProj) ReadFloats(pProj, 0, pm, 16);
            Log("  cam %p: view-updates/s=%u setProj/s=%u | fov=%.2f aspect=%.4f far=%.0f | node=%p | pos(%.1f %.1f %.1f) fwd(%.3f %.3f %.3f)",
                s.self, s.updates, s.projSec, proj[0], proj[1], far_, node, pos[0], pos[1], pos[2], fwd[0], fwd[1], fwd[2]);
            Log("     view[%p]: %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f", pView,
                vm[0], vm[1], vm[2], vm[3], vm[4], vm[5], vm[6], vm[7], vm[8], vm[9], vm[10], vm[11], vm[12], vm[13], vm[14], vm[15]);
            Log("     proj[%p]: %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f", pProj,
                pm[0], pm[1], pm[2], pm[3], pm[4], pm[5], pm[6], pm[7], pm[8], pm[9], pm[10], pm[11], pm[12], pm[13], pm[14], pm[15]);
            s.updates = 0; s.projSec = 0;
        }
        LeaveCriticalSection(&g_lock);
        g_frames = 0; g_lastReport = now;
    }
    return o_Present(dev, a, b, w, c);
}

static void SharedTextureTest(IDirect3DDevice9* dev) {
    IDirect3DDevice9Ex* ex = nullptr;
    HRESULT q = dev->QueryInterface(__uuidof(IDirect3DDevice9Ex), (void**)&ex);
    Log("Probe: QueryInterface(IDirect3DDevice9Ex) -> 0x%08lx", q);
    if (ex) ex->Release();
    IDirect3DDevice9On12* on12 = nullptr;
    q = dev->QueryInterface(__uuidof(IDirect3DDevice9On12), (void**)&on12);
    Log("Probe: QueryInterface(IDirect3DDevice9On12) -> 0x%08lx", q);
    if (on12) {
        ID3D12Device* d12 = nullptr;
        HRESULT h = on12->GetD3D12Device(__uuidof(ID3D12Device), (void**)&d12);
        Log("Probe: GetD3D12Device -> 0x%08lx dev=%p", h, d12);
        if (d12) d12->Release();
        on12->Release();
    }
    IDirect3DTexture9* tex = nullptr; HANDLE shared = nullptr;
    HRESULT hr = dev->CreateTexture(1024, 1024, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &tex, &shared);
    Log("Probe: CreateTexture RT/DEFAULT com handle compartilhado -> 0x%08lx handle=%p", hr, shared);
    if (tex) tex->Release();
}

static HRESULT STDMETHODCALLTYPE H_CreateDevice(IDirect3D9* d3d, UINT ad, D3DDEVTYPE t, HWND hw, DWORD fl, D3DPRESENT_PARAMETERS* pp, IDirect3DDevice9** out) {
    HRESULT hr = o_CreateDevice(d3d, ad, t, hw, fl, pp, out);
    Log("CreateDevice -> 0x%08lx | %ux%u windowed=%d", hr, pp ? pp->BackBufferWidth : 0, pp ? pp->BackBufferHeight : 0, pp ? pp->Windowed : -1);
    if (SUCCEEDED(hr) && out && *out) {
        void** vt = *(void***)(*out);
        if (vr::Active() && !o_BeginScene) { if (MH_CreateHook(vt[41], (void*)H_BeginScene, (void**)&o_BeginScene) == MH_OK) MH_EnableHook(vt[41]); Log("Hook BeginScene (device do jogo) %p", vt[41]); if (MH_CreateHook(vt[42], (void*)H_EndScene, (void**)&o_EndScene) == MH_OK) MH_EnableHook(vt[42]); if (MH_CreateHook(vt[82], (void*)H_DIP, (void**)&o_DIP) == MH_OK) MH_EnableHook(vt[82]); if (MH_CreateHook(vt[81], (void*)H_DP, (void**)&o_DP) == MH_OK) MH_EnableHook(vt[81]); }
        if (!g_presentHooked && MH_CreateHook(vt[17], (void*)H_Present, (void**)&o_Present) == MH_OK && MH_EnableHook(vt[17]) == MH_OK) { g_presentHooked = true; Log("Hook Present ok"); }
    }
    return hr;
}

static Create9_t o_Real9 = nullptr;
static bool g_realHooked = false;
// Detour no Direct3DCreate9 REAL do d3d9.dll: fica por dentro da cadeia do patch HD (que ainda hooka CreateDevice/Present)
static IDirect3D9* WINAPI H_Real9(UINT v) {
    typedef IDirect3D9*(WINAPI * Create9On12_t)(UINT, D3D9ON12_ARGS*, UINT);
    auto fn = (Create9On12_t)GetProcAddress(GetModuleHandleA("d3d9.dll"), "Direct3DCreate9On12");
    IDirect3D9* d = nullptr;
    if (fn) { D3D9ON12_ARGS a = {}; if (vr::Active()) vr::FillOn12Args(&a); else a.Enable9On12 = TRUE; d = fn(v, &a, 1); }
    Log("Probe: Direct3DCreate9On12 %s -> %p", fn ? "ok" : "ausente", d);
    return d ? d : o_Real9(v);
}

// Cria um device 9On12 descartavel so para descobrir os enderecos REAIS dos metodos (o patch HD so troca o vtable
// do device do jogo). Hookar o metodo real deixa nosso codigo POR DENTRO da cadeia do patch HD (gamma, limitador).
static bool HookRealDeviceMethods() {
    typedef IDirect3D9*(WINAPI * C_t)(UINT, D3D9ON12_ARGS*, UINT);
    auto fn = (C_t)GetProcAddress(GetModuleHandleA("d3d9.dll"), "Direct3DCreate9On12");
    if (!fn) return false;
    D3D9ON12_ARGS a = {}; vr::FillOn12Args(&a);
    IDirect3D9* d3d = fn(D3D_SDK_VERSION, &a, 1); if (!d3d) { Log("dummy: Direct3DCreate9On12 falhou"); return false; }
    HWND w = CreateWindowExA(0, "STATIC", "cocvr", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    D3DPRESENT_PARAMETERS pp = {}; pp.Windowed = TRUE; pp.SwapEffect = D3DSWAPEFFECT_DISCARD; pp.hDeviceWindow = w; pp.BackBufferWidth = 64; pp.BackBufferHeight = 64; pp.BackBufferFormat = D3DFMT_UNKNOWN;
    IDirect3DDevice9* dev = nullptr;
    HRESULT hr = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, w, D3DCREATE_SOFTWARE_VERTEXPROCESSING, &pp, &dev);
    bool ok = false;
    if (SUCCEEDED(hr) && dev) {
        void** vt = *(void***)dev;
        void *pPresent = vt[17], *pBegin = vt[41], *pEnd = vt[42];
        ok = MH_CreateHook(pPresent, (void*)H_Present, (void**)&o_Present) == MH_OK && MH_EnableHook(pPresent) == MH_OK;
        Log("dummy device: Present real=%p BeginScene=%p EndScene=%p -> hooks %s", pPresent, pBegin, pEnd, ok ? "ok" : "FALHOU");
        g_presentHooked = ok;
        dev->Release();
    } else Log("dummy device: CreateDevice 0x%08lx", hr);
    d3d->Release(); if (w) DestroyWindow(w);
    return ok;
}

static IDirect3D9* WINAPI H_Create9(UINT v) {
    if (g_vr && !g_realHooked && !vr::Active()) { if (vr::Init(g_ini.c_str())) g_exProbe = 3; else g_vr = 0; }
    if (g_exProbe == 3 && !g_realHooked) {
        g_realHooked = true;
        void* real = (void*)GetProcAddress(GetModuleHandleA("d3d9.dll"), "Direct3DCreate9");
        MH_STATUS r = real ? MH_CreateHook(real, (void*)H_Real9, (void**)&o_Real9) : MH_ERROR_NOT_CREATED;
        if (r == MH_OK) r = MH_EnableHook(real);
        Log("Probe: detour no Direct3DCreate9 real -> %s", MH_StatusToString(r));
        if (vr::Active()) HookRealDeviceMethods();
    }
    IDirect3D9* d3d = o_Create9(v);
    Log("Direct3DCreate9(%u) -> %p", v, d3d);
    if (d3d && !g_createDeviceHooked) {
        void** vt = *(void***)d3d;
        if (MH_CreateHook(vt[16], (void*)H_CreateDevice, (void**)&o_CreateDevice) == MH_OK && MH_EnableHook(vt[16]) == MH_OK) { g_createDeviceHooked = true; Log("Hook CreateDevice ok"); }
    }
    return d3d;
}

// Troca o slot da IAT do exe para Direct3DCreate9 (mesma tecnica do patch HD; encadeia com ele)
static bool PatchIat(const char* dll, const char* func, void* hook, void** orig) {
    BYTE* base = (BYTE*)GetModuleHandleA(nullptr);
    auto* dos = (IMAGE_DOS_HEADER*)base; auto* nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (auto* d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name; ++d) {
        if (_stricmp((char*)(base + d->Name), dll)) continue;
        auto* names = (IMAGE_THUNK_DATA*)(base + d->OriginalFirstThunk);
        auto* iat = (IMAGE_THUNK_DATA*)(base + d->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            if (strcmp(((IMAGE_IMPORT_BY_NAME*)(base + names->u1.AddressOfData))->Name, func)) continue;
            DWORD old; VirtualProtect(&iat->u1.Function, 4, PAGE_READWRITE, &old);
            *orig = (void*)iat->u1.Function; iat->u1.Function = (DWORD)hook;
            VirtualProtect(&iat->u1.Function, 4, old, &old);
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------- init
struct Site { DWORD va; const BYTE* expect; int len; void* hook; void** orig; const char* name; };
static const BYTE kSetProj[] = {0xf3,0x0f,0x10,0x44,0x24,0x04,0xf3,0x0f,0x10,0x4c,0x24,0x08,0x83,0xec,0x0c,0x56};
static const BYTE kUpdView[] = {0x83,0xec,0x7c,0x53,0x56,0x8b,0xf1,0x8b,0x8e,0x20,0x01,0x00,0x00,0x85,0xc9,0x57};

static void Init(HMODULE self) {
    char path[MAX_PATH]; GetModuleFileNameA(self, path, MAX_PATH);
    g_exe = GetModuleHandleA(nullptr);
    g_dir = path; g_dir = g_dir.substr(0, g_dir.find_last_of("\\/") + 1);
    std::string ini = g_dir + "cocvr.ini";
    if (GetPrivateProfileIntA("General", "Log", 1, ini.c_str())) g_log = fopen((g_dir + "cocvr.log").c_str(), "w");
    g_fovOverride = (int)GetPrivateProfileIntA("General", "FovOverride", 0, ini.c_str());
    g_ini = ini; g_vr = (int)GetPrivateProfileIntA("VR", "Enable", 0, ini.c_str());
    g_exProbe = (int)GetPrivateProfileIntA("General", "ExProbe", 0, ini.c_str());
    Log("cocvr fase 1 | FovOverride=%d ExProbe=%d", g_fovOverride, g_exProbe);
    Log("VR=%d", g_vr);

    // so mexe no codigo se for o exe esperado (prologos conferidos)
    Site sites[] = {
        {0x4347c0, kSetProj, sizeof kSetProj, (void*)H_SetProj, (void**)&o_SetProj, "SetProjection"},
        {0x434ca0, kUpdView, sizeof kUpdView, (void*)H_UpdView, (void**)&o_UpdView, "UpdateView"},
    };
    bool codeOk = true;
    for (auto& s : sites) if (memcmp((void*)s.va, s.expect, s.len)) { Log("Prologo de %s (0x%x) NAO confere: exe diferente do esperado, sem hooks de codigo", s.name, s.va); codeOk = false; }

    if (MH_Initialize() != MH_OK) { Log("MH_Initialize falhou"); return; }
    if (codeOk) for (auto& s : sites) {
        MH_STATUS r = MH_CreateHook((void*)s.va, s.hook, s.orig);
        if (r == MH_OK) r = MH_EnableHook((void*)s.va);
        Log("Hook %s @0x%x -> %s", s.name, s.va, MH_StatusToString(r));
    }
    void* orig = nullptr;
    bool ok = PatchIat("d3d9.dll", "Direct3DCreate9", (void*)H_Create9, &orig);
    o_Create9 = (Create9_t)orig;
    Log("IAT Direct3DCreate9: %s", ok ? "ok" : "NAO encontrado");
}

BOOL APIENTRY DllMain(HMODULE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(h); InitializeCriticalSection(&g_lock); Init(h); }
    return TRUE;
}
