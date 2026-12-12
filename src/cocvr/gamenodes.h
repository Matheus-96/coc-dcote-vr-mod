// gamenodes.h - leitura segura dos pontos de acao (CoCActionNode) e das portas do jogo. Usado pela interacao pela mao (7d) e pela sonda.
// Enderecos e layout: docs/01-alvo-e-engenharia-reversa.md, secao "Interacao e portas".
#pragma once
#include <windows.h>
#include <cmath>
#include <cstring>

namespace gn {
// ---------------------------------------------------------------- leitura segura
inline bool Rd(const void* p, void* out, size_t n) {
    if ((DWORD)p < 0x10000) return false;
    __try { memcpy(out, p, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template <class T> T R(const void* base, int off, T def = T()) { T v; return Rd((const BYTE*)base + off, &v, sizeof v) ? v : def; }
inline float Dist(const float* a, const float* b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return std::sqrt(x * x + y * y + z * z); }

// ---------------------------------------------------------------- portas
enum Kind { None, Swing, OtherDoor };
inline Kind DoorKind(DWORD vt, const char** name) {
    switch (vt) {
        case 0x6908b0: *name = "DoorSwing"; return Swing;
        case 0x6910f8: *name = "DoorSwingBreakNormal"; return Swing;
        case 0x691210: *name = "DoorSwingBreakMorph"; return Swing;
        case 0x693d48: *name = "DoorSwingBreak"; return Swing;
        case 0x68ebb0: *name = "Door(base)"; return OtherDoor;
        case 0x691048: *name = "DoorFake"; return OtherDoor;
        case 0x691700: *name = "DoorAnimated"; return OtherDoor;
    }
    *name = "?"; return None;
}
struct Door {
    const BYTE* p; Kind kind; const char* name;
    int state, prev, locked;                     // +0xa4, +0xa8, *(+0x24)+8
    bool hasRoot, hasMark[2], hasQ;
    float root[3], mark[2][3];                   // posicao da raiz e dos marcadores +0x8c/+0x90 (as macanetas?)
    float ang, total, secs;                      // giro atual a partir de fechada, giro total, tempo de abertura
    const BYTE* action[2];                       // +0xac/+0xb0: nos de acao da porta (um por lado?)
};
// graus entre dois quaternions (normaliza: o jogo interpola e pode sair um pouco de 1)
inline float QAng(const float* a, const float* b) {
    float d = 0, na = 0, nb = 0; for (int i = 0; i < 4; ++i) { d += a[i] * b[i]; na += a[i] * a[i]; nb += b[i] * b[i]; }
    if (na < 1e-6f || nb < 1e-6f) return -1;
    d = std::fabs(d) / std::sqrt(na * nb); return 2 * std::acos(d > 1 ? 1.0f : d) * 57.29578f;
}
inline bool ReadDoor(const BYTE* p, Door& d) {
    d = {}; d.p = p; d.kind = DoorKind(R<DWORD>(p, 0), &d.name); if (d.kind == None) return false;
    d.state = R<int>(p, 0xa4, -1); d.prev = R<int>(p, 0xa8, -1);
    const BYTE* lk = R<const BYTE*>(p, 0x24); d.locked = lk ? (int)R<BYTE>(lk, 8, 0xff) : -1;
    const BYTE* root = R<const BYTE*>(p, 0x84); d.hasRoot = root && Rd(root + 0x5a, d.root, 12);
    for (int i = 0; i < 2; ++i) {
        const BYTE* m = R<const BYTE*>(p, 0x8c + i * 4); d.hasMark[i] = m && Rd(m + 0x5a, d.mark[i], 12);
        d.action[i] = R<const BYTE*>(p, 0xac + i * 4);
    }
    d.ang = d.total = d.secs = -1;
    if (d.kind == Swing) {
        float q[4], op[4], cl[4];
        if (root && Rd(root + 0x0a, q, 16) && Rd(p + 0x188, op, 16) && Rd(p + 0x198, cl, 16)) { d.hasQ = true; d.ang = QAng(q, cl); d.total = QAng(op, cl); }
        const BYTE* s = R<const BYTE*>(p, 0x164); if (s) d.secs = R<float>(s, 8, -1);
    }
    return true;
}

// ---------------------------------------------------------------- nos de acao
struct Node {
    const BYTE* p; DWORD vt; float pos[3], near_, mid, far_, cosMin, block; int band, sector, link0, link1; bool on;
    const BYTE* door; int side; DWORD owner;      // porta dona (side = 0/1 se for +0xac/+0xb0 dela; -1 = so citada no no)
};
// +0x88 e cache: o no preso a uma porta (vtable 0x695bf0) so o refaz quando o jogo o consulta (0x547fe0). O HfeNode em +0xd0 esta sempre certo.
inline bool LivePos(const BYTE* p, float pos[3]) {
    if (R<DWORD>(p, 0) == 0x695bf0) { const BYTE* h = R<const BYTE*>(p, 0xd0); if (h && Rd(h + 0x5a, pos, 12)) return true; }
    return Rd(p + 0x88, pos, 12);
}
inline bool ReadNode(const BYTE* p, Node& n) {
    BYTE b[0xd0]; if (!Rd(p, b, sizeof b)) return false;
    n = {}; n.p = p; n.side = -1; memcpy(&n.vt, b, 4); if (n.vt < 0x628000 || n.vt >= 0x6b6000) return false;   // sem vtable do jogo: no morto
    n.on = b[4] != 0; if (!LivePos(p, n.pos)) return false;
    memcpy(&n.near_, b + 0x30, 4); memcpy(&n.mid, b + 0x34, 4); memcpy(&n.far_, b + 0x38, 4); memcpy(&n.band, b + 0x3c, 4);
    memcpy(&n.sector, b + 0xa0, 4); memcpy(&n.link0, b + 0xc0, 4); memcpy(&n.link1, b + 0xc4, 4); memcpy(&n.cosMin, b + 0xc8, 4); memcpy(&n.block, b + 0xcc, 4);
    for (int o = 4; o + 4 <= (int)sizeof b; o += 4) {              // dono: ponteiro para um objeto com vtable do jogo
        const BYTE* q; memcpy(&q, b + o, 4); if ((DWORD)q < 0x10000) continue;      // sem filtro de alinhamento: portas ficam em enderecos impares de 4
        if ((DWORD)q >= 0x400000 && (DWORD)q < 0x8e5000) continue;                 // codigo/dados do exe (callbacks)
        DWORD vt = R<DWORD>(q, 0); if (vt < 0x628000 || vt >= 0x6b6000) continue;
        const char* nm;
        if (DoorKind(vt, &nm) != None) {
            n.door = q; n.owner = vt; n.side = R<const BYTE*>(q, 0xac) == p ? 0 : R<const BYTE*>(q, 0xb0) == p ? 1 : -1; break;
        }
        if (!n.owner) n.owner = vt;
    }
    return true;
}

// ---------------------------------------------------------------- gerenciador dos pontos
inline BYTE* const kManager = (BYTE*)0x7ab2f0;       // CoCActionNodeManager (singleton de 0x53da20)
// Chama f(no, setor da lista) para cada ponto registrado na fase; f devolve false para parar.
template <class F> void ForEachNode(const void* mgr, F f) {
    const BYTE* lists = R<const BYTE*>(mgr, 4); int cnt = R<int>(mgr, 8); if (!lists || cnt <= 0 || cnt > 4096) return;
    for (int s = 0; s < cnt; ++s) {
        const BYTE* l = lists + s * 0x108; unsigned k = R<unsigned>(l, 0x100); if (!k || k > 64) continue;
        const BYTE* ptr[64]; if (!Rd(l, ptr, k * 4)) continue;
        for (unsigned i = 0; i < k; ++i) if (ptr[i] && !f(ptr[i], s)) return;
    }
}
}  // namespace gn
