// cocxr_bridge.dll (x86): cliente TCP da ponte da Q2. Roda no Wine; fala com o app Android.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include "q2proto.h"

static SOCKET g_sock = INVALID_SOCKET;
static bool g_wsa = false;

extern "C" __declspec(dllexport) void __cdecl CocXr_Disconnect(void) {
    if (g_sock != INVALID_SOCKET) { closesocket(g_sock); g_sock = INVALID_SOCKET; }
}

extern "C" __declspec(dllexport) int __cdecl CocXr_Connect(void) {
    if (g_sock != INVALID_SOCKET) return 1;
    if (!g_wsa) {
        WSADATA w;
        if (WSAStartup(MAKEWORD(2, 2), &w) != 0) return 0;
        g_wsa = true;
    }
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return 0;
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(Q2_PORT);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, (sockaddr*)&a, sizeof(a)) != 0) { closesocket(s); return 0; }
    BOOL nd = TRUE;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&nd, sizeof(nd));
    g_sock = s;
    return 1;
}

// 1 = pose recebida; 0 = sem conexao (desconecta; chame CocXr_Connect de novo).
extern "C" __declspec(dllexport) int __cdecl CocXr_GetPose(Q2Pose* out) {
    if (g_sock == INVALID_SOCKET || !out) return 0;
    char req = Q2_REQ_POSE;
    if (send(g_sock, &req, 1, 0) != 1) { CocXr_Disconnect(); return 0; }
    char* p = (char*)out;
    int got = 0;
    while (got < (int)sizeof(Q2Pose)) {
        int r = recv(g_sock, p + got, (int)sizeof(Q2Pose) - got, 0);
        if (r <= 0) { CocXr_Disconnect(); return 0; }
        got += r;
    }
    if (out->magic != Q2_MAGIC) { CocXr_Disconnect(); return 0; }
    return 1;
}
