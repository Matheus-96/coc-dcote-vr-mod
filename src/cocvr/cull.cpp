// cull.cpp - Qp-B: corte por distancia dos objetos do mundo (decisoes: docs/04, rodada 20; enderecos: docs/01, "Visibilidade").
// A coleta 0x477a70 percorre os objetos do mundo e, para cada um, chama o teste de esfera contra o frustum 0x59c8c0
// (thiscall em 0x8a90a8, args: centro, raio, byte de cache do plano). A chamada em 0x477b6a passa por H_Sphere: se o jogo
// aceitar a esfera, cortamos quando a superficie dela esta alem de DistCm (ou quando ela fica menor que MinAngleCdeg na tela).
#include <windows.h>
#include <MinHook.h>
#include "cull.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

void Log(const char* fmt, ...);   // definido em cocvr.cpp

namespace cull {
namespace {
const DWORD kGather = 0x477a70, kCallSite = 0x477b65, kCall = 0x477b6a, kSphere = 0x59c8c0;
const BYTE kGatherPro[] = {0x83, 0xEC, 0x2C, 0x55, 0x56, 0x8B, 0x74, 0x24, 0x40};          // sub esp,2c; push ebp; push esi; mov esi,[esp+40]
const BYTE kCallBytes[] = {0xB9, 0xA8, 0x90, 0x8A, 0x00, 0xE8, 0x51, 0x4D, 0x12, 0x00};   // mov ecx,8a90a8; call 59c8c0

typedef char(__fastcall* Gather_t)(void*, void*, void*, void*, void*);
typedef char(__fastcall* Sphere_t)(void*, void*, const float*, float, BYTE*);
Gather_t o_Gather = nullptr;
const Sphere_t o_Sphere = (Sphere_t)kSphere;

std::string g_ini;
volatile int g_on = 0; float g_dist = 0, g_minAng = 0;
const float* g_cam = nullptr;   // posicao da camera da coleta em andamento (cam+4)
DWORD g_lastRead = 0, g_lastLog = 0; FILETIME g_iniTime = {};
unsigned g_calls = 0, g_seen = 0, g_cutDist = 0, g_cutSize = 0, g_typeSeen[8] = {}, g_typeCut[8] = {};
bool g_installed = false;

void ReadIni(bool first) {
    const int on = (int)GetPrivateProfileIntA("Cull", "Enable", 0, g_ini.c_str());
    const float dist = (float)GetPrivateProfileIntA("Cull", "DistCm", 4000, g_ini.c_str());
    const float ang = (float)GetPrivateProfileIntA("Cull", "MinAngleCdeg", 0, g_ini.c_str()) / 100.0f;
    if (first || on != g_on || dist != g_dist || ang != g_minAng)
        Log("Corte: %s | DistCm=%.0f (0 = sem corte por distancia) | MinAngleCdeg=%.0f (0 = sem corte por tamanho)", on ? "LIGADO" : "desligado", dist, ang * 100);
    g_on = on; g_dist = dist; g_minAng = ang;
}

char __fastcall H_Sphere(void* planes, void*, const float* c, float r, BYTE* cache) {
    const char v = o_Sphere(planes, nullptr, c, r, cache);
    if (!v || !g_on || !g_cam) return v;
    ++g_seen;
    const unsigned ty = (cache[0x2f - 4] >> 2) & 7;   // cache = objeto + 4; tipo = o mesmo switch do jogo em 0x477be1
    ++g_typeSeen[ty];
    const float dx = c[0] - g_cam[0], dy = c[1] - g_cam[1], dz = c[2] - g_cam[2], d = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (g_dist > 0 && d - r > g_dist) { ++g_cutDist; ++g_typeCut[ty]; return 0; }
    if (g_minAng > 0 && d > r && std::atan(r / d) * 57.29578f < g_minAng) { ++g_cutSize; ++g_typeCut[ty]; return 0; }
    return v;
}

char __fastcall H_Gather(void* self, void* edx, void* sectors, void* cam, void* lists) {
    const DWORD now = GetTickCount();
    if (now - g_lastRead > 2000) {   // so rele se o ini mudou (data de escrita): GetPrivateProfile sob o Wine nao e barato
        g_lastRead = now; WIN32_FILE_ATTRIBUTE_DATA fa;
        if (GetFileAttributesExA(g_ini.c_str(), GetFileExInfoStandard, &fa) && CompareFileTime(&fa.ftLastWriteTime, &g_iniTime)) { g_iniTime = fa.ftLastWriteTime; ReadIni(false); }
    }
    g_cam = (const float*)((const BYTE*)cam + 4); ++g_calls;
    const char r = o_Gather(self, edx, sectors, cam, lists);
    g_cam = nullptr;
    if (!g_lastLog) g_lastLog = now;
    if (now - g_lastLog >= 5000) {
        if (g_calls && g_on) {
            char ty[200]; int n = 0;
            for (int i = 0; i < 8; ++i) if (g_typeSeen[i]) n += snprintf(ty + n, sizeof ty - n, " t%d %.0f/%.0f", i, (double)g_typeCut[i] / g_calls, (double)g_typeSeen[i] / g_calls);
            Log("Corte: por coleta (%u em %.1f s): %.0f objetos no frustum, %.0f cortados pela distancia, %.0f pelo tamanho | por tipo (cortados/vistos):%s",
                g_calls, (now - g_lastLog) / 1000.0f, (double)g_seen / g_calls, (double)g_cutDist / g_calls, (double)g_cutSize / g_calls, ty);
        }
        g_calls = g_seen = g_cutDist = g_cutSize = 0; memset(g_typeSeen, 0, sizeof g_typeSeen); memset(g_typeCut, 0, sizeof g_typeCut); g_lastLog = now;
    }
    return r;
}
}  // namespace

void Init(const char* iniPath, bool codeOk) {
    g_ini = iniPath; ReadIni(true);
    { WIN32_FILE_ATTRIBUTE_DATA fa; if (GetFileAttributesExA(g_ini.c_str(), GetFileExInfoStandard, &fa)) g_iniTime = fa.ftLastWriteTime; }
    if (!g_on) return;   // desligado no inicio: nada instalado
    if (!codeOk || memcmp((void*)kGather, kGatherPro, sizeof kGatherPro) || memcmp((void*)kCallSite, kCallBytes, sizeof kCallBytes)) {
        Log("Corte: bytes de 0x477a70/0x477b65 NAO conferem: corte desligado"); g_on = 0; return;
    }
    MH_STATUS st = MH_CreateHook((void*)kGather, (void*)H_Gather, (void**)&o_Gather);
    if (st == MH_OK) st = MH_EnableHook((void*)kGather);
    if (st != MH_OK) { Log("Corte: hook da coleta @0x477a70 -> %s: corte desligado", MH_StatusToString(st)); g_on = 0; return; }
    DWORD old = 0;
    if (!VirtualProtect((void*)kCall, 5, PAGE_EXECUTE_READWRITE, &old)) { Log("Corte: VirtualProtect falhou"); MH_DisableHook((void*)kGather); g_on = 0; return; }
    const LONG rel = (LONG)((DWORD)(void*)H_Sphere - (kCall + 5));
    memcpy((BYTE*)kCall + 1, &rel, 4);
    VirtualProtect((void*)kCall, 5, old, &old); FlushInstructionCache(GetCurrentProcess(), (void*)kCall, 5);
    g_installed = true;
    Log("Corte: hook da coleta @0x477a70 ok, teste de esfera @0x477b6a desviado (Enable relido do ini a cada 2 s)");
}
int State() { return g_installed ? (g_on ? 1 : 0) : -1; }
}  // namespace cull
