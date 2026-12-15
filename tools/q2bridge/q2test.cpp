// q2test.exe (x86): teste da Q2 do CoC Standalone, roda no Wine do fork do Winlator.
// Janela do tamanho da tela; D3D9 (DXVK) pinta a metade esquerda de vermelho e a direita de azul.
// Um quadrado branco em cada metade se move com a cabeca (pose lida pela cocxr_bridge.dll).
// Log em q2test.log ao lado do exe. Esc sai.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d9.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "q2proto.h"

extern "C" __declspec(dllimport) int __cdecl CocXr_Connect(void);
extern "C" __declspec(dllimport) int __cdecl CocXr_GetPose(Q2Pose* out);

static FILE* g_log;
static bool g_quit;

static void Log(const char* fmt, ...) {
    if (!g_log) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(g_log, "%02d:%02d:%02d.%03d ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_DESTROY || (m == WM_KEYDOWN && w == VK_ESCAPE)) { g_quit = true; PostQuitMessage(0); return 0; }
    return DefWindowProcA(h, m, w, l);
}

static void FillRect9(IDirect3DDevice9* dev, int x0, int y0, int x1, int y1, D3DCOLOR c) {
    D3DRECT r = {x0, y0, x1, y1};
    dev->Clear(1, &r, D3DCLEAR_TARGET, c, 1.0f, 0);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
    char path[MAX_PATH];
    GetModuleFileNameA(nullptr, path, MAX_PATH);
    char* slash = strrchr(path, '\\');
    strcpy(slash ? slash + 1 : path, "q2test.log");
    g_log = fopen(path, "w");

    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    Log("inicio: tela %dx%d", sw, sh);

    WNDCLASSA wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = "CocXrQ2Test";
    RegisterClassA(&wc);
    HWND wnd = CreateWindowExA(0, wc.lpszClassName, "CocXR Q2 test", WS_POPUP | WS_VISIBLE, 0, 0, sw, sh, nullptr,
                               nullptr, inst, nullptr);

    IDirect3D9* d3d = Direct3DCreate9(D3D_SDK_VERSION);
    if (!d3d) { Log("Direct3DCreate9 falhou"); return 1; }
    D3DPRESENT_PARAMETERS pp = {};
    pp.Windowed = TRUE;
    pp.SwapEffect = D3DSWAPEFFECT_DISCARD;
    pp.BackBufferFormat = D3DFMT_X8R8G8B8;
    pp.BackBufferWidth = sw;
    pp.BackBufferHeight = sh;
    pp.hDeviceWindow = wnd;
    pp.PresentationInterval = D3DPRESENT_INTERVAL_ONE;
    IDirect3DDevice9* dev = nullptr;
    HRESULT hr = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, wnd, D3DCREATE_HARDWARE_VERTEXPROCESSING, &pp, &dev);
    if (FAILED(hr)) { Log("CreateDevice falhou 0x%08lx", hr); return 1; }
    D3DADAPTER_IDENTIFIER9 id = {};
    d3d->GetAdapterIdentifier(D3DADAPTER_DEFAULT, 0, &id);
    Log("D3D9 ok: %s", id.Description);

    Q2Pose pose = {};
    bool connected = false, havePose = false;
    DWORD lastTry = 0, lastLog = GetTickCount();
    unsigned frames = 0, poses = 0, fails = 0;
    const int half = sw / 2, sq = sh / 12;

    while (!g_quit) {
        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        if (g_quit) break;

        DWORD now = GetTickCount();
        if (!connected && now - lastTry > 1000) {
            lastTry = now;
            connected = CocXr_Connect() != 0;
            Log(connected ? "ponte: conectado" : "ponte: sem conexao");
        }
        if (connected) {
            if (CocXr_GetPose(&pose)) { havePose = true; poses++; }
            else { connected = false; fails++; Log("ponte: conexao perdida"); }
        }

        // Guinada e arfagem a partir do quaternio (OpenXR: Y para cima, -Z para frente).
        float yaw = 0, pitch = 0;
        if (havePose) {
            float x = pose.head[3], y = pose.head[4], z = pose.head[5], w = pose.head[6];
            yaw = atan2f(2.0f * (w * y + x * z), 1.0f - 2.0f * (x * x + y * y));
            float s = 2.0f * (w * x - y * z);
            pitch = asinf(s > 1 ? 1 : (s < -1 ? -1 : s));
        }
        int cx = (int)(half / 2 - yaw * half / 1.5f), cy = (int)(sh / 2 - pitch * sh / 1.5f);

        dev->BeginScene();
        FillRect9(dev, 0, 0, half, sh, D3DCOLOR_XRGB(200, 0, 0));
        FillRect9(dev, half, 0, sw, sh, D3DCOLOR_XRGB(0, 0, 200));
        if (havePose) {
            FillRect9(dev, cx - sq, cy - sq, cx + sq, cy + sq, D3DCOLOR_XRGB(255, 255, 255));
            FillRect9(dev, half + cx - sq, cy - sq, half + cx + sq, cy + sq, D3DCOLOR_XRGB(255, 255, 255));
        }
        dev->EndScene();
        dev->Present(nullptr, nullptr, nullptr, nullptr);
        frames++;

        if (now - lastLog >= 1000) {
            Log("fps %.1f | poses %u falhas %u | quadro XR %u estado %u flags %u | pos %.3f %.3f %.3f | yaw %.1f pitch %.1f",
                frames * 1000.0 / (now - lastLog), poses, fails, pose.frame, pose.sessionState, pose.flags,
                pose.head[0], pose.head[1], pose.head[2], yaw * 57.2958f, pitch * 57.2958f);
            frames = poses = 0;
            lastLog = now;
        }
    }
    Log("fim");
    dev->Release();
    d3d->Release();
    if (g_log) fclose(g_log);
    return 0;
}
