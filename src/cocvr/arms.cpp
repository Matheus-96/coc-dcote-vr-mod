// arms.cpp - fase 7b: IK dos bracos. Enderecos e layout dos nos: docs/01, secao "Bracos do jogador".
// Convencao do jogo (conferida nos despejos da 7a): vetor linha, mundo = local x mundo do pai, matriz do quaternion = R padrao
// (0x5381e0), linhas = eixos do osso no mundo. O osso aponta no eixo X local; o cotovelo dobra so em Z.
#include <windows.h>
#include <MinHook.h>
#include "arms.h"
#include "armprobe.h"
#include "melee.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <intrin.h>

void Log(const char* fmt, ...);

namespace arms {
namespace {
// ---------------------------------------------------------------- configuracao
bool g_on = false;
float g_down = 22, g_back = 14;                   // base do pescoco em relacao a cabeca (u ~ cm); a largura dos ombros vem do modelo
float g_scale = 0.75f, g_pitch = 0, g_palm = 8, g_len = 0.88f;   // escala dos bracos, inclinacao extra (graus), punho->palma (u, antes da escala)
int g_muzzle = 1, g_fingers = 1;
bool g_canMirror = false;                         // ganchos de desenho da reflexao instalados (Hand=L no ini): F6 alterna g_left para comparar
bool g_iniLeft = false;                           // [Arms] Hand=L no ini (vale para os controles mesmo com os bracos desligados)
bool g_left = false;                              // Hand=L: o IK resolve o modelo destro com os controles refletidos e o tronco e refletido no fim (MirrorTorso)
const float kStretch = 1.15f;

// ---------------------------------------------------------------- matematica
struct V3 { float x, y, z; };
struct M3 { V3 r[3]; };                          // linhas
struct Q4 { float x, y, z, w; };
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float Len(V3 a) { return std::sqrt(Dot(a, a)); }
V3 Unit(V3 a, V3 def) { float n = Len(a); return n > 1e-4f ? a * (1 / n) : def; }
V3 Perp(V3 a, V3 n, V3 def) { return Unit(a - n * Dot(a, n), def); }          // parte de a perpendicular a n (unitaria)
V3 Mul(V3 v, const M3& m) { return m.r[0] * v.x + m.r[1] * v.y + m.r[2] * v.z; }
M3 Mul(const M3& a, const M3& b) { return {{Mul(a.r[0], b), Mul(a.r[1], b), Mul(a.r[2], b)}}; }
M3 T(const M3& m) { return {{{m.r[0].x, m.r[1].x, m.r[2].x}, {m.r[0].y, m.r[1].y, m.r[2].y}, {m.r[0].z, m.r[1].z, m.r[2].z}}}; }
M3 FromQ(Q4 q) {                                  // 0x5381e0
    return {{{1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y - q.z * q.w), 2 * (q.x * q.z + q.y * q.w)}, {2 * (q.x * q.y + q.z * q.w), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z - q.x * q.w)},
             {2 * (q.x * q.z - q.y * q.w), 2 * (q.y * q.z + q.x * q.w), 1 - 2 * (q.x * q.x + q.y * q.y)}}};
}
Q4 ToQ(const M3& m) {                             // inversa de 0x5381e0
    const float a = m.r[0].x, b = m.r[1].y, c = m.r[2].z, t = a + b + c; Q4 q;
    if (t > 0) { float s = std::sqrt(t + 1) * 2; q = {(m.r[2].y - m.r[1].z) / s, (m.r[0].z - m.r[2].x) / s, (m.r[1].x - m.r[0].y) / s, s / 4}; }
    else if (a > b && a > c) { float s = std::sqrt(1 + a - b - c) * 2; q = {s / 4, (m.r[0].y + m.r[1].x) / s, (m.r[0].z + m.r[2].x) / s, (m.r[2].y - m.r[1].z) / s}; }
    else if (b > c) { float s = std::sqrt(1 + b - a - c) * 2; q = {(m.r[0].y + m.r[1].x) / s, s / 4, (m.r[1].z + m.r[2].y) / s, (m.r[0].z - m.r[2].x) / s}; }
    else { float s = std::sqrt(1 + c - a - b) * 2; q = {(m.r[0].z + m.r[2].x) / s, (m.r[1].z + m.r[2].y) / s, s / 4, (m.r[1].x - m.r[0].y) / s}; }
    float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); return {q.x / n, q.y / n, q.z / n, q.w / n};
}
float Wrap(float a) { while (a > 3.14159265f) a -= 6.2831853f; while (a < -3.14159265f) a += 6.2831853f; return a; }
float TwistX(Q4 q) { return Wrap(2 * std::atan2(q.x, q.w)); }
V3 QRot(const float q[4], V3 v) { V3 u{q[0], q[1], q[2]}, t = Cross(u, v) * 2; return v + t * q[3] + Cross(u, t); }

// ---------------------------------------------------------------- nos (HfeNode, registro de 0x6d bytes)
typedef void(__fastcall* Upd_t)(void*, void*, int);                           // 0x564c80(force)
const int kNodeSize = 0x6d, kMaxNodes = 0x23f0;
#pragma pack(push, 1)
struct Local { Q4 q; V3 t; float s; };                                         // +0x0a .. +0x2a
struct Node { WORD flags, parent, child, sibling, id; Local l; float w[16]; BYTE rest[3]; };
#pragma pack(pop)
static_assert(sizeof(Node) == kNodeSize, "HfeNode");
Node* At(unsigned i) { BYTE* r = *(BYTE**)0x8a6768; return r && i < (unsigned)kMaxNodes ? (Node*)(r + 4 + i * kNodeSize) : nullptr; }
V3 Pos(const Node* n) { return {n->w[12], n->w[13], n->w[14]}; }
float RowLen(const Node* n) { return Len({n->w[0], n->w[1], n->w[2]}); }
M3 Rot(const Node* n) { return {{Unit({n->w[0], n->w[1], n->w[2]}, {1, 0, 0}), Unit({n->w[4], n->w[5], n->w[6]}, {0, 1, 0}), Unit({n->w[8], n->w[9], n->w[10]}, {0, 0, 1})}}; }
void SetLocal(Node* n, const Local& l) { n->l = l; n->flags = (WORD)((n->flags & ~0x2) | 0x1000); }   // = 0x564110 + 0x564170
// Busca por ID dentro da subarvore de top (o mesmo ID pode existir em outros esqueletos do registro).
Node* Find(Node* top, int id) {
    int st[512], sp = 0, seen = 0; if (top->child != 0xFFFF) st[sp++] = top->child;
    while (sp && ++seen < 2000) {
        Node* n = At(st[--sp]); if (!n) continue;
        if (n->id == id) return n;
        if (n->sibling != 0xFFFF && sp < 511) st[sp++] = n->sibling;
        if (n->child != 0xFFFF && sp < 511) st[sp++] = n->child;
    }
    return nullptr;
}

// ---------------------------------------------------------------- bracos
enum { C, U, F, H, Bones };                                                    // clavicula, ombro, cotovelo, mao
struct Arm {
    const char* name; int hand; float side; int id[Bones], index, pinky;       // hand: 0 = controle esquerdo
    Node* n[Bones]; bool found, applied; Local anim[Bones], wrote[Bones];      // anim = ultimo local do jogo; wrote = ultimo nosso
    float bend, neutral; bool haveNeutral; V3 fwd, up;                         // sentido do cotovelo; torcao natural do punho; eixos da mao
    unsigned clean, dirty; bool alt;                                           // alt = cadeia reserva 313-316 (fora do tronco)
    V3 sh0; float reach;                                                       // fase 7c: ombro sem deslocamento e alcance sem esticar (l1 + l2) do ultimo IK
};
// Numeracao Biped: 5-8 e 24-27 (clavicula, braco, antebraco, mao), dedos 9-23 e 28-42 (polegar, indicador ... minimo, 3 juntas).
Arm g_arm[2] = {{"esquerdo", 0, -1, {5, 6, 7, 8}, 12, 21}, {"direito", 1, 1, {24, 25, 26, 27}, 31, 40}};
// Nos avulsos: tronco (ID 2, pai dos dois bracos: posicao, yaw e escala) e o braco extra do jogo (ID 313, estacionado a ~1,5 m a direita).
struct Extra { int id; Node* n; bool applied; Local anim, wrote; };
Extra g_torso{2}, g_parked{313}; V3 g_neck{}, g_bf{1, 0, 0};
Node* g_root = nullptr; ULONGLONG g_hookT = 0, g_frameT = 0; Frame g_f{}; bool g_have = false;
int g_weapon = -1;
Upd_t const Propagate = (Upd_t)0x564c80;

bool Valid(const Arm& a) {
    for (int i = 0; i < Bones; ++i) { if (!a.n[i] || a.n[i]->id != a.id[i]) return false; if (i && At(a.n[i]->parent) != a.n[i - 1]) return false; }
    return true;
}
bool Resolve(Arm& a) {
    if (a.found && Valid(a)) return true;
    a.applied = false; bool ok = false;
    static const int alt[2][Bones] = {{5, 6, 7, 8}, {313, 314, 315, 316}};
    for (int k = 0; k < (a.hand ? 1 : 2) && !ok; ++k) {
        if (!a.hand) { memcpy(a.id, alt[k], sizeof a.id); a.alt = k == 1; a.index = k ? 321 : 12; a.pinky = k ? 329 : 21; }
        ok = true; for (int i = 0; i < Bones; ++i) { a.n[i] = Find(g_root, a.id[i]); ok &= a.n[i] != nullptr; }
        ok = ok && Valid(a);
    }
    static int logs = 0;
    if (!ok) { if (a.found || logs < 6) { ++logs; Log("Bracos: cadeia do braco %s (IDs %d-%d) NAO encontrada: %p %p %p %p", a.name, a.id[0], a.id[3], a.n[0], a.n[1], a.n[2], a.n[3]); } a.found = false; return false; }
    a.found = true; a.bend = 1; a.haveNeutral = false; a.clean = a.dirty = 0;
    for (int i = 0; i < Bones; ++i) a.anim[i] = a.n[i]->l;
    // eixos da mao pelos nos dos dedos: frente = media das bases do indicador e do minimo; cima = minimo -> indicador
    a.fwd = {a.anim[H].t.x < 0 ? -1.f : 1.f, 0, 0}; a.up = {0, 0, 1};
    Node *ix = Find(a.n[H], a.index), *pk = Find(a.n[H], a.pinky);
    if (ix && pk) { a.fwd = Unit(ix->l.t + pk->l.t, a.fwd); a.up = Perp(ix->l.t - pk->l.t, a.fwd, a.up); }
    Log("Bracos: %s ok (IDs %d-%d%s) | braco %.1f antebraco %.1f | mao: frente(%.2f %.2f %.2f) cima(%.2f %.2f %.2f) dedos=%d | flags %04x %04x %04x %04x escala %.2f", a.name, a.id[0], a.id[3], a.alt ? ", cadeia RESERVA" : "",
        Len(a.anim[F].t), Len(a.anim[H].t), a.fwd.x, a.fwd.y, a.fwd.z, a.up.x, a.up.y, a.up.z, ix && pk, a.n[0]->flags, a.n[1]->flags, a.n[2]->flags, a.n[3]->flags, a.anim[C].s);
    return true;
}
// Local atual diferente do que gravamos = a animacao do jogo reescreveu o osso.
void ReadAnim(Arm& a) {
    for (int i = 0; i < Bones; ++i) if (!a.applied || memcmp(&a.n[i]->l, &a.wrote[i], sizeof(Local))) {
        Local l = a.n[i]->l;
        if (a.applied) {                                                        // campos que o jogo nao tocou continuam sendo nossos
            if (!memcmp(&l.q, &a.wrote[i].q, sizeof l.q)) l.q = a.anim[i].q;
            if (!memcmp(&l.t, &a.wrote[i].t, sizeof l.t)) l.t = a.anim[i].t;
            if (l.s == a.wrote[i].s) l.s = a.anim[i].s;
        }
        a.anim[i] = l; if (i == H) ++a.clean;
    } else if (i == H) ++a.dirty;
    if (std::fabs(a.anim[F].q.z) > 0.1f) a.bend = a.anim[F].q.z * a.anim[F].q.w >= 0 ? 1.f : -1.f;
    if (!a.haveNeutral) { a.neutral = TwistX(a.anim[H].q); a.haveNeutral = true; Log("Bracos: %s torcao natural do punho %.0f graus, cotovelo %+.0f", a.name, a.neutral * 57.2958f, a.bend); }
}
void Undo(Arm& a) {
    if (!a.applied) return; a.applied = false;
    if (!Valid(a)) return;
    for (int i = 0; i < Bones; ++i) SetLocal(a.n[i], a.anim[i]);
    Propagate(a.n[C], nullptr, 1);
}

bool FindExtra(Extra& e) {
    if (e.n && e.n->id == e.id && e.n->parent != 0xFFFF) return true;
    e.applied = false; e.n = Find(g_root, e.id); return e.n != nullptr;
}
void ReadExtra(Extra& e) { if (!e.applied || memcmp(&e.n->l, &e.wrote, sizeof(Local))) e.anim = e.n->l; }   // estes nos sao fixos na animacao
void PutExtra(Extra& e, const Local& l) { SetLocal(e.n, l); e.wrote = l; e.applied = true; Propagate(e.n, nullptr, 1); }
void UndoExtra(Extra& e) { if (!e.applied) return; e.applied = false; if (e.n && e.n->id == e.id) { SetLocal(e.n, e.anim); Propagate(e.n, nullptr, 1); } }

// Pose da animacao (sem o IK) no espaco do ID 4, pai das duas claviculas, em unidades do modelo.
struct Pose { M3 r; V3 p; };
Pose AnimHand(const Arm& a) {
    Pose w{FromQ(a.anim[C].q), a.anim[C].t};
    for (int i = U; i < Bones; ++i) w = {Mul(FromQ(a.anim[i].q), w.r), w.p + Mul(a.anim[i].t, w.r)};
    return w;
}
// Arma em uso = filha de uma das maos sem o bit 0x4 (escondido) e com 0x10 (ignora o escondido do pai). Quase todas sao filhas da direita;
// o rifle Springfield (ID 53) e filho da ESQUERDA: aqui ele e levado para a direita, na relacao que a animacao da entre as duas.
// Cano e "cima" no espaco da mao direita: o cima vem do tronco na pose animada (a lightninggun e segura por uma alca, com a palma
// para baixo). Seguem a animacao ate ela assentar (0,3 s parada) e ficam fixos: senao recuo e recarga girariam a mao.
struct Weapon { Node* n; bool left, marks, settled; V3 fwd, up; Pose rel; V3 sup; M3 supR; V3 refF; V3 refP; ULONGLONG since; } g_w{};   // sup: mao de apoio da animacao no espaco da mao da arma (fase 7c)
Extra g_held{};                                                                // no da arma em uso, quando nos o movemos (ajuste na mao, ou rifle vindo da esquerda)
Node* HandWeapon(Node* hand) {
    unsigned i = hand->child;
    for (int k = 0; i != 0xFFFF && k < 300; ++k) { Node* n = At(i); if (!n) break; if ((n->flags & 0x14) == 0x10) return n; i = n->sibling; }
    return nullptr;
}
void UpdateWeapon() {
    Arm &l = g_arm[0], &r = g_arm[1]; bool left = false;
    Node* w = r.found ? HandWeapon(r.n[H]) : nullptr;
    if (!w && l.found && r.found && !l.alt) { w = HandWeapon(l.n[H]); left = w != nullptr; }
    static V3 dirW;                                                            // cano no espaco do no da arma (rigido)
    if (w != g_w.n) {
        UndoExtra(g_held); g_w = {}; g_w.n = w; g_w.left = left; g_weapon = w ? w->id : -1; g_w.fwd = r.fwd; g_w.up = r.up; g_w.since = GetTickCount64();
        if (!w) { static int k = 0; if (k++ < 60) Log("Bracos: sem arma na mao"); return; }
        static const int mark[][2] = {{83, 84}, {87, 88}, {85, 86}, {103, 102}, {371, 372}, {89, 90}};   // BarrelStart, BarrelTarget
        for (auto& m : mark) {
            Node *s = Find(w, m[0]), *t = Find(w, m[1]); if (!s || !t || Len(Pos(t) - Pos(s)) < 300) continue;
            dirW = Mul(Unit(Pos(t) - Pos(s), {1, 0, 0}), T(Rot(w))); g_w.marks = true; break;
        }
        g_held = {w->id, w, false}; g_held.anim = w->l;
    }
    if (!w || g_w.settled) return;
    const Pose hr = AnimHand(r);
    if (left) { const Pose hl = AnimHand(l); const Local& x = g_held.anim; const M3 R = Mul(FromQ(x.q), hl.r); const V3 p = hl.p + Mul(x.t, hl.r);
        g_w.rel = {Mul(R, T(hr.r)), Mul(p - hr.p, T(hr.r))}; }
    else g_w.rel = {FromQ(w->l.q), w->l.t};
    if (l.found && !l.alt) { const Pose hl = AnimHand(l); g_w.sup = Mul(hl.p - hr.p, T(hr.r)); g_w.supR = Mul(hl.r, T(hr.r)); }   // onde a animacao poe a mao esquerda em relacao a direita
    if (g_w.marks) { g_w.fwd = Mul(dirW, g_w.rel.r); g_w.up = Perp(Mul(V3{1, 0, 0}, T(hr.r)), g_w.fwd, Perp(r.up, g_w.fwd, {0, 0, 1})); }   // X do ID 4 = cima
    const ULONGLONG now = GetTickCount64();
    if (Len(hr.r.r[0] - g_w.refF) > 0.04f || Len(hr.p - g_w.refP) > 1.5f) { g_w.refF = hr.r.r[0]; g_w.refP = hr.p; g_w.since = now; }
    else if (now - g_w.since >= 300) {
        g_w.settled = true; static int k = 0;
        if (k++ < 60) Log("Bracos: arma no ID %d%s | na mao: cano(%.2f %.2f %.2f) cima(%.2f %.2f %.2f) no(%.1f %.1f %.1f)%s", w->id, left ? " (da mao esquerda, levada para a direita)" : "", g_w.fwd.x, g_w.fwd.y, g_w.fwd.z,
            g_w.up.x, g_w.up.y, g_w.up.z, g_w.rel.p.x, g_w.rel.p.y, g_w.rel.p.z, g_w.marks ? "" : " sem marcadores: usa os dedos");
    }
}
V3 Xr(const Frame& f, V3 v) {                                                  // mesma conta de XrToGame (cocvr.cpp)
    float c = std::cos(-f.refYaw), s = std::sin(-f.refYaw), x = v.x * c + v.z * s, z = -v.x * s + v.z * c;
    const V3 r{f.right[0], f.right[1], f.right[2]}, fw{f.fwd[0], f.fwd[1], f.fwd[2]}, u{f.up[0], f.up[1], f.up[2]};
    return r * x + fw * -z + u * v.y;
}
V3 XrPos(const Frame& f, const float p[3]) { return V3{f.pos[0], f.pos[1], f.pos[2]} + Xr(f, {p[0] - f.refPos[0], p[1] - f.refPos[1], p[2] - f.refPos[2]}) * f.scale; }

// Plano de simetria do corpo (Hand=L): passa pelo pescoco, normal = direita do corpo. Depende so da cabeca (SolveTorso).
V3 Reflect(V3 v) { const V3 n = Cross(g_bf, {0, 0, 1}); return v - n * (2 * Dot(v, n)); }
// Controle que comanda o braco 'hand' do modelo, no mundo do jogo. Com Hand=L e o outro controle, refletido.
const vr::HandPose& Ctl(const Frame& f, int hand) { return f.st.hand[g_left ? 1 - hand : hand]; }
struct Grip { V3 p, fwd, up; };
Grip CtlWorld(const Frame& f, int hand) {
    const vr::HandPose& h = Ctl(f, hand); Grip g{XrPos(f, h.p), Xr(f, QRot(h.aimQ, {0, 0, -1})), Xr(f, QRot(h.aimQ, {0, 1, 0}))};
    if (g_left) g = {g_neck + Reflect(g.p - g_neck), Reflect(g.fwd), Reflect(g.up)};
    return g;
}

// Ajuste da arma na mao (frente, direita, cima da arma; u do modelo), por ID do no: [ArmsGrip] W<id>. A lightninggun (252) e segura por
// baixo na animacao, com o corpo 32 u acima da palma; o padrao dela foi posto pelo usuario no headset.
struct Offset { int id; V3 o; V3 s; } g_offs[] = {{48, {}}, {49, {}}, {50, {}}, {51, {}}, {53, {}}, {56, {}}, {69, {}}, {353, {}}, {252, {-6.1f, 0.6f, -18.4f}}};   // s = ajuste do ponto de encaixe da mao de apoio (7c), mesmos eixos
char g_iniPath[MAX_PATH] = ""; int g_adjKey = VK_F7; bool g_adj = false;
Offset* OffsetOf(int id) { for (Offset& o : g_offs) if (o.id == id) return &o; return nullptr; }
// Modo de ajuste (F7): com o grip esquerdo apertado a arma acompanha a mao esquerda (so posicao); ao soltar, grava no ini.
void AdjustWeapon(const Frame& f, Offset& o, V3 right) {
    static bool down = false, grab = false; static V3 p0, o0; static Node* who = nullptr;
    const bool k = g_adjKey && (GetAsyncKeyState(g_adjKey) & 0x8000); if (k && !down) { g_adj = !g_adj; Log("Bracos: ajuste da arma na mao %s", g_adj ? "LIGADO (segure o grip esquerdo e mova)" : "desligado"); } down = k;
    const vr::HandPose& l = Ctl(f, 0); const Arm& r = g_arm[1];
    const bool g = g_adj && l.valid && l.squeeze > (grab ? 0.4f : 0.6f) && (!grab || who == g_w.n);
    if (g) {
        const M3 Rr = Rot(r.n[H]); V3 p = Mul(CtlWorld(f, 0).p - Pos(r.n[H]), T(Rr)) * (1 / RowLen(r.n[H])); p = {Dot(p, g_w.fwd), Dot(p, right), Dot(p, g_w.up)};
        if (!grab) { p0 = p; o0 = o.o; who = g_w.n; } o.o = o0 + (p - p0);
    } else if (grab && who == g_w.n) {
        char key[16], v[64]; snprintf(key, sizeof key, "W%d", o.id); snprintf(v, sizeof v, "%.1f,%.1f,%.1f", o.o.x, o.o.y, o.o.z);
        const BOOL ok = g_iniPath[0] && WritePrivateProfileStringA("ArmsGrip", key, v, g_iniPath); Log("Bracos: ajuste %s=%s %s", key, v, ok ? "gravado no ini" : "NAO gravado");
    }
    grab = g;
}
// Ajuste da arma na mao (eixos do cano), ja com o modo de ajuste; chamado uma vez por quadro, com a mao da arma resolvida.
V3 WeaponOff(const Frame& f) {
    Offset* o = OffsetOf(g_weapon); if (!o || !g_w.n) return {};
    const V3 right = Cross(g_w.fwd, g_w.up); AdjustWeapon(f, *o, right); return g_w.fwd * o->o.x + right * o->o.y + g_w.up * o->o.z;
}
// Depois das duas maos no lugar: aplica o ajuste e, se a arma e filha da mao esquerda, poe-na onde a direita esta.
void PlaceWeapon(V3 off, bool ok) {
    const Arm &l = g_arm[0], &r = g_arm[1]; if (!g_w.n) return;
    if (!ok) { UndoExtra(g_held); return; }
    if (!g_w.left) {
        if (!g_held.applied && Len(off) < 0.01f) return;
        Local& x = g_held.anim; const Local& n = g_held.n->l;                   // a animacao pode mexer a arma na mao: so o que ela reescreveu muda
        if (!g_held.applied) x = n; else { if (memcmp(&n.t, &g_held.wrote.t, sizeof n.t)) x.t = n.t; if (memcmp(&n.q, &g_held.wrote.q, sizeof n.q)) x.q = n.q; }
        PutExtra(g_held, {x.q, x.t + off, x.s}); return;
    }
    const M3 Rr = Rot(r.n[H]), Rl = Rot(l.n[H]); const float sr = RowLen(r.n[H]), sl = RowLen(l.n[H]); if (sl < 1e-3f) return;
    const V3 d = Pos(r.n[H]) + Mul((g_w.rel.p + off) * sr, Rr) - Pos(l.n[H]);
    PutExtra(g_held, {ToQ(Mul(Mul(g_w.rel.r, Rr), T(Rl))), V3{Dot(d, Rl.r[0]), Dot(d, Rl.r[1]), Dot(d, Rl.r[2])} * (1 / sl), g_held.anim.s * sr / sl});
}

// ---------------------------------------------------------------- fase 7c: mao de apoio na arma de duas maos
// Encaixe so por proximidade: a mao livre chega a kAttach do ponto de encaixe e prende; so solta a kRelease (histerese) ou se o braco nao alcanca.
// Presa, a mao vai ao ponto da arma (mistura em kBlend), o punho fecha e, com 'aim', a direcao do cano vai da mao da arma ate o controle de apoio.
struct TwoHand {
    bool grip = true, aim = true; int key = VK_F1; int ids[8] = {48, 49, 53}; int nids = 3; int poseIds[8] = {49}; int nposes = 1;   // poseIds: armas em que a mao de apoio usa a rotacao da animacao do jogo, nao a do controle

    // svec: palma da mao da arma -> ponto de encaixe, no espaco da mao da arma
    bool att = false, haveA = false, haveD = false, haveS = false; float w = 0; V3 A{}, D{}, svec{}; ULONGLONG t = 0, logT = 0; int logs = 0;
} g_tw;
const float kReachRelease = 2.5f;
const float kAttachM = 0.12f, kReleaseM = 0.20f, kBlend = 0.15f;
bool TwoHandWeapon(int id) { for (int i = 0; i < g_tw.nids; ++i) if (g_tw.ids[i] == id) return true; return false; }
bool TwoHandPose(int id) { for (int i = 0; i < g_tw.nposes; ++i) if (g_tw.poseIds[i] == id) return true; return false; }
float AimBlend() { return g_tw.aim && g_tw.haveD ? g_tw.w : 0; }
// Antes dos bracos: direcao mao da arma -> controle de apoio.
void TwoHandPrep(const Frame& f) {
    g_tw.haveD = false; if (!g_tw.grip || !g_on) return;
    if (g_tw.key) { static bool down = false; const bool k = (GetAsyncKeyState(g_tw.key) & 0x8000) != 0; if (k && !down) { g_tw.aim = !g_tw.aim; Log("Bracos: mira de duas maos %s", g_tw.aim ? "LIGADA" : "desligada (so a mao da arma)"); } down = k; }
    if (!Ctl(f, 0).valid || !Ctl(f, 1).valid) return;
    const V3 d = CtlWorld(f, 0).p - CtlWorld(f, 1).p; if (Len(d) < 0.05f * f.scale) return;
    g_tw.D = d * (1 / Len(d)); g_tw.haveD = true;
}
void TwoHandRelease(const char* why, bool haptic, float dist = 0, float reach = 0, float maxReach = 0) {
    if (!g_tw.att) return; g_tw.att = false; Log("Bracos: apoio solto (%s) | mao a %.1f u do ponto | ombro->ponto %.0f de %.0f", why, dist, reach, maxReach);
    if (haptic) vr::Haptic(g_left ? 1 : 0, 0.3f, 0.04f);
}
// Depois da mao da arma resolvida: ponto de encaixe no mundo, estado preso/solto e mistura.
void TwoHandAttach(const Frame& f, V3 off, bool placed) {
    TwoHand& t = g_tw; const ULONGLONG now = GetTickCount64(); const float dt = t.t && now - t.t < 200 ? (now - t.t) / 1000.f : 0.016f; t.t = now;
    const Arm &l = g_arm[0], &r = g_arm[1];
    const bool have = t.grip && placed && g_w.settled && g_w.marks && TwoHandWeapon(g_weapon) && l.found && !l.alt && l.reach > 0 && !g_adj && Ctl(f, 0).valid && Ctl(f, 1).valid;
    if (!have) { TwoHandRelease("sem arma, pose ou ajuste", false); t.w = 0; t.haveA = false; t.haveS = false; return; }
    const Offset* o = OffsetOf(g_weapon); const V3 right = Cross(g_w.fwd, g_w.up);
    const V3 so = o ? g_w.fwd * o->s.x + right * o->s.y + g_w.up * o->s.z : V3{};
    t.A = Pos(r.n[H]) + Mul((g_w.sup + off + so) * RowLen(r.n[H]), Rot(r.n[H])); t.haveA = true; t.svec = g_w.sup + off + so - r.fwd * g_palm; t.haveS = true;
    const float dist = Len(CtlWorld(f, 0).p - t.A), reach = Len(t.A - l.sh0);
    const bool inReach = reach < l.reach * (t.att ? kReachRelease : 0.95f);   // preso: o ombro acompanha alem do alcance (mirar para o lado oposto cruza o corpo); so solta muito alem
    if (!t.att && dist < kAttachM * f.scale && inReach) {
        t.att = true; vr::Haptic(g_left ? 1 : 0, 0.5f, 0.05f);
        Log("Bracos: apoio preso (arma ID %d) a %.1f u do ponto | ombro->ponto %.0f de %.0f | ponto na mao da arma (%.1f %.1f %.1f)", g_weapon, dist, reach, l.reach, g_w.sup.x, g_w.sup.y, g_w.sup.z);
    } else if (t.att && (dist > kReleaseM * f.scale || !inReach)) TwoHandRelease(inReach ? "afastou a mao" : "braco nao alcanca", true, dist, reach, l.reach);
    t.w += (t.att ? dt : -dt) / kBlend; t.w = t.w < 0 ? 0 : t.w > 1 ? 1 : t.w;
    if (t.att && now - t.logT >= 2000 && t.logs < 150) {
        t.logT = now; ++t.logs; const V3 a1 = CtlWorld(f, 1).fwd;
        Log("Bracos: apoio preso | mao a %.1f u do ponto | ombro->ponto %.0f de %.0f | mira de duas maos %s, desvio da mira so da mao da arma %.1f graus", dist, reach, l.reach, t.aim ? "ligada" : "desligada",
            t.haveD ? std::acos(std::fmax(-1.f, std::fmin(1.f, Dot(a1, t.D)))) * 57.2958f : -1.f);
    }
}

// ---------------------------------------------------------------- fase 8g: feixe da lanterna na arma de duas maos
// Origem = ponto de apoio (vale tambem sem TwoHandWeapons e com a mao solta), direcao = cano. Guardado no espaco LOCAL do OpenXR (metros).
struct LampMount { bool ok; float pos[3], dir[3]; } g_mount{};
void CaptureLampMount(const Frame& f, V3 off, bool placed) {
    const Arm &l = g_arm[0], &r = g_arm[1]; if (!placed || l.alt) return;
    const Offset* o = OffsetOf(g_weapon); const V3 right = Cross(g_w.fwd, g_w.up);
    const V3 so = o ? g_w.fwd * o->s.x + right * o->s.y + g_w.up * o->s.z : V3{};
    V3 p = Pos(r.n[H]) + Mul((g_w.sup + off + so) * RowLen(r.n[H]), Rot(r.n[H])), d = Unit(Mul(g_w.fwd, Rot(r.n[H])), r.fwd);
    if (g_left) { p = g_neck + Reflect(p - g_neck); d = Reflect(d); }          // o que se ve e o modelo refletido
    const V3 right3{f.right[0], f.right[1], f.right[2]}, fw{f.fwd[0], f.fwd[1], f.fwd[2]}, up{f.up[0], f.up[1], f.up[2]};
    const float c = std::cos(-f.refYaw), s = std::sin(-f.refYaw);
    auto inv = [&](V3 w, float o3[3]) { const float x = Dot(w, right3), z = -Dot(w, fw); o3[0] = x * c - z * s; o3[1] = Dot(w, up); o3[2] = x * s + z * c; };   // inverso de Xr
    inv(p - V3{f.pos[0], f.pos[1], f.pos[2]}, g_mount.pos); for (int i = 0; i < 3; ++i) g_mount.pos[i] = g_mount.pos[i] / f.scale + f.refPos[i];
    inv(d, g_mount.dir); g_mount.ok = true;
}

// Tronco: ID 4 (base das claviculas) abaixo/atras da cabeca, virado para o yaw dela. Eixos do ID 2 no mundo (despejos da 7a): X cima, Y frente, Z esquerda.
bool SolveTorso(const Frame& f) {
    V3 hf = Xr(f, QRot(f.st.head.q, {0, 0, -1})), hu = Xr(f, QRot(f.st.head.q, {0, 1, 0}));
    V3 bf = hf - hu * hf.z; bf.z = 0; g_bf = bf = Unit(bf, {f.fwd[0], f.fwd[1], 0});          // estavel olhando para cima/baixo
    const V3 up{0, 0, 1}; g_neck = XrPos(f, f.st.head.p) - up * g_down - bf * g_back;
    if (!FindExtra(g_torso)) { static int l = 0; if (l++ < 3) Log("Bracos: tronco (ID 2) NAO encontrado"); return false; }
    ReadExtra(g_torso); Node *t = g_torso.n, *p = At(t->parent), *n3 = Find(t, 3), *n4 = Find(t, 4); if (!p || !n3 || !n4) return false;
    const M3 Rp = Rot(p), R{{up, bf, Cross(up, bf)}}; const float ps = RowLen(p); if (ps < 1e-3f) return false;
    V3 d = (g_neck - up * ((n3->l.t.x + n4->l.t.x) * ps * g_scale) - Pos(p)) * (1 / ps);
    PutExtra(g_torso, {ToQ(Mul(R, T(Rp))), {Dot(d, Rp.r[0]), Dot(d, Rp.r[1]), Dot(d, Rp.r[2])}, g_scale});
    return true;
}
// Hand=L: reflete o tronco (e com ele bracos, dedos e arma) no plano do corpo. Reflexao = escala negativa x rotacao: 0x536d50 multiplica as
// linhas por escala/|linha|, logo aceita escala < 0. SolveTorso desfaz isto antes de o IK ler qualquer matriz; entre um e outro o jogo
// ve o mundo refletido, e o tiro sai do cano visivel.
void MirrorTorso() {
    Node *t = g_torso.n, *p = At(t->parent); if (!p) return;
    const M3 Rp = Rot(p), R = Rot(t); const float ps = RowLen(p); if (ps < 1e-3f) return;
    const M3 S{{Reflect(R.r[0]) * -1.f, Reflect(R.r[1]) * -1.f, Reflect(R.r[2]) * -1.f}};
    const V3 d = (g_neck + Reflect(Pos(t) - g_neck) - Pos(p)) * (1 / ps);
    PutExtra(g_torso, {ToQ(Mul(S, T(Rp))), {Dot(d, Rp.r[0]), Dot(d, Rp.r[1]), Dot(d, Rp.r[2])}, -g_scale});
}

// ---------------------------------------------------------------- dedos
// Poses do proprio jogo (despejos da 7b), mao direita, IDs 28-42 = polegar, indicador, medio, anelar, minimo x 3 juntas:
// aberta = NoWeapon; fechada = segurando a faca. A esquerda (IDs 9-23) e o espelho: x e y do quaternion trocam de sinal.
const Q4 kOpen[15] = {
    {-0.711f, -0.035f, -0.226f, 0.664f}, {0.000f, 0.000f, 0.070f, 0.997f}, {0.000f, 0.000f, 0.000f, 1.000f},
    {0.005f, -0.034f, -0.069f, 0.997f}, {0.000f, 0.000f, -0.216f, 0.976f}, {0.000f, 0.000f, -0.087f, 0.996f},
    {0.018f, -0.054f, -0.109f, 0.992f}, {0.000f, 0.000f, -0.233f, 0.972f}, {0.000f, 0.000f, -0.100f, 0.995f},
    {-0.008f, -0.056f, -0.147f, 0.987f}, {0.000f, 0.000f, -0.100f, 0.995f}, {0.000f, 0.000f, -0.147f, 0.989f},
    {0.007f, -0.034f, -0.156f, 0.987f}, {0.000f, 0.000f, -0.117f, 0.993f}, {0.000f, 0.000f, -0.195f, 0.980f}};
const Q4 kFist[15] = {
    {-0.647f, 0.138f, -0.222f, 0.716f}, {0.000f, 0.000f, 0.183f, 0.983f}, {0.000f, 0.000f, 0.294f, 0.956f},
    {-0.001f, -0.035f, -0.233f, 0.972f}, {0.000f, 0.000f, -0.693f, 0.721f}, {0.000f, 0.000f, -0.642f, 0.767f},
    {-0.020f, 0.010f, -0.445f, 0.895f}, {0.000f, 0.000f, -0.680f, 0.733f}, {0.000f, 0.000f, -0.575f, 0.818f},
    {-0.027f, -0.049f, -0.480f, 0.875f}, {0.000f, 0.000f, -0.571f, 0.821f}, {0.000f, 0.000f, -0.610f, 0.792f},
    {-0.111f, -0.037f, -0.466f, 0.877f}, {0.000f, 0.000f, -0.692f, 0.722f}, {0.000f, 0.000f, -0.504f, 0.864f}};
struct Fingers { Extra e[15]; } g_fing[2];
int g_holdCtl = -1; float g_holdTilt = 50.0f / 57.29578f;   // fase 8c: controle que segura a lanterna
Q4 Nlerp(Q4 a, Q4 b, float t) {
    const float s = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -t : t, u = 1 - t;
    Q4 q{a.x * u + b.x * s, a.y * u + b.y * s, a.z * u + b.z * s, a.w * u + b.w * s}; const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return {q.x / n, q.y / n, q.z / n, q.w / n};
}
void UndoFingers(int h) { for (Extra& e : g_fing[h].e) UndoExtra(e); }
// Gatilho dobra o indicador; grip, os outros. Mao com arma: pose da animacao. Nao propaga: SolveArm faz isso logo depois.
void SolveFingers(Arm& a, const Frame& f) {
    const vr::HandPose& hp = Ctl(f, a.hand);
    if (!g_fingers || a.alt || !hp.valid || (a.hand == 1 && g_w.n)) { UndoFingers(a.hand); return; }
    for (int i = 0; i < 15; ++i) {
        Extra& e = g_fing[a.hand].e[i]; e.id = (a.hand ? 28 : 9) + i; if (!FindExtra(e)) continue;
        if (e.applied) {                                                        // so o giro e nosso; posicao e escala seguem a animacao
            if (memcmp(&e.n->l.q, &e.wrote.q, sizeof(Q4))) e.anim.q = e.n->l.q;
            e.anim.t = e.n->l.t; e.anim.s = e.n->l.s;
        } else e.anim = e.n->l;
        float v = i / 3 == 1 ? hp.trigger : hp.squeeze; v = v < 0 ? 0 : v > 1 ? 1 : v;
        if (g_holdCtl >= 0 && g_holdCtl == (g_left ? 1 - a.hand : a.hand)) v = i / 3 == 0 ? 0.55f : 0.88f;   // segurando a lanterna: punho em volta do cabo
        if (!a.hand) v += (1 - v) * g_tw.w;                                    // 7c: apoio preso na arma = punho fechado
        Local l = e.anim; l.q = Nlerp(kOpen[i], kFist[i], v); if (!a.hand) { l.q.x = -l.q.x; l.q.y = -l.q.y; }
        SetLocal(e.n, l); e.wrote = l; e.applied = true;
    }
}

void SolveArm(Arm& a, const Frame& f) {
    const vr::HandPose& hp = Ctl(f, a.hand);
    Node* par = At(a.n[C]->parent); if (!hp.valid || !par) { Undo(a); return; }
    const V3 up{0, 0, 1};
    const V3 bf = g_bf, out = Cross(bf, up) * a.side;
    // mao: posicao da palma (grip), direcao do controle (aim)
    Grip g = CtlWorld(f, a.hand); V3 F_ = g.fwd, U_ = g.up;
    if (a.hand == 0 && g_tw.haveA && g_tw.w > 0) g.p = g.p + (g_tw.A - g.p) * g_tw.w;                 // 7c: mao de apoio vai ao ponto da arma
    if (a.hand == 1 && g_w.n && AimBlend() > 0 && g_tw.haveS) {                // 7c: gira a arma (menor arco) para o ponto de encaixe ficar na linha mao da arma -> apoio; roll do controle da arma
        const float aw = AimBlend(); const V3 hf = g_w.fwd, hu = Perp(g_w.up, hf, {0, 0, 1}), sv = g_tw.svec;
        const V3 cur = F_ * Dot(sv, hf) + U_ * Dot(sv, hu) + Cross(F_, U_) * Dot(sv, Cross(hf, hu));   // onde o ponto cai com a mira so da mao da arma
        if (Len(cur) > 2) {
            const V3 c0 = cur * (1 / Len(cur)), ax = Cross(c0, g_tw.D); const float sn = Len(ax), cs = Dot(c0, g_tw.D);
            if (sn > 1e-4f) { const float an = std::atan2(sn, cs) * aw, co = std::cos(an), si = std::sin(an); const V3 k = ax * (1 / sn);
                auto rot = [&](V3 v) { return v * co + Cross(k, v) * si + k * (Dot(k, v) * (1 - co)); }; F_ = rot(F_); U_ = rot(U_); }
        }
    }
    float pc = std::cos(g_pitch), ps = std::sin(g_pitch); V3 df = F_ * pc + U_ * ps, du = U_ * pc - F_ * ps;
    const bool gun = a.hand == 1 && g_w.n; V3 hfwd = gun ? g_w.fwd : a.fwd, hup = Perp(gun ? g_w.up : a.up, hfwd, {0, 0, 1});
    // Fase 8c: mao com a lanterna. O furo do punho e o eixo mindinho->indicador (hup): ele vai para a direcao apontada (o feixe), e os dedos
    // (hfwd) apontam para o "cima" do controle. Assim o modelo e o feixe saem do punho, nao dos dedos.
    const bool holding = !gun && g_holdCtl >= 0 && g_holdCtl == (g_left ? 1 - a.hand : a.hand);
    // Rotacao propria (sem espelhar) da pose do controle em volta do eixo lateral da mao: 0 = mao como o controle (dedos para a frente, furo do punho
    // para cima, como o usuario segura); beta = inclina o furo do punho (e a lanterna) para a frente, os dedos descem. [Light] LampHandTilt (graus).
    const float cb = std::cos(g_holdTilt), sb = std::sin(g_holdTilt);
    const V3 tf = holding ? df * cb - du * sb : df, tu = holding ? du * cb + df * sb : du;
    M3 Bh{{hfwd, hup, Cross(hfwd, hup)}}, Bw{{tf, tu, Cross(tf, tu)}}, Rh = Mul(T(Bh), Bw);
    if (a.hand == 0 && g_tw.w > 0 && g_w.n && g_arm[1].applied && TwoHandPose(g_weapon)) {   // 7c: rotacao da mao de apoio como a animacao do jogo a poe na arma (sem torcer o punho)
        const M3 Ra_ = Mul(g_w.supR, Rot(g_arm[1].n[H]));
        Rh = FromQ(Nlerp(ToQ(Rh), ToQ(Ra_), g_tw.w));
    }
    const float ps0 = RowLen(par), cs = a.alt ? g_scale : a.anim[C].s, sc = ps0 * cs;   // escala acumulada abaixo da clavicula
    V3 hand = g.p - Mul(a.fwd * (g_palm * sc), Rh);
    // ombro e alcance
    // clavicula: no lugar dela no tronco, com o giro minimo que leva o osso para fora do corpo; o ombro sai dai
    const M3 Rp = Rot(par); const M3 Ra = Mul(FromQ(a.anim[C].q), Rp);
    M3 Rc; { const float cx = a.anim[U].t.x < 0 ? -1.f : 1.f; Rc.r[0] = out * cx; Rc.r[1] = Perp(Ra.r[1], Rc.r[0], Perp(Ra.r[2], Rc.r[0], up)); Rc.r[2] = Cross(Rc.r[0], Rc.r[1]); }
    const V3 sh0 = a.alt ? g_neck + out * (33 * sc) : Pos(par) + Mul(a.anim[C].t * ps0, Rp) + Mul(a.anim[U].t * sc, Rc);
    V3 sh = sh0;
    const float l1 = Len(a.anim[F].t) * sc * g_len, l2 = Len(a.anim[H].t) * sc * g_len; if (l1 < 1 || l2 < 1) { Undo(a); return; }
    a.sh0 = sh0; a.reach = l1 + l2;
    V3 to = hand - sh; float d = Len(to); V3 dir = Unit(to, bf);
    const float dmax = (l1 + l2) * kStretch, dmin = std::fabs(l1 - l2) + 0.05f * (l1 + l2);
    if (d > dmax) { sh = hand - dir * dmax; d = dmax; } else if (d < dmin) { sh = hand - dir * dmin; d = dmin; }   // a mao nunca sai do controle
    const float full = (l1 + l2) * 0.998f, st = d > full ? d / full : 1.0f, L1 = l1 * st, L2 = l2 * st;
    // cotovelo: lei dos cossenos, para baixo, um pouco para fora e para tras
    float c1 = (L1 * L1 + d * d - L2 * L2) / (2 * L1 * d); c1 = c1 > 1 ? 1 : c1 < -1 ? -1 : c1;
    V3 pole = Perp(up * -1.0f + out * 0.45f - bf * 0.35f, dir, out);
    V3 el = sh + dir * (L1 * c1) + pole * (L1 * std::sqrt(1 - c1 * c1));
    V3 d1 = Unit(el - sh, dir), d2 = Unit(hand - el, dir);
    const float ax = a.anim[F].t.x < 0 ? -1.f : 1.f;                           // osso aponta em +X ou -X
    M3 Ru, Rf; Ru.r[0] = d1 * ax;
    Ru.r[1] = Perp(d2 * ax, Ru.r[0], Perp(pole * -ax, Ru.r[0], up)) * -a.bend; Ru.r[2] = Cross(Ru.r[0], Ru.r[1]);
    Rf.r[0] = d2 * ax; Rf.r[2] = Ru.r[2]; Rf.r[1] = Cross(Rf.r[2], Rf.r[0]);
    // metade da torcao do punho vai para o antebraco (senao a malha do punho "torce" como papel de bala)
    { float tw = Wrap(TwistX(ToQ(Mul(Rh, T(Rf)))) - a.neutral) * 0.5f, c = std::cos(tw), s = std::sin(tw);
      M3 X{{{1, 0, 0}, {0, c, -s}, {0, s, c}}}; Rf = Mul(X, Rf); }
    V3 cp = sh - Mul(a.anim[U].t * sc, Rc), pd = (cp - Pos(par)) * (1 / ps0);
    Local n[Bones];
    n[C] = {ToQ(Mul(Rc, T(Rp))), {Dot(pd, Rp.r[0]), Dot(pd, Rp.r[1]), Dot(pd, Rp.r[2])}, cs};
    if (!a.alt && sh.x == sh0.x && sh.y == sh0.y && sh.z == sh0.z) n[C].t = a.anim[C].t;   // sem ombro deslocado: translacao original exata
    n[U] = {ToQ(Mul(Ru, T(Rc))), a.anim[U].t, a.anim[U].s};
    n[F] = {ToQ(Mul(Rf, T(Ru))), a.anim[F].t * (st * g_len), a.anim[F].s};
    n[H] = {ToQ(Mul(Rh, T(Rf))), a.anim[H].t * (st * g_len), a.anim[H].s};
    for (auto& l : n) if (!(std::fabs(l.q.x) + std::fabs(l.q.y) + std::fabs(l.q.z) + std::fabs(l.q.w) < 4) || !(Len(l.t) < 1e6f)) { Undo(a); return; }   // NaN
    for (int i = 0; i < Bones; ++i) { SetLocal(a.n[i], n[i]); a.wrote[i] = n[i]; }
    a.applied = true; Propagate(a.n[C], nullptr, 1);
    // conferencia: a mao tem de cair no controle (erro ~0) e o eixo dela na direcao do aim
    static ULONGLONG t[2]; static int logs[2]; ULONGLONG now = GetTickCount64();
    if (now - t[a.hand] >= 2000 && logs[a.hand] < 150) {
        t[a.hand] = now; ++logs[a.hand]; float e = Len(Pos(a.n[H]) - hand), k = Dot(Mul(hfwd, Rot(a.n[H])), df); if (k > 1) k = 1;
        Log("Bracos: %s erro %.2f u / %.2f graus | ombro->mao %.0f u (estica %.2f) | flags mao %04x | animacao reescreve a mao: %u sim, %u nao | arma ID %d", a.name, e, std::acos(k) * 57.2958f, d, st, a.n[H]->flags, a.clean, a.dirty, g_weapon);
        a.clean = a.dirty = 0;
    }
}

void Solve(const Frame& f) {
    g_mount.ok = false;
    if (!g_on || !g_have || !g_root) return;
    ULONGLONG now = GetTickCount64(); if (now - g_hookT > 200 || now - g_frameT > 200) return;
    if (!f.st.head.valid) return;
    if (g_canMirror) { static bool down = false; const bool k = (GetAsyncKeyState(VK_F6) & 0x8000) != 0; if (k && !down) { g_left = !g_left; Log("Bracos: F6, modelo %s | arma ID %d", g_left ? "REFLETIDO (esquerda)" : "NORMAL (direita)", g_weapon); } down = k; }
    __try {
        if (!SolveTorso(f)) return;
        for (Arm& a : g_arm) if (Resolve(a)) ReadAnim(a);
        UpdateWeapon();
        TwoHandPrep(f);
        { Arm &l = g_arm[0], &r = g_arm[1];                                   // mao da arma primeiro: o ponto de encaixe da mao de apoio depende dela
          if (r.found) { SolveFingers(r, f); SolveArm(r, f); }
          const bool placed = g_w.n && l.found && r.applied; const V3 off = placed ? WeaponOff(f) : V3{};
          TwoHandAttach(f, off, placed);
          if (l.found) { SolveFingers(l, f); SolveArm(l, f); }
          PlaceWeapon(off, placed);
          CaptureLampMount(f, off, placed); }
        // braco extra do jogo: recolhido a um ponto (o bit de esconder nao vale para malha com skinning), a menos que seja a reserva do esquerdo
        if (!(g_arm[0].found && g_arm[0].alt) && FindExtra(g_parked)) { ReadExtra(g_parked); Local l = g_parked.anim; l.s = 0.001f; PutExtra(g_parked, l); }
        if (g_left) MirrorTorso();
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { static int e = 0; if (++e <= 5) Log("Bracos: excecao no IK"); if (e > 50) { g_on = false; Log("Bracos: IK desligado (excecoes repetidas)"); } }
}

// ---------------------------------------------------------------- hooks
int g_curWeapon = -1; bool g_curShown = false; ULONGLONG g_curT = 0;
typedef void(__fastcall* Void_t)(void*, void*); Void_t o_Arms = nullptr, o_Barrel = nullptr;
void __fastcall H_Arms(void* self, void* edx) {
    o_Arms(self, edx);
    __try { BYTE* am = *(BYTE**)((BYTE*)self + 4); g_root = am ? *(Node**)(am + 0x10) : nullptr;
            if (am) { g_curWeapon = *(int*)(am + 0xa0); g_curShown = am[0x95] != 0; g_curT = GetTickCount64(); } } __except (EXCEPTION_EXECUTE_HANDLER) { g_root = nullptr; }
    g_hookT = GetTickCount64();
    if (g_have) { Frame f = g_f; vr::GetStereo(&f.st); Solve(f); }   // para a logica/tiro: pose mais nova, corpo do ultimo quadro
    melee::OnArmsUpdate();                                             // fase 12b: golpe pelo movimento (teste de acerto do jogo)
    armprobe::OnArmsUpdate(self);
}
// Origem do tiro. O jogo a leva ao longo do cano ate um plano do jogador; com a arma apontada de lado esse ponto foge para longe.
void RealMuzzle(void* self) {
    Arm& a = g_arm[1]; if (!g_on || !g_muzzle || !a.applied) return;
    __try {
        Node* s = *(Node**)((BYTE*)self + 0x28); if (!s || !*(void**)((BYTE*)self + 0x30)) return;
        Node* n = s; for (int i = 0; i < 16 && n && n != a.n[H] && n != g_w.n; ++i) n = n->parent == 0xFFFF ? nullptr : At(n->parent);
        if (n == a.n[H] || (n && n == g_w.n)) *(V3*)((BYTE*)self + 0x10) = Pos(s);                   // so a arma do jogador
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
void __fastcall H_Barrel(void* self, void* edx) { o_Barrel(self, edx); RealMuzzle(self); armprobe::OnBarrel(self, _ReturnAddress()); }

// No pendurado na arma empunhada pelo jogador?
bool OnWeapon(const Node* n) {
    for (int i = 0; i < 24 && n && g_w.n; ++i) { if (n == g_w.n) return true; n = n->parent == 0xFFFF ? nullptr : At(n->parent); }
    return false;
}
// Espingarda (CoCWeaponBallisticsShotgun::Fire, 0x4e9d60): as outras armas atiram na direcao do cano, mas ela espalha os chumbos em volta da
// direcao do pedido (+0x10), que o jogador preenche com o olhar. Troca pela do cano, ja normalizada, so na arma do jogador.
typedef void(__fastcall* Fire_t)(void*, void*, BYTE*); Fire_t o_Shotgun = nullptr;
void __fastcall H_Shotgun(void* self, void* edx, BYTE* req) {
    V3 look{}; bool put = false;
    __try {
        const Node *s = *(Node**)((BYTE*)self + 0x28), *t = *(Node**)((BYTE*)self + 0x30);
        if (g_on && g_arm[1].applied && req && req[0x24] && s && t && OnWeapon(s)) {
            V3& d = *(V3*)(req + 0x10); look = d; d = Unit(Pos(t) - Pos(s), look); put = true;
            static int k = 0; if (k++ < 40) Log("Bracos: espingarda, chumbos pelo cano (%.3f %.3f %.3f), olhar era (%.3f %.3f %.3f), diferenca %.1f graus", d.x, d.y, d.z, look.x, look.y, look.z,
                std::acos(std::fmax(-1.f, std::fmin(1.f, Dot(d, look)))) * 57.2958f);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    o_Shotgun(self, edx, req);
    if (put) *(V3*)(req + 0x10) = look;
}
// Rotacao de mundo de um no (0x5645f0): o jogo converte a matriz em quaternion supondo escala 1 e sem reflexao; com os bracos em escala 0,75 ou
// refletidos o resultado sai torto, e o clarao do tiro (0x4e75b0) e a fumaca o usam. Na arma: matriz normalizada e, se refletida, com o X
// invertido. O cano dos nos de clarao e o Z, que fica intacto.
typedef Q4*(__fastcall* NodeQ_t)(Node*, void*, Q4*); NodeQ_t o_NodeQ = nullptr;
Q4* __fastcall H_NodeQ(Node* n, void* edx, Q4* out) {
    __try {
        if (g_on && OnWeapon(n)) { M3 r = Rot(n); if (Dot(r.r[0], Cross(r.r[1], r.r[2])) < 0) r.r[0] = r.r[0] * -1.f; *out = ToQ(r); return out; }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return o_NodeQ(n, edx, out);
}

// Hand=L: malha refletida tem o sentido dos triangulos invertido. Skinning (0x4729c0): determinante dos ossos da paleta (3 linhas x 4
// colunas por osso em 0x78c0c0, montada logo antes do desenho). Malha rigida (0x471750): mundo em 0x6f6fd0, valido se 0x6f6eb5 == 0.
typedef void(__cdecl* Skin_t)(void*, void*, void*); Skin_t o_Skin = nullptr;
typedef void(__cdecl* Rigid_t)(void*, void*, int, int); Rigid_t o_Rigid = nullptr;
int g_draw = 0; unsigned g_seen[3], g_neg[3], g_own[3], g_cull[3];                        // g_draw: 1 = skinning, 2 = rigida, 0 = fora dos ganchos
float* const kPalette = (float*)0x78c0c0; const int kPalBones = 25;
void __cdecl H_Skin(void* d, void* m, void* b) { memset(kPalette, 0, kPalBones * 48); g_draw = 1; o_Skin(d, m, b); g_draw = 0; }
void __cdecl H_Rigid(void* d, void* m, int s, int x) { g_draw = 2; o_Rigid(d, m, s, x); g_draw = 0; }
float Det(const float* a, const float* b, const float* c) { return Dot({a[0], a[1], a[2]}, Cross({b[0], b[1], b[2]}, {c[0], c[1], c[2]})); }

const BYTE kSkin[] = {0x83, 0xec, 0x14, 0x53, 0x55, 0x56, 0x8b, 0x74, 0x24, 0x28, 0x57, 0x8b, 0xce, 0xe8, 0x9e, 0xa2};
const BYTE kRigid[] = {0x8b, 0x44, 0x24, 0x0c, 0x53, 0x55, 0x56, 0x8b, 0x74, 0x24, 0x10, 0x57, 0x50, 0x56, 0xe8, 0xed};
const BYTE kShotgun[] = {0x81, 0xec, 0xa8, 0x00, 0x00, 0x00, 0x53, 0x55, 0x56, 0x57, 0x8b, 0xf9, 0x8d, 0x4c, 0x24, 0x5c};
const BYTE kNodeQ[] = {0x56, 0x8b, 0x74, 0x24, 0x08, 0x83, 0xc1, 0x2a, 0x51, 0x8b, 0xce, 0xe8, 0xb0, 0x26, 0xfd, 0xff};
const BYTE kArms[] = {0x56, 0x8b, 0xf1, 0x8b, 0x0e, 0xe8, 0x76, 0x98, 0xff, 0xff, 0x8b, 0x4e, 0x04, 0x5e, 0xe9, 0x3d};
const BYTE kBarrel[] = {0x83, 0xec, 0x44, 0x57, 0x8b, 0xf9, 0x83, 0x7f, 0x28, 0x00, 0x75, 0x14, 0x6a, 0x5f, 0x68, 0x28};
const BYTE kProp[] = {0x83, 0xec, 0x40, 0x53, 0x8b, 0xd9, 0x66, 0x8b, 0x03, 0x66, 0x0f, 0xb6, 0x4c, 0x24, 0x48, 0x25};
float IniF(const char* ini, const char* k, float def) { char b[32]; GetPrivateProfileStringA("Arms", k, "", b, sizeof b, ini); return *b ? (float)atof(b) : def; }
}  // namespace

bool Enabled() { return g_on; }
bool LeftHanded() { return g_on ? g_left : g_iniLeft; }   // Q4: sem os bracos, o Hand do ini ainda vale para os controles
bool Adjusting() { return g_on && g_adj; }
void SetHold(int ctl) { g_holdCtl = ctl; }
bool LampRay(float pos[3], float dir[3]) {
    if (!g_on || !g_have || !g_mount.ok) return false; memcpy(pos, g_mount.pos, sizeof g_mount.pos); memcpy(dir, g_mount.dir, sizeof g_mount.dir); return true; }
int SupportHand() { return g_on && g_tw.att ? (g_left ? 1 : 0) : -1; }
int GunHand() { return g_on && g_w.n ? (g_left ? 0 : 1) : -1; }
bool CurrentWeapon(int* idx, bool* shown) {   // ArmsMain+0xa0 (indice em CoCWeapons) e +0x95 (arma erguida); false = sem leitura recente
    if (!g_curT || GetTickCount64() - g_curT > 500) return false; *idx = g_curWeapon; *shown = g_curShown; return true; }
int WeaponId() { return g_on && g_w.n ? g_weapon : -1; }
bool WeaponAxes(float rows[9], float pos[3]) {
    if (!g_on || !g_w.n) return false;
    __try { const M3 r = Rot(g_w.n); const V3 p = Pos(g_w.n); memcpy(rows, &r, 36); memcpy(pos, &p, 12); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool TwoHanded() { if (!g_on || !g_w.n) return false; const int id = g_weapon; return !(id == 50 || id == 51 || id == 56 || id == 69); }   // 50 revolver, 51 coltsemi, 56 pe de cabra, 69 faca
bool g_ownNow = false;
bool OwnDraw() { return g_ownNow; }
bool MirroredDraw() {
    g_ownNow = false;
    if (!g_canMirror) return false;
    bool neg = false, own = false; const float s3 = g_scale * g_scale * g_scale;   // own = malha na escala dos bracos: arma/mao nos dois modos
    if (g_draw == 1) { for (int i = 0; i < kPalBones && !neg; ++i) { const float* p = kPalette + i * 12; const float d = Det(p, p + 4, p + 8); neg = d < -1e-4f; own |= std::fabs(std::fabs(d) - s3) < 0.03f * s3; } }
    else if (!*(BYTE*)0x6f6eb5) { const float* w = (const float*)0x6f6fd0; const float d = Det(w, w + 4, w + 8); neg = d < -1e-4f; own = std::fabs(std::fabs(d) - s3) < 0.03f * s3; }
    g_ownNow = own;
    ++g_seen[g_draw]; if (own) ++g_own[g_draw]; if (neg) ++g_neg[g_draw];
    static ULONGLONG t = 0; static int k = 0; const ULONGLONG now = GetTickCount64();
    if (now - t >= 2000) {
        if (k++ < 600) Log("Bracos: desenhos (refletidos/total) skinning %u/%u, rigidos %u/%u, fora dos ganchos %u/%u | culling: trocado %u, NONE %u, falha ao ler %u | na escala dos bracos: skinning %u rigidos %u fora %u | %s | arma ID %d", g_neg[1], g_seen[1], g_neg[2], g_seen[2], g_neg[0], g_seen[0], g_cull[0], g_cull[1], g_cull[2],
            g_own[1], g_own[2], g_own[0], g_left ? "REFLETIDO" : "NORMAL", g_weapon);
        t = now; memset(g_seen, 0, sizeof g_seen); memset(g_neg, 0, sizeof g_neg); memset(g_cull, 0, sizeof g_cull); memset(g_own, 0, sizeof g_own);
    }
    return neg && g_draw;                                                       // fora dos ganchos so conta: o mundo em 0x6f6fd0 pode ser resto do desenho anterior
}
void CullResult(int r) { ++g_cull[r]; }
int DrawKind() { return g_draw; }
bool DrawHooks() { return g_canMirror; }
void Release() { if (!g_have) return; g_have = false; g_tw.att = false; g_tw.w = 0; g_tw.haveA = false; if (g_on) { __try { UndoExtra(g_held); UndoFingers(0); UndoFingers(1); for (Arm& a : g_arm) Undo(a); UndoExtra(g_parked); UndoExtra(g_torso); } __except (EXCEPTION_EXECUTE_HANDLER) {} } }
void OnFrame(const Frame& f) { if (!g_on) return; g_f = f; g_have = true; g_frameT = GetTickCount64(); Solve(g_f); }
void BeforeRender() { if (g_have) Solve(g_f); }

void Init(const char* ini, bool codeOk, bool vrOn) {
    g_on = codeOk && vrOn && GetPrivateProfileIntA("Arms", "Enable", 1, ini) != 0;
    g_down = IniF(ini, "ShoulderDown", 22); g_back = IniF(ini, "ShoulderBack", 14);
    g_scale = IniF(ini, "ScalePct", 75) / 100; if (!(g_scale > 0.2f && g_scale < 3)) g_scale = 0.75f;
    g_pitch = IniF(ini, "HandPitch", 0) / 57.29578f; g_palm = IniF(ini, "PalmOffset", 8);
    g_len = IniF(ini, "ArmLengthPct", 88) / 100; if (!(g_len > 0.5f && g_len < 2)) g_len = 0.88f;
    g_muzzle = (int)GetPrivateProfileIntA("Arms", "RealMuzzle", 1, ini);
    g_fingers = (int)GetPrivateProfileIntA("Arms", "Fingers", 1, ini); { char b[32]; GetPrivateProfileStringA("Light", "LampHandTilt", "", b, sizeof b, ini); g_holdTilt = (*b ? (float)atof(b) : 50.0f) / 57.29578f; }
    strncpy(g_iniPath, ini, sizeof g_iniPath - 1); g_adjKey = (int)GetPrivateProfileIntA("Arms", "AdjustKey", VK_F7, ini);
    for (Offset& o : g_offs) { char k[16], v[64]; V3 p; snprintf(k, sizeof k, "W%d", o.id); GetPrivateProfileStringA("ArmsGrip", k, "", v, sizeof v, ini);
        if (sscanf(v, "%f,%f,%f", &p.x, &p.y, &p.z) == 3 && Len(p) < 200) { o.o = p; Log("Bracos: ajuste %s = %s", k, v); } }
    for (Offset& o : g_offs) { char k[16], v[64]; V3 p; snprintf(k, sizeof k, "S%d", o.id); GetPrivateProfileStringA("ArmsGrip", k, "", v, sizeof v, ini);
        if (sscanf(v, "%f,%f,%f", &p.x, &p.y, &p.z) == 3 && Len(p) < 200) { o.s = p; Log("Bracos: ajuste %s = %s", k, v); } }
    g_tw.grip = GetPrivateProfileIntA("Arms", "TwoHandGrip", 1, ini) != 0; g_tw.aim = GetPrivateProfileIntA("Arms", "TwoHandAim", 1, ini) != 0; g_tw.key = (int)GetPrivateProfileIntA("Arms", "TwoHandKey", VK_F1, ini);
    { char b[64]; GetPrivateProfileStringA("Arms", "TwoHandPoseWeapons", "49", b, sizeof b, ini); g_tw.nposes = 0;
      for (char* c = b; *c && g_tw.nposes < 8;) { while (*c && (*c < '0' || *c > '9')) ++c; if (!*c) break; g_tw.poseIds[g_tw.nposes++] = atoi(c); while (*c >= '0' && *c <= '9') ++c; } }
    { char b[64]; GetPrivateProfileStringA("Arms", "TwoHandWeapons", "48,49,53", b, sizeof b, ini); g_tw.nids = 0;
      for (char* c = b; *c && g_tw.nids < 8;) { while (*c && (*c < '0' || *c > '9')) ++c; if (!*c) break; g_tw.ids[g_tw.nids++] = atoi(c); while (*c >= '0' && *c <= '9') ++c; } }
    Log("Bracos 7c: apoio por proximidade %s, mira de duas maos %s, tecla %d, armas (IDs de no) %d na lista, primeira %d", g_tw.grip ? "LIGADO" : "desligado", g_tw.aim ? "ligada" : "desligada", g_tw.key, g_tw.nids, g_tw.nids ? g_tw.ids[0] : -1);
    char h[8]; GetPrivateProfileStringA("Arms", "Hand", "R", h, sizeof h, ini);
    g_iniLeft = h[0] == 'L' || h[0] == 'l';
    if (g_on && memcmp((void*)0x564c80, kProp, sizeof kProp)) { Log("Bracos: prologo de 0x564c80 NAO confere, desligado"); g_on = false; }
    if (!g_on && !armprobe::Enabled()) { Log("Bracos nos controles: desligado | Hand=%s vale so para os controles", g_iniLeft ? "L" : "R"); return; }
    struct { DWORD va; const BYTE* p; size_t n; void* h; void** o; const char* name; } s[] = {
        {0x542850, kArms, sizeof kArms, (void*)H_Arms, (void**)&o_Arms, "CoCPlayerArms::Update"},
        {0x4ea5d0, kBarrel, sizeof kBarrel, (void*)H_Barrel, (void**)&o_Barrel, "WeaponBallistics::BarrelOrigin"},
        {0x4e9d60, kShotgun, sizeof kShotgun, (void*)H_Shotgun, (void**)&o_Shotgun, "WeaponBallisticsShotgun::Fire"},
        {0x5645f0, kNodeQ, sizeof kNodeQ, (void*)H_NodeQ, (void**)&o_NodeQ, "HfeNode::GetWorldRotation"}};
    for (int i = 0; i < 4; ++i) {
        MH_STATUS r = memcmp((void*)s[i].va, s[i].p, s[i].n) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)s[i].va, s[i].h, s[i].o);
        if (r == MH_OK) r = MH_EnableHook((void*)s[i].va);
        Log("Bracos: hook %s @0x%x -> %s", s[i].name, s[i].va, r == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(r));
        if (r != MH_OK && i == 0) g_on = false;
    }
    Log("Bracos nos controles (fase 7b): %s | ombro baixo %.0f tras %.0f | escala %.2f comprimento %.2f | HandPitch %.0f PalmOffset %.0f RealMuzzle %d Fingers %d", g_on ? "LIGADO" : "desligado (so a sonda)",
        g_down, g_back, g_scale, g_len, g_pitch * 57.29578f, g_palm, g_muzzle, g_fingers);
    if (g_on && (h[0] == 'L' || h[0] == 'l')) {                                 // sem os dois ganchos de desenho a malha sairia do avesso: fica destro
        MH_STATUS a = memcmp((void*)0x4729c0, kSkin, sizeof kSkin) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)0x4729c0, (void*)H_Skin, (void**)&o_Skin);
        MH_STATUS b = memcmp((void*)0x471750, kRigid, sizeof kRigid) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)0x471750, (void*)H_Rigid, (void**)&o_Rigid);
        if (a == MH_OK && b == MH_OK) { a = MH_EnableHook((void*)0x4729c0); b = MH_EnableHook((void*)0x471750); }
        g_left = g_canMirror = a == MH_OK && b == MH_OK;
        Log("Bracos: Hand=L (teste, modelo refletido): %s | desenho com skinning %s, rigido %s", g_left ? "LIGADO" : "NAO ligado, usando a direita", MH_StatusToString(a), MH_StatusToString(b));
    }
}
}  // namespace arms
