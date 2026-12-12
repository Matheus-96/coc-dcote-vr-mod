// doorprobe.cpp - sonda de interacao (antes da fase 7d). SO LOG: nao grava nada no jogo.
// Enderecos e layout (analise estatica): docs/01-alvo-e-engenharia-reversa.md, secao "Interacao e portas".
// Perguntas: o ponto de acao fica na macaneta? a que distancia da mao? que estados/giros a porta percorre, e o que acontece
// quando algo a bloqueia? O usuario encosta o controle na macaneta e aperta o grip: a linha "MARCA" mede tudo.
#include <windows.h>
#include <MinHook.h>
#include "doorprobe.h"
#include "vr.h"
#include <cmath>
#include <cstdio>
#include <cstring>

void Log(const char* fmt, ...);

namespace doorprobe {
namespace {
bool g_on = false;
float g_range = 250;       // [DoorProbe] RangeCm: so olha pontos a esta distancia do olho
float g_reach = 15;        // [DoorProbe] ReachCm: alcance da mao previsto para a 7d
int g_maxLines = 3000;     // [DoorProbe] MaxLines
int g_lines = 0;

bool Budget() {
    if (g_lines < g_maxLines) { ++g_lines; return true; }
    if (g_lines == g_maxLines) { ++g_lines; Log("Interacao: limite de %d linhas (MaxLines), sonda calada", g_maxLines); }
    return false;
}

// ---------------------------------------------------------------- leitura segura
bool Rd(const void* p, void* out, size_t n) {
    if ((DWORD)p < 0x10000) return false;
    __try { memcpy(out, p, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template <class T> T R(const void* base, int off, T def = T()) { T v; return Rd((const BYTE*)base + off, &v, sizeof v) ? v : def; }
float Dist(const float* a, const float* b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return std::sqrt(x * x + y * y + z * z); }

// ---------------------------------------------------------------- portas
enum Kind { None, Swing, OtherDoor };
Kind DoorKind(DWORD vt, const char** name) {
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
float QAng(const float* a, const float* b) {
    float d = 0, na = 0, nb = 0; for (int i = 0; i < 4; ++i) { d += a[i] * b[i]; na += a[i] * a[i]; nb += b[i] * b[i]; }
    if (na < 1e-6f || nb < 1e-6f) return -1;
    d = std::fabs(d) / std::sqrt(na * nb); return 2 * std::acos(d > 1 ? 1.0f : d) * 57.29578f;
}
bool ReadDoor(const BYTE* p, Door& d) {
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
bool LivePos(const BYTE* p, float pos[3]) {
    if (R<DWORD>(p, 0) == 0x695bf0) { const BYTE* h = R<const BYTE*>(p, 0xd0); if (h && Rd(h + 0x5a, pos, 12)) return true; }
    return Rd(p + 0x88, pos, 12);
}
bool ReadNode(const BYTE* p, Node& n) {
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

const int kMaxNear = 48;
Node g_near[kMaxNear]; int g_nNear = 0, g_total = 0;
void* g_mgr = (void*)0x7ab2f0;                     // CoCActionNodeManager (singleton de 0x53da20); o hook de 0x53d700 confirma

void Scan(const float eye[3]) {
    g_nNear = 0; g_total = 0;
    const BYTE* lists = R<const BYTE*>(g_mgr, 4); int cnt = R<int>(g_mgr, 8); if (!lists || cnt <= 0 || cnt > 4096) return;
    for (int s = 0; s < cnt; ++s) {
        const BYTE* l = lists + s * 0x108; unsigned k = R<unsigned>(l, 0x100); if (!k || k > 64) continue;
        const BYTE* ptr[64]; if (!Rd(l, ptr, k * 4)) continue;
        for (unsigned i = 0; i < k; ++i) {
            float pos[3]; if (!ptr[i] || !LivePos(ptr[i], pos)) continue;
            ++g_total; float d = Dist(pos, eye); if (!(d <= g_range) || g_nNear >= kMaxNear) continue;
            if (ReadNode(ptr[i], g_near[g_nNear])) ++g_nNear;
        }
    }
}

// ---------------------------------------------------------------- descricao
void LogDoor(const char* why, const Door& d) {
    char m[160]; int n = 0; m[0] = 0;
    for (int i = 0; i < 2; ++i) if (d.hasMark[i]) n += snprintf(m + n, sizeof m - n, " marc%c=(%.0f %.0f %.0f)", 'A' + i, d.mark[i][0], d.mark[i][1], d.mark[i][2]);
    if (Budget()) Log("Interacao: %s porta %p %s estado=%d ant=%d trancada=%d raiz=(%.0f %.0f %.0f)%s giro=%.1f/%.1f graus tempo=%.2f s", why, d.p, d.name,
        d.state, d.prev, d.locked, d.root[0], d.root[1], d.root[2], m, d.ang, d.total, d.secs);
}
// "no->marcador" = a resposta de "o ponto de acao fica na macaneta?"
void LogNode(const char* why, const Node& n) {
    char t[120]; t[0] = 0; Door d;
    if (n.door && ReadDoor(n.door, d)) {
        int k = snprintf(t, sizeof t, " porta=%p(%s lado %d)", d.p, d.name, n.side);
        for (int i = 0; i < 2; ++i) if (d.hasMark[i] && k > 0 && k < (int)sizeof t) k += snprintf(t + k, sizeof t - k, " no->marc%c=%.1f", 'A' + i, Dist(n.pos, d.mark[i]));
    }
    if (Budget()) Log("Interacao: %s no %p vt=%x ligado=%d pos=(%.1f %.1f %.1f) dist perto/meio/longe=%.0f/%.0f/%.0f faixa=%d cosMin=%.2f bloq=%.1f setor=%d(%d,%d) dono=%x%s",
        why, n.p, n.vt, n.on, n.pos[0], n.pos[1], n.pos[2], n.near_, n.mid, n.far_, n.band, n.cosMin, n.block, n.sector, n.link0, n.link1, n.owner, t);
}

// ---------------------------------------------------------------- memoria do que ja foi visto
struct SeenNode { const BYTE* p; float pos[3]; }; SeenNode g_seen[512]; int g_nSeen = 0;
bool FirstTime(const Node& n) {                    // o mesmo endereco em outro lugar = outro no (fase recarregada)
    for (int i = 0; i < (g_nSeen < 512 ? g_nSeen : 512); ++i) if (g_seen[i].p == n.p) {
        if (Dist(g_seen[i].pos, n.pos) < 200) return false;       // folga: pontos presos a portas e NPCs andam
        memcpy(g_seen[i].pos, n.pos, 12); return true;
    }
    SeenNode& s = g_seen[g_nSeen++ % 512]; s.p = n.p; memcpy(s.pos, n.pos, 12); return true;
}
struct Track { const BYTE* p; int state, locked; float ang; unsigned calls, blocked; DWORD t0; bool moving; };
Track g_tr[64]; int g_nTr = 0;
Track& Tr(const BYTE* p, bool* isNew = nullptr) {
    for (int i = 0; i < (g_nTr < 64 ? g_nTr : 64); ++i) if (g_tr[i].p == p) { if (isNew) *isNew = false; return g_tr[i]; }
    Track& t = g_tr[g_nTr++ % 64]; t = {}; t.p = p; t.state = -999; t.locked = -999; if (isNew) *isNew = true; return t;
}
void CheckDoor(const BYTE* p) {
    Door d; if (!ReadDoor(p, d)) return;
    bool fresh; Track& t = Tr(p, &fresh);
    if (fresh || t.state != d.state || t.locked != d.locked) {
        char w[64]; if (fresh) snprintf(w, sizeof w, "NOVA"); else snprintf(w, sizeof w, "ESTADO %d -> %d", t.state, d.state);
        t.state = d.state; t.locked = d.locked; LogDoor(w, d);
    }
    if (t.moving && GetTickCount() - t.t0 > 400) {                 // parou de receber rotacao
        t.moving = false; if (Budget()) Log("Interacao: porta %p PAROU em %.1f/%.1f graus, estado=%d, %u chamadas de rotacao, %u bloqueadas", p, d.ang, d.total, d.state, t.calls, t.blocked);
        t.calls = t.blocked = 0;
    }
}

// ---------------------------------------------------------------- quadro
const BYTE* g_handPtr[2] = {}; unsigned g_press[vr::BtnCount]; bool g_havePress = false;
const BYTE* g_lastPick = nullptr; void* g_pickNow = nullptr;

void Mark(const char* who, const float* h, const float* eye) {
    if (!Budget()) return;
    Log("Interacao: ===== MARCA %s ===== mao=(%.1f %.1f %.1f) olho=(%.1f %.1f %.1f) mao->olho=%.0f; %d pontos a ate %.0f, alvo do jogo=%p",
        who, h[0], h[1], h[2], eye[0], eye[1], eye[2], Dist(h, eye), g_nNear, g_range, g_pickNow);
    bool used[kMaxNear] = {};
    for (int k = 0; k < 4; ++k) {                                  // os 4 pontos mais perto da mao
        int b = -1; float bd = 1e9f; for (int i = 0; i < g_nNear; ++i) { float d = Dist(g_near[i].pos, h); if (!used[i] && d < bd) { bd = d; b = i; } }
        if (b < 0) break; used[b] = true; const Node& n = g_near[b];
        char w[96]; snprintf(w, sizeof w, "  %do a %.1f da mao (no-mao %.0f %.0f %.0f)", k + 1, bd, n.pos[0] - h[0], n.pos[1] - h[1], n.pos[2] - h[2]); LogNode(w, n);
        Door d; if (k < 2 && n.door && ReadDoor(n.door, d)) {
            LogDoor("    ", d);
            if (d.hasMark[0] && d.hasMark[1]) {                    // a macaneta fica na linha entre os marcadores (um de cada lado da porta)
                float L = Dist(d.mark[0], d.mark[1]), t = 0, q[3]; if (L > 1) for (int i = 0; i < 3; ++i) t += (h[i] - d.mark[0][i]) * (d.mark[1][i] - d.mark[0][i]) / (L * L);
                t = t < 0 ? 0 : t > 1 ? 1 : t; for (int i = 0; i < 3; ++i) q[i] = d.mark[0][i] + t * (d.mark[1][i] - d.mark[0][i]);
                if (Budget()) Log("Interacao:      mao -> linha A-B = %.1f (a %.1f do plano da porta; marcadores a %.1f)", Dist(h, q), std::fabs(0.5f - t) * L, L / 2);
            }
            for (int i = 0; i < 2; ++i) if (d.hasMark[i] && Budget()) Log("Interacao:      mao -> marcador %c = %.1f (marc-mao %.0f %.0f %.0f)", 'A' + i, Dist(d.mark[i], h), d.mark[i][0] - h[0], d.mark[i][1] - h[1], d.mark[i][2] - h[2]);
        }
    }
}

void Frame(const float eye[3], const float hand[2][3], const bool ok[2]) {
    static unsigned frame = 0; ++frame;
    vr::Pad pad{}; bool havePad = vr::GetPad(&pad); bool grip[2] = {};
    if (havePad) {
        if (g_havePress) { grip[0] = pad.presses[vr::BtnLGrip] != g_press[vr::BtnLGrip]; grip[1] = pad.presses[vr::BtnRGrip] != g_press[vr::BtnRGrip]; }
        memcpy(g_press, pad.presses, sizeof g_press); g_havePress = true;
    }
    if (frame % 4 && !grip[0] && !grip[1]) return;                 // 15 varreduras por segundo bastam
    if (!g_mgr) return;
    Scan(eye);
    for (int i = 0; i < g_nNear; ++i) {
        if (FirstTime(g_near[i])) LogNode("NOVO", g_near[i]);
        if (g_near[i].door) CheckDoor(g_near[i].door);
    }
    for (int h = 0; h < 2; ++h) {
        const char* who = h ? "DIREITA" : "ESQUERDA";
        if (!ok[h]) { if (grip[h] && Budget()) Log("Interacao: grip %s sem pose do controle", who); continue; }
        int b = -1; float bd = 1e9f; for (int i = 0; i < g_nNear; ++i) { float d = Dist(g_near[i].pos, hand[h]); if (g_near[i].on && d < bd) { bd = d; b = i; } }
        const BYTE* in = b >= 0 && bd <= (g_near[b].p == g_handPtr[h] ? g_reach * 1.3f : g_reach) ? g_near[b].p : nullptr;   // histerese
        if (in != g_handPtr[h]) {
            if (in) { char w[64]; snprintf(w, sizeof w, "mao %s ENTROU (%.1f)", who, bd); LogNode(w, g_near[b]); }
            else if (Budget()) Log("Interacao: mao %s SAIU do no %p", who, g_handPtr[h]);
            g_handPtr[h] = in;
        }
        if (grip[h]) Mark(who, hand[h], eye);
    }
    if (frame % 600 < 4 && Budget()) Log("Interacao: %d pontos na fase, %d a ate %.0f do olho; maos validas E=%d D=%d; %d portas vistas", g_total, g_nNear, g_range, ok[0], ok[1], g_nTr);
}

// ---------------------------------------------------------------- hooks (so observam; o original roda sempre)
typedef void*(__fastcall* Pick_t)(void*, void*, const float*, int, int, int, int);
typedef void(__fastcall* Act_t)(void*, void*, const float*, int);
typedef void(__fastcall* Rot_t)(void*, void*, const float*, int);
Pick_t o_Pick = nullptr; Act_t o_Act = nullptr; Rot_t o_Rot = nullptr;
bool g_inAct = false;

void AfterPick(void* self, void* r, int itemMode) {
    if (self != g_mgr) { Log("Interacao: gerenciador %p, esperado %p", self, g_mgr); g_mgr = self; }
    if (itemMode & 0xff) return;                     // "usar item" tem outro filtro
    g_pickNow = r; Node n;
    if (g_inAct) { if (r && ReadNode((BYTE*)r, n)) LogNode("ACAO (usar) em", n); else if (Budget()) Log("Interacao: ACAO (usar) sem alvo"); return; }
    if (r == g_lastPick) return;
    g_lastPick = (BYTE*)r;
    if (r && ReadNode((BYTE*)r, n)) LogNode("ALVO do jogo =", n);
}
void* __fastcall H_Pick(void* self, void* edx, const float* pos, int sector, int itemMode, int item, int dbg) {
    void* r = o_Pick(self, edx, pos, sector, itemMode, item, dbg);
    __try { AfterPick(self, r, itemMode); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return r;
}
void AfterAct() {
    Node n; Door d;
    if (g_pickNow && ReadNode((BYTE*)g_pickNow, n) && n.door && ReadDoor(n.door, d)) LogDoor("depois da ACAO:", d);
}
void __fastcall H_Act(void* self, void* edx, const float* pos, int sector) {
    g_pickNow = nullptr; g_inAct = true; o_Act(self, edx, pos, sector); g_inAct = false;
    __try { AfterAct(); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
// Rotacao da porta: compara o pedido com o que ficou (diferente = algo bloqueou e o jogo desfez)
void AfterRot(void* self, const float* want, int dir) {
    const BYTE* p = (const BYTE*)self; Track& t = Tr(p); Door d; if (!ReadDoor(p, d)) return;
    const BYTE* root = R<const BYTE*>(p, 0x84); float q[4]; bool blocked = false;
    if (root && Rd(root + 0x0a, q, 16)) for (int i = 0; i < 4; ++i) blocked |= std::fabs(q[i] - want[i]) > 1e-4f;   // por componente: acos perto de 1 erra ~0,05 grau
    if (!t.moving) { t.moving = true; t.calls = t.blocked = 0; char w[48]; snprintf(w, sizeof w, "MOVE (sentido %d)", dir & 0xff); LogDoor(w, d); }
    ++t.calls; t.t0 = GetTickCount();
    if (blocked && ++t.blocked <= 3) LogDoor("BLOQUEADA:", d);
}
void __fastcall H_Rot(void* self, void* edx, const float* q, int dir) {
    float want[4]; bool ok = Rd(q, want, sizeof want);
    o_Rot(self, edx, q, dir);
    if (ok) __try { AfterRot(self, want, dir); } __except (EXCEPTION_EXECUTE_HANDLER) {}
}

const BYTE kPick[] = {0x83, 0xec, 0x24, 0x56, 0x8b, 0x74, 0x24, 0x30, 0x57, 0x8b, 0xf9, 0x3b, 0x77, 0x08, 0x0f, 0x8d};
const BYTE kAct[] = {0x8b, 0x44, 0x24, 0x08, 0x8b, 0x54, 0x24, 0x04, 0x6a, 0x00, 0x6a, 0x00, 0x6a, 0x00, 0x50, 0x52};
const BYTE kRot[] = {0x83, 0xec, 0x10, 0x53, 0x56, 0x8b, 0xf1, 0x83, 0xbe, 0x84, 0x00, 0x00, 0x00, 0x00, 0x75, 0x17};
}  // namespace

void Init(const char* ini, bool codeOk) {
    g_on = GetPrivateProfileIntA("DoorProbe", "Enable", 0, ini) != 0;
    if (!g_on) return;
    g_range = (float)GetPrivateProfileIntA("DoorProbe", "RangeCm", 250, ini);
    g_reach = (float)GetPrivateProfileIntA("DoorProbe", "ReachCm", 15, ini);
    g_maxLines = (int)GetPrivateProfileIntA("DoorProbe", "MaxLines", 3000, ini);
    Log("Sonda de interacao (so log): RangeCm=%.0f ReachCm=%.0f MaxLines=%d; grip de qualquer mao = MARCA", g_range, g_reach, g_maxLines);
    if (!codeOk) { Log("Interacao: exe nao confere, desligada"); g_on = false; return; }
    struct { DWORD va; const BYTE* p; size_t n; void* h; void** o; const char* name; } s[] = {
        {0x53d700, kPick, sizeof kPick, (void*)H_Pick, (void**)&o_Pick, "escolha do alvo"},
        {0x53dae0, kAct, sizeof kAct, (void*)H_Act, (void**)&o_Act, "acao (usar)"},
        {0x50d420, kRot, sizeof kRot, (void*)H_Rot, (void**)&o_Rot, "rotacao da porta"},
    };
    for (auto& x : s) {
        MH_STATUS r = memcmp((void*)x.va, x.p, x.n) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)x.va, x.h, x.o);
        if (r == MH_OK) r = MH_EnableHook((void*)x.va);
        Log("Interacao: hook %s @0x%x -> %s", x.name, x.va, r == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(r));
    }
}

bool Enabled() { return g_on; }
void OnFrame(const float eye[3], const float hand[2][3], const bool ok[2]) {
    if (!g_on) return;
    __try { Frame(eye, hand, ok); } __except (EXCEPTION_EXECUTE_HANDLER) { static int e = 0; if (e++ < 5) Log("Interacao: excecao em Frame"); }
}
}  // namespace doorprobe
