// vrbridge.cpp - cliente TCP da ponte do CoC Standalone (Q3). Uma thread pede o estado (cabeca, olhos, controles);
// o thread do jogo manda os dados do quadro e as vibracoes pelo mesmo socket (envios sob g_sendMtx).
#include <winsock2.h>
#include <ws2tcpip.h>
#include "vrbridge.h"
#include <atomic>
#include <mutex>
#include <thread>

void Log(const char* fmt, ...);   // definido em cocvr.cpp

namespace vrbridge {
namespace {
std::mutex g_sendMtx;
std::atomic<SOCKET> g_sock{INVALID_SOCKET};
void (*g_onState)(const Q3State&) = nullptr;
bool g_started = false;

void Drop(const char* why) {
    SOCKET s = g_sock.exchange(INVALID_SOCKET);
    if (s != INVALID_SOCKET) { closesocket(s); Log("Ponte: desconectada (%s)", why); }
}

bool SendAll(SOCKET s, const char* p, int n) {
    while (n > 0) { const int r = send(s, p, n, 0); if (r <= 0) return false; p += r; n -= r; }
    return true;
}
bool RecvAll(SOCKET s, char* p, int n) {
    while (n > 0) { const int r = recv(s, p, n, 0); if (r <= 0) return false; p += r; n -= r; }
    return true;
}

SOCKET Connect() {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return s;
    sockaddr_in a = {}; a.sin_family = AF_INET; a.sin_port = htons(Q3_PORT); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, (sockaddr*)&a, sizeof a) != 0) { closesocket(s); return INVALID_SOCKET; }
    BOOL nd = TRUE; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&nd, sizeof nd);
    return s;
}

// Envia tipo + carga como uma mensagem so (o servidor le o tipo e depois a carga).
bool SendMsg(char type, const void* payload, int n) {
    std::lock_guard<std::mutex> l(g_sendMtx);
    SOCKET s = g_sock; if (s == INVALID_SOCKET) return false;
    char buf[256]; buf[0] = type; if (n > (int)sizeof buf - 1) return false;
    if (n) memcpy(buf + 1, payload, n);
    return SendAll(s, buf, n + 1);
}

void Loop() {
    unsigned tries = 0, lastFrame = 0, states = 0; DWORD lastLog = GetTickCount();
    for (;;) {
        if (g_sock == INVALID_SOCKET) {
            SOCKET s = Connect();
            if (s == INVALID_SOCKET) { if (tries++ % 20 == 0) Log("Ponte: sem conexao em 127.0.0.1:%d (tentativa %u)", Q3_PORT, tries); Sleep(500); continue; }
            g_sock = s; tries = 0; Log("Ponte: conectada em 127.0.0.1:%d", Q3_PORT);
        }
        Q3State st;
        if (!SendMsg(Q3_REQ_STATE, nullptr, 0)) { Drop("envio"); continue; }
        if (!RecvAll(g_sock, (char*)&st, sizeof st)) { Drop("recepcao"); continue; }
        if (st.magic != Q3_STATE_MAGIC) { Drop("magic errado (app antigo?)"); Sleep(2000); continue; }
        if (st.frame != lastFrame) { lastFrame = st.frame; ++states; if (g_onState) g_onState(st); }
        const DWORD now = GetTickCount();
        if (now - lastLog > 10000) { Log("Ponte: %u quadros do headset em %.1f s, sessao %u, flags %u", states, (now - lastLog) / 1000.0f, st.sessionState, st.flags); states = 0; lastLog = now; }
        Sleep(4);   // o app so tem estado novo a 72 Hz; menos idas e voltas pela CPU emulada
    }
}
}  // namespace

bool Start(void (*onState)(const Q3State&)) {
    if (g_started) return true;
    WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w) != 0) { Log("Ponte: WSAStartup falhou"); return false; }
    g_onState = onState; g_started = true;
    std::thread(Loop).detach();
    return true;
}
bool Connected() { return g_sock != INVALID_SOCKET; }
void SendFrame(const Q3Frame& f) { if (!SendMsg(Q3_MSG_FRAME, &f, sizeof f)) { static int n = 0; if (Connected() && n++ < 5) Log("Ponte: falha enviando quadro %u", f.seq); } }
void SendHaptic(int hand, float amplitude, float seconds) { Q3Haptic h{(uint32_t)hand, amplitude, seconds}; SendMsg(Q3_MSG_HAPTIC, &h, sizeof h); }

bool SendSub(const Q3Sub& hdr, const void* img, size_t n) {
    std::lock_guard<std::mutex> l(g_sendMtx);
    SOCKET s = g_sock; if (s == INVALID_SOCKET) return false;
    const char t = Q3_MSG_SUB;
    return SendAll(s, &t, 1) && SendAll(s, (const char*)&hdr, sizeof hdr) && (n == 0 || SendAll(s, (const char*)img, (int)n));
}

bool WriteStrip(IDirect3DDevice9* dev, IDirect3DSurface9* dst, UINT dstW, UINT dstH, uint32_t seq) {
    const uint32_t chk = ((seq >> 24) ^ (seq >> 16) ^ (seq >> 8) ^ seq ^ 0x5Au) & 0xFF;
    unsigned char bits[Q3_STRIP_BITS]; int k = 0;
    for (int i = 7; i >= 0; --i) bits[k++] = (Q3_STRIP_MARK >> i) & 1;
    for (int i = 31; i >= 0; --i) bits[k++] = (seq >> i) & 1;
    for (int i = 7; i >= 0; --i) bits[k++] = (chk >> i) & 1;
    // celulas vizinhas iguais viram um so ColorFill
    for (int i = 0; i < Q3_STRIP_BITS;) {
        int j = i; while (j < Q3_STRIP_BITS && bits[j] == bits[i]) ++j;
        // Qp-A2: rodape esquerdo (posicao da Q3) e os outros tres cantos; o app confere os quatro para descartar imagem com partes de quadros diferentes
        const LONG x0 = i * Q3_STRIP_CELL, x1 = j * Q3_STRIP_CELL, dx = (LONG)dstW - Q3_STRIP_BITS * Q3_STRIP_CELL;
        const D3DCOLOR c = bits[i] ? D3DCOLOR_XRGB(255, 255, 255) : D3DCOLOR_XRGB(0, 0, 0);
        for (int q = 0; q < 4; ++q) {
            const LONG ox = (q & 1) ? dx : 0, y0 = (q & 2) ? 0 : (LONG)dstH - Q3_STRIP_ROWS;
            if (q && dx < 0) break;   // janela estreita demais: so a da Q3
            RECT r = {x0 + ox, y0, x1 + ox, y0 + Q3_STRIP_ROWS};
            if (FAILED(dev->ColorFill(dst, &r, c))) return false;
        }
        i = j;
    }
    return true;
}
}  // namespace vrbridge
