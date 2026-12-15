// armprobe.cpp - fase 7a: sonda dos bracos do jogador. SO LOG: nao grava nada no jogo.
// Enderecos e layout (analise estatica): docs/01-alvo-e-engenharia-reversa.md, secao "Bracos do jogador".
// Perguntas (09-roadmap.md, fase 7a): ossos do modelo dos bracos (ombro/cotovelo/mao/dedos), arma filha da mao?,
// caminho do tiro e efeito da projecao da origem, visibilidade sem arma, qual matriz de ArmsMain+0xa8..0x1a8 e
// balanco/tremor/recuo, o que mirar altera, ordem CoCPlayerArms::Update x UpdateView.
#include <windows.h>
#include <MinHook.h>
#include "armprobe.h"
#include "vr.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <intrin.h>
#include <cctype>

void Log(const char* fmt, ...);

namespace armprobe {
namespace {

// ---------------------------------------------------------------- configuracao
int g_dumpSec = 10;          // [ArmProbe] DumpSec: intervalo entre despejos da arvore de ossos
int g_maxDumps = 12;         // [ArmProbe] MaxDumps
int g_maxShots = 60;         // [ArmProbe] MaxShots: chamadas de BarrelOrigin logadas em detalhe
int g_maxDiff = 3000;         // [ArmProbe] MaxDiffLines: linhas de "campo mudou"

// ---------------------------------------------------------------- leitura segura
bool Rd(const void* p, void* out, size_t n) {
    if ((DWORD)p < 0x10000) return false;
    __try { memcpy(out, p, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template <class T> T R(const void* base, int off, T def = T()) { T v; return Rd((const BYTE*)base + off, &v, sizeof v) ? v : def; }

double Now() { static LARGE_INTEGER f{}; if (!f.QuadPart) QueryPerformanceFrequency(&f); LARGE_INTEGER c; QueryPerformanceCounter(&c); return (double)c.QuadPart / (double)f.QuadPart; }

// ---------------------------------------------------------------- HfeNode (registro empacotado de 0x6d bytes)
const int kNodeSize = 0x6d, kMaxNodes = 0x23f0;
BYTE* Registry() { return R<BYTE*>((void*)0x8a6768, 0); }                  // 0x5641f0/0x4d7120: base = *(0x8a6768) + 4
BYTE* NodeAt(unsigned idx) { BYTE* r = Registry(); return (r && idx < kMaxNodes) ? r + 4 + idx * kNodeSize : nullptr; }
int NodeIdx(const void* n) {
    BYTE* r = Registry(); if (!r || !n) return -1;
    int d = (int)((const BYTE*)n - (r + 4)); if (d < 0 || d % kNodeSize) return -1;
    d /= kNodeSize; return d < kMaxNodes ? d : -1;
}
struct NodeInfo { WORD flags, parent, child, sibling, id; float q[4], t[3], s, w[3]; };
bool ReadNode(const BYTE* n, NodeInfo& o) {
    BYTE b[kNodeSize]; if (!Rd(n, b, sizeof b)) return false;
    memcpy(&o.flags, b + 0, 2); memcpy(&o.parent, b + 2, 2); memcpy(&o.child, b + 4, 2); memcpy(&o.sibling, b + 6, 2); memcpy(&o.id, b + 8, 2);
    memcpy(o.q, b + 0x0a, 16); memcpy(o.t, b + 0x1a, 12); memcpy(&o.s, b + 0x26, 4); memcpy(o.w, b + 0x5a, 12);
    return true;
}

// ---------------------------------------------------------------- camera do jogador: pos/fwd da HfeCamera (+0x04/+0x10) logo depois do
// UpdateView original, antes da cabeca do VR (OnUpdateView). A 1a versao lia *(0x7ab004) +0/+0xc e dava angulos incoerentes.
float g_camPos[3], g_camFwd[3]; bool g_camOk = false;
bool CamBasis(float pos[3], float f[3], float r[3], float u[3]) {
    if (!g_camOk) return false;
    memcpy(pos, g_camPos, 12); memcpy(f, g_camFwd, 12);
    float n = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]); if (n < 1e-4f) return false;
    for (int i = 0; i < 3; ++i) f[i] /= n;
    const float z[3] = {0, 0, 1};
    r[0] = f[1] * z[2] - f[2] * z[1]; r[1] = f[2] * z[0] - f[0] * z[2]; r[2] = f[0] * z[1] - f[1] * z[0];
    n = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]); if (n < 1e-4f) return false;
    for (int i = 0; i < 3; ++i) r[i] /= n;
    u[0] = r[1] * f[2] - r[2] * f[1]; u[1] = r[2] * f[0] - r[0] * f[2]; u[2] = r[0] * f[1] - r[1] * f[0];
    return true;
}
float Dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
// coordenadas na base da camera: frente, direita, cima (unidades do jogo ~ cm)
void ToCam(const float w[3], const float cp[3], const float* f, const float* r, const float* u, float o[3]) {
    float d[3] = {w[0] - cp[0], w[1] - cp[1], w[2] - cp[2]}; o[0] = Dot(d, f); o[1] = Dot(d, r); o[2] = Dot(d, u);
}

// ---------------------------------------------------------------- estado
typedef void(__fastcall* Void_t)(void*, void*);
typedef void(__fastcall* Show_t)(void*, void*, char);
Show_t o_Show = nullptr;

BYTE g_treeMark[kMaxNodes];        // 1 = no da arvore dos bracos no ultimo despejo
bool g_treeValid = false;
void* g_lastWeapon = (void*)-1; void* g_lastRoot = (void*)-1; int g_lastVis = -1;
int g_dumps = 0; double g_lastDump = -1e9;

// ordem: tempo entre A (bracos) e V (UpdateView)
double g_tA = 0, g_tV = 0, g_sumAV = 0, g_sumVA = 0; int g_nAV = 0, g_nVA = 0; bool g_orderDone = false; char g_lastMark = 0;
float g_fov = 0; void* g_playerCam = nullptr;

// matrizes de deslocamento ArmsMain+0xa8.. (5 x 4x4): maximo por segundo de rotacao (graus) e translacao
const int kMatOff[5] = {0xa8, 0xe8, 0x128, 0x168, 0x1a8};
float g_matRot[5], g_matTr[5];
double g_secStart = 0; int g_frames = 0; float g_dist = 0, g_lastPos[3]; bool g_havePos = false;
int g_shotsSec = 0, g_showsSec = 0;

// diff de campos discretos (inteiros pequenos / bools) em tres regioes
struct Region { const char* name; int size; BYTE prev[0x800]; bool have; void* base; BYTE muted[0x800]; BYTE count[0x800]; };
Region g_reg[3] = {{"ArmsMain", 0x618}, {"Arma(+a0)", 0x300}, {"Jogador(0x7ab000)", 0x800}};
int g_diffLines = 0;

bool SmallInt(int v) { return v > -65536 && v < 65536; }

void DiffRegion(Region& R, void* base) {
    if (!base) { R.have = false; return; }
    BYTE cur[0x800]; if (!Rd(base, cur, R.size)) { R.have = false; return; }
    if (!R.have || R.base != base) { memcpy(R.prev, cur, R.size); R.have = true; R.base = base; return; }
    for (int off = 0; off + 4 <= R.size && g_diffLines < g_maxDiff; off += 4) {
        int a, b; memcpy(&a, R.prev + off, 4); memcpy(&b, cur + off, 4);
        if (a == b || R.muted[off]) continue;
        if (SmallInt(a) && SmallInt(b)) {
            if (++R.count[off] > 20) { R.muted[off] = 1; Log("Sonda: %s+0x%03x muda sempre (contador?), silenciado", R.name, off); ++g_diffLines; continue; }
            Log("Sonda: campo %s+0x%03x %d -> %d", R.name, off, a, b); ++g_diffLines;
        } else {
            for (int k = 0; k < 4; ++k) {            // bools em bytes (ex.: ArmsMain+0x95) dentro de dwords nao inteiros
                BYTE x = R.prev[off + k], y = cur[off + k];
                if (x != y && x <= 1 && y <= 1 && !R.muted[off + k]) {
                    if (++R.count[off + k] > 20) { R.muted[off + k] = 1; continue; }
                    Log("Sonda: byte %s+0x%03x %d -> %d", R.name, off + k, x, y); ++g_diffLines;
                }
            }
        }
    }
    memcpy(R.prev, cur, R.size);
}

void MatStats(BYTE* am) {
    for (int i = 0; i < 5; ++i) {
        float m[16]; if (!Rd(am + kMatOff[i], m, sizeof m)) continue;
        float tr = (m[0] + m[5] + m[10] - 1.0f) * 0.5f; if (tr > 1) tr = 1; if (tr < -1) tr = -1;
        float ang = std::acos(tr) * 57.29578f, t = std::sqrt(m[12] * m[12] + m[13] * m[13] + m[14] * m[14]);
        if (ang > g_matRot[i]) g_matRot[i] = ang; if (t > g_matTr[i]) g_matTr[i] = t;
    }
}

void DumpTree(BYTE* root, const char* why) {
    float cp[3], f[3], r[3], u[3]; bool cam = CamBasis(cp, f, r, u);
    int ri = NodeIdx(root);
    Log("Sonda: ARVORE (%s) raiz=%p idx=%d registro=%p camera=%s", why, root, ri, Registry(), cam ? "ok" : "?");
    if (ri < 0) return;
    memset(g_treeMark, 0, sizeof g_treeMark); g_treeValid = true;
    struct It { int idx, depth; } st[256]; int sp = 0, n = 0; st[sp++] = {ri, 0};
    while (sp && n < 450) {
        It it = st[--sp]; BYTE* p = NodeAt(it.idx); NodeInfo ni; if (!p || !ReadNode(p, ni)) continue;
        g_treeMark[it.idx] = 1; ++n;
        float c[3] = {0, 0, 0}; if (cam) ToCam(ni.w, cp, f, r, u, c);
        float len = -1; if (ni.parent != 0xFFFF) { NodeInfo pi; BYTE* pp = NodeAt(ni.parent); if (pp && ReadNode(pp, pi)) { float d[3] = {ni.w[0] - pi.w[0], ni.w[1] - pi.w[1], ni.w[2] - pi.w[2]}; len = std::sqrt(Dot(d, d)); } }
        Log("Sonda: %*s#%d id=%u fl=%04x pai=%d cam(fr=%.1f dir=%.1f cima=%.1f) osso=%.1f q=(%.3f %.3f %.3f %.3f) t=(%.1f %.1f %.1f) s=%.2f",
            it.depth * 2, "", it.idx, ni.id, ni.flags, ni.parent == 0xFFFF ? -1 : (int)ni.parent, c[0], c[1], c[2], len,
            ni.q[0], ni.q[1], ni.q[2], ni.q[3], ni.t[0], ni.t[1], ni.t[2], ni.s);
        // irmao primeiro na pilha para o filho sair antes (pre-ordem)
        if (ni.sibling != 0xFFFF && it.depth > 0 && sp < 255) st[sp++] = {ni.sibling, it.depth};
        if (ni.child != 0xFFFF && sp < 255) st[sp++] = {ni.child, it.depth + 1};
    }
    Log("Sonda: ARVORE fim (%d nos)", n);
}

void PerSecond(BYTE* am, BYTE* root, double t) {
    float dt = (float)(t - g_secStart);
    NodeInfo ri{}; bool rok = root && ReadNode(root, ri);
    Log("Sonda/s: quadros=%d escondido(raiz bit4)=%d +95=%d arma=%p ant=%p vel=%.0f u/s fov=%.1f tiros=%d show=%d | mat rot(graus)/transl: "
        "a8 %.1f/%.1f e8 %.1f/%.1f 128 %.1f/%.1f 168 %.1f/%.1f 1a8 %.1f/%.1f",
        g_frames, rok ? (ri.flags & 4 ? 1 : 0) : -1, (int)R<BYTE>(am, 0x95), R<void*>(am, 0xa0), R<void*>(am, 0xa4),
        dt > 0 ? g_dist / dt : 0.f, g_fov, g_shotsSec, g_showsSec,
        g_matRot[0], g_matTr[0], g_matRot[1], g_matTr[1], g_matRot[2], g_matTr[2], g_matRot[3], g_matTr[3], g_matRot[4], g_matTr[4]);
    g_secStart = t; g_frames = 0; g_dist = 0; g_shotsSec = 0; g_showsSec = 0;
    for (int i = 0; i < 5; ++i) g_matRot[i] = g_matTr[i] = 0;
}

void Probe(void* self) {
    double t = Now();
    if (!g_orderDone) {
        if (g_lastMark == 'V' && g_tV > 0) { g_sumVA += t - g_tV; ++g_nVA; }
        g_tA = t; g_lastMark = 'A';
    }
    BYTE* am = R<BYTE*>(self, 4); if (!am) return;
    BYTE* root = R<BYTE*>(am, 0x10);
    ++g_frames;
    MatStats(am);
    float cp[3], f[3], r[3], u[3];
    if (CamBasis(cp, f, r, u)) {
        if (g_havePos) { float d[3] = {cp[0] - g_lastPos[0], cp[1] - g_lastPos[1], 0}; g_dist += std::sqrt(Dot(d, d)); }
        memcpy(g_lastPos, cp, 12); g_havePos = true;
    }
    DiffRegion(g_reg[0], am);
    DiffRegion(g_reg[1], R<void*>(am, 0xa0));
    DiffRegion(g_reg[2], (void*)0x7ab000);

    void* weapon = R<void*>(am, 0xa0);
    NodeInfo ri{}; int vis = (root && ReadNode(root, ri)) ? (ri.flags & 4 ? 1 : 0) : -1;
    if (root != g_lastRoot) {
        BYTE* animRoot = R<BYTE*>((void*)0x7ac160, 0x1e8);
        Log("Sonda: raiz dos bracos ArmsMain(%p)+0x10 = %p (idx %d); animador 0x7ac160+0x1e8 = %p (idx %d); ArmIK=%p",
            am, root, NodeIdx(root), animRoot, NodeIdx(animRoot), R<void*>(self, 0));
        g_lastRoot = root;
    }
    if (weapon != g_lastWeapon || vis != g_lastVis) {
        Log("Sonda: arma %p -> %p, escondido %d -> %d", g_lastWeapon == (void*)-1 ? nullptr : g_lastWeapon, weapon, g_lastVis, vis);
        bool first = g_lastWeapon == (void*)-1;
        g_lastWeapon = weapon; g_lastVis = vis;
        if (root && g_dumps < g_maxDumps && !first) { ++g_dumps; g_lastDump = t; DumpTree(root, "mudou arma/visibilidade"); }
    }
    if (root && g_dumps < g_maxDumps && t - g_lastDump >= g_dumpSec) { ++g_dumps; g_lastDump = t; DumpTree(root, "periodico"); }
    if (t - g_secStart >= 1.0) PerSecond(am, root, t);

    static bool f10 = false; bool k = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
    if (k && !f10) { static int m = 0; Log("Sonda: ===== MARCA %d (F10) =====", ++m); if (root) DumpTree(root, "F10"); }
    f10 = k;
}

void LogShot(void* self, void* ret) {
    BYTE* s = R<BYTE*>(self, 0x28); BYTE* tg = R<BYTE*>(self, 0x30);
    NodeInfo a{}, b{}; if (!s || !tg || !ReadNode(s, a) || !ReadNode(tg, b)) { Log("Sonda: TIRO this=%p sem marcadores", self); return; }
    float d[3] = {b.w[0] - a.w[0], b.w[1] - a.w[1], b.w[2] - a.w[2]}; float n = std::sqrt(Dot(d, d)); if (n > 1e-4f) for (int i = 0; i < 3; ++i) d[i] /= n;
    float o[3]; Rd((BYTE*)self + 0x10, o, 12);
    float od[3] = {o[0] - a.w[0], o[1] - a.w[1], o[2] - a.w[2]};
    float cp[3], f[3], r[3], u[3]; bool cam = CamBasis(cp, f, r, u);
    float sc[3] = {0, 0, 0}, ang = -1; if (cam) { ToCam(a.w, cp, f, r, u, sc); float c = Dot(d, f); if (c > 1) c = 1; if (c < -1) c = -1; ang = std::acos(c) * 57.29578f; }
    Log("Sonda: TIRO ret=%p this=%p cano#%d id=%u cam(fr=%.1f dir=%.1f cima=%.1f) alvo#%d dir=(%.3f %.3f %.3f) ang_cam=%.2f origem-cano=(%.1f %.1f %.1f) |%.1f|",
        ret, self, NodeIdx(s), a.id, sc[0], sc[1], sc[2], NodeIdx(tg), d[0], d[1], d[2], ang, od[0], od[1], od[2], std::sqrt(Dot(od, od)));
    char chain[600]; int len = 0; int idx = NodeIdx(s); bool hit = false;
    for (int lv = 0; lv < 40 && idx >= 0 && len < 560; ++lv) {
        NodeInfo ni; BYTE* p = NodeAt(idx); if (!p || !ReadNode(p, ni)) break;
        bool inTree = g_treeValid && g_treeMark[idx]; hit |= inTree;
        len += snprintf(chain + len, sizeof chain - len, "%d(id%u%s) ", idx, ni.id, inTree ? ",BRACO" : "");
        idx = ni.parent == 0xFFFF ? -1 : ni.parent;
    }
    chain[len] = 0;
    Log("Sonda: TIRO cadeia de pais do cano: %s=> %s", chain, g_treeValid ? (hit ? "PRESO A ARVORE DOS BRACOS" : "fora da arvore dos bracos") : "arvore ainda nao despejada");
}

void Barrel(void* self, void* ret) {
    ++g_shotsSec;
    static int n = 0; static double last = 0; double t = Now();
    if (n < g_maxShots || t - last >= 5.0) {     // depois do limite, uma por 5 s
        ++n; last = t;
        __try { LogShot(self, ret); } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }
}

void __fastcall H_Show(void* self, void* edx, char on) {
    ++g_showsSec;
    static int n = 0; if (n++ < 200) Log("Sonda: ArmsMain::Show(%d) this=%p ret=%p arma=%p", (int)on, self, _ReturnAddress(), R<void*>(self, 0xa0));
    o_Show(self, edx, on);
}

const BYTE kShow[] = {0x56, 0x8b, 0xf1, 0x83, 0x7e, 0x10, 0x00, 0x74, 0x22, 0x53, 0x8b, 0x5c, 0x24, 0x0c, 0x84, 0xdb};

bool g_on = false;

// ---------------------------------------------------------------- teste: dar armas ao jogador (F11), como o script VM_FUNCTION_ADDPLAYERWEAPONITEM (0x6029b0)
// CoCWeapons (0x4e72d0 -> 0x7a4278): +4 registros (0xac bytes, nome de IA em +0x4d), +8 quantidade.
// Inventario (0x42add0 -> 0x6e6b48)::AddWeapon(nome, municao, flag) = 0x42aad0 (thiscall, ret 0xc); flag 0 = marca como possuida.
int g_giveKey = VK_F11, g_giveAmmo = 60;     // [ArmProbe] GiveWeaponsKey (0 = desliga), GiveAmmo
bool g_giveCombo = false;                      // [ArmProbe] GiveWeaponsCombo: os dois analogicos clicados juntos dao as armas (teste; vale sem a sonda)
typedef void*(__cdecl* Getter_t)();
typedef char(__fastcall* AddWeapon_t)(void* inv, void* edx, const char* name, unsigned ammo, int flag);
const BYTE kInvGet[] = {0xb8, 0x01, 0x00, 0x00, 0x00, 0x84, 0x05, 0x70, 0x80, 0x6e, 0x00, 0x75};
const BYTE kAddWeapon[] = {0x8b, 0x44, 0x24, 0x04, 0x55, 0x56, 0x50, 0x8b, 0xf1, 0xe8};
const char* kPlayerWeapons[] = {"revolver", "colt", "1911", "shotgun", "thompson", "tommy", "springfield", "rifle", "knife", "crowbar", "lightning", "pistol", "torch"};

bool IsPlayerWeapon(const char* n) {
    char low[64]; int i = 0; for (; n[i] && i < 63; ++i) low[i] = (char)tolower((unsigned char)n[i]); low[i] = 0;
    for (const char* k : kPlayerWeapons) if (strstr(low, k)) return true;
    return false;
}

void GiveWeapons() {
    if (memcmp((void*)0x42add0, kInvGet, sizeof kInvGet) || memcmp((void*)0x42aad0, kAddWeapon, sizeof kAddWeapon)) { Log("Armas: prologos nao conferem, nada feito"); return; }
    BYTE* db = (BYTE*)((Getter_t)0x4e72d0)();
    BYTE* recs = R<BYTE*>(db, 4); unsigned cnt = R<unsigned>(db, 8);
    void* inv = ((Getter_t)0x42add0)();
    Log("Armas: CoCWeapons=%p registros=%p n=%u inventario=%p", db, recs, cnt, inv);
    if (!recs || cnt == 0 || cnt > 200 || !inv) return;
    for (unsigned i = 0; i < cnt; ++i) {
        char name[48] = {}; if (!Rd(recs + i * 0xac + 0x4d, name, sizeof name - 1)) break;
        bool give = i <= 0x18 && name[0] && IsPlayerWeapon(name);
        char r = 0;
        if (give) { __try { r = ((AddWeapon_t)0x42aad0)(inv, nullptr, (const char*)(recs + i * 0xac + 0x4d), (unsigned)g_giveAmmo, 0); } __except (EXCEPTION_EXECUTE_HANDLER) { Log("Armas: excecao ao dar %s", name); } }
        Log("Armas: #%u '%s'%s", i, name, give ? (r ? " -> DADA" : " -> AddWeapon devolveu 0") : "");
        if (!_stricmp(name, "torch") || !_stricmp(name, "fists") || !_stricmp(name, "knife")) {   // fase 8c: registro cru da lanterna (e de duas armas para comparar)
            BYTE rec[0xac]; if (Rd(recs + i * 0xac, rec, sizeof rec)) for (int o = 0; o < 0xac; o += 16) {
                char line[120]; int n = 0; for (int k = 0; k < 16 && o + k < 0xac; ++k) n += snprintf(line + n, sizeof line - n, "%02x ", rec[o + k]);
                Log("Armas:   registro '%s' +%02x: %s", name, o, line); }
        }
    }
}
}  // namespace

void Init(const char* ini, bool codeOk) {
    g_on = GetPrivateProfileIntA("ArmProbe", "Enable", 0, ini) != 0;
    g_giveAmmo = (int)GetPrivateProfileIntA("ArmProbe", "GiveAmmo", 60, ini);
    g_giveCombo = codeOk && GetPrivateProfileIntA("ArmProbe", "GiveWeaponsCombo", 0, ini) != 0;
    if (g_giveCombo) Log("Armas: atalho de teste ligado (os dois analogicos clicados juntos dao todas as armas, %d de municao)", g_giveAmmo);
    if (!g_on) return;
    g_dumpSec = (int)GetPrivateProfileIntA("ArmProbe", "DumpSec", 10, ini);
    g_maxDumps = (int)GetPrivateProfileIntA("ArmProbe", "MaxDumps", 12, ini);
    g_maxShots = (int)GetPrivateProfileIntA("ArmProbe", "MaxShots", 60, ini);
    g_maxDiff = (int)GetPrivateProfileIntA("ArmProbe", "MaxDiffLines", 3000, ini);
    g_giveKey = (int)GetPrivateProfileIntA("ArmProbe", "GiveWeaponsKey", VK_F11, ini);
    Log("Sonda dos bracos (fase 7a, so log): DumpSec=%d MaxDumps=%d MaxShots=%d MaxDiffLines=%d; F10 = marca + despejo",
        g_dumpSec, g_maxDumps, g_maxShots, g_maxDiff);
    if (!codeOk) { Log("Sonda: exe nao confere, desligada"); g_on = false; return; }
    struct { DWORD va; const BYTE* p; size_t n; void* h; void** o; const char* name; } s[] = {
        {0x544e20, kShow, sizeof kShow, (void*)H_Show, (void**)&o_Show, "ArmsMain::Show"},
    };
    for (auto& x : s) {
        MH_STATUS r = memcmp((void*)x.va, x.p, x.n) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)x.va, x.h, x.o);
        if (r == MH_OK) r = MH_EnableHook((void*)x.va);
        Log("Sonda: hook %s @0x%x -> %s", x.name, x.va, r == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(r));
    }
}

bool Enabled() { return g_on; }
void OnArmsUpdate(void* self) { if (!g_on) return; __try { Probe(self); } __except (EXCEPTION_EXECUTE_HANDLER) { static int e = 0; if (e++ < 5) Log("Sonda: excecao em Probe"); } }
void OnBarrel(void* self, void* ret) { if (g_on) Barrel(self, ret); }

void OnUpdateView(void* cam) {
    if (g_giveCombo && R<void*>(cam, 0x120)) {        // no thread do jogo, so com a camera do jogador (gameplay)
        static bool both = false; vr::Pad pad;
        const bool now = vr::GetPad(&pad) && pad.focused && pad.btn[vr::BtnLStick] && pad.btn[vr::BtnRStick];
        if (now && !both) { Log("Armas: atalho dos dois analogicos"); GiveWeapons(); vr::Haptic(0, 0.8f, 0.15f); vr::Haptic(1, 0.8f, 0.15f); }
        both = now;
    }
    if (!g_on || !R<void*>(cam, 0x120)) return;      // so a camera do jogador (tem no de cena)
    double t = Now();
    if (!g_orderDone) {
        if (g_lastMark == 'A' && g_tA > 0) { g_sumAV += t - g_tA; ++g_nAV; }
        g_tV = t; g_lastMark = 'V';
        if (g_nAV + g_nVA >= 240) {
            g_orderDone = true;
            Log("Sonda: ORDEM bracos->UpdateView %d vezes (media %.2f ms), UpdateView->bracos %d vezes (media %.2f ms). "
                "O intervalo curto indica quem vem antes no mesmo quadro",
                g_nAV, g_nAV ? g_sumAV / g_nAV * 1000 : 0., g_nVA, g_nVA ? g_sumVA / g_nVA * 1000 : 0.);
        }
    }
    g_playerCam = cam;
    g_camOk = Rd((BYTE*)cam + 0x04, g_camPos, 12) && Rd((BYTE*)cam + 0x10, g_camFwd, 12);
    if (g_giveKey) {                                  // no thread do jogo, em gameplay
        static bool down = false; bool k = (GetAsyncKeyState(g_giveKey) & 0x8000) != 0;
        if (k && !down) { Log("Sonda: tecla de dar armas"); GiveWeapons(); }
        down = k;
    }
}

void OnSetProjection(void* cam, float fov) {
    if (!g_on || !R<void*>(cam, 0x120)) return;      // so a camera do jogador (tem no de cena)
    if (std::fabs(fov - g_fov) > 0.05f) { static int n = 0; if (n++ < 100) Log("Sonda: FOV pedido pelo jogo %.2f -> %.2f", g_fov, fov); }
    g_fov = fov;
}
}  // namespace armprobe
