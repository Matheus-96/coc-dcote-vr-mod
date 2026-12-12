// arms.cpp - fase 7b: IK dos bracos. Enderecos e layout dos nos: docs/01, secao "Bracos do jogador".
// Convencao do jogo (conferida nos despejos da 7a): vetor linha, mundo = local x mundo do pai, matriz do quaternion = R padrao
// (0x5381e0), linhas = eixos do osso no mundo. O osso aponta no eixo X local; o cotovelo dobra so em Z.
#include <windows.h>
#include <MinHook.h>
#include "arms.h"
#include "armprobe.h"
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <intrin.h>

void Log(const char* fmt, ...);

namespace arms {
namespace {
// ---------------------------------------------------------------- configuracao
bool g_on = false;
float g_down = 22, g_back = 6;                   // base do pescoco em relacao a cabeca (u ~ cm); a largura dos ombros vem do modelo
float g_scale = 0.75f, g_pitch = 0, g_palm = 8;   // escala dos bracos, inclinacao extra (graus), punho->palma (u, antes da escala)
int g_muzzle = 1;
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
};
// Numeracao Biped: 5-8 e 24-27 (clavicula, braco, antebraco, mao), dedos 9-23 e 28-42 (polegar, indicador ... minimo, 3 juntas).
Arm g_arm[2] = {{"esquerdo", 0, -1, {5, 6, 7, 8}, 12, 21}, {"direito", 1, 1, {24, 25, 26, 27}, 31, 40}};
// Nos avulsos: tronco (ID 2, pai dos dois bracos: posicao, yaw e escala) e o braco extra do jogo (ID 313, estacionado a ~1,5 m a direita).
struct Extra { int id; Node* n; bool applied; Local anim, wrote; };
Extra g_torso{2}, g_parked{313}; V3 g_neck{}, g_bf{1, 0, 0};
Node* g_root = nullptr; ULONGLONG g_hookT = 0, g_frameT = 0; Frame g_f{}; bool g_have = false;
int g_weapon = -1; Node* g_wNode = nullptr; V3 g_wFwd{1, 0, 0};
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

// Arma em uso = filha da mao direita sem o bit 0x4 (escondido) e com 0x10 (ignora o escondido do pai). Direcao do cano no espaco da
// mao, medida uma vez por arma (o recuo e a recarga mexem a arma na mao; seguir isso quadro a quadro anularia a animacao).
V3 WeaponFwd(Arm& a) {
    Node* w = nullptr;
    for (unsigned i = a.n[H]->child, k = 0; i != 0xFFFF && k < 300; ++k) { Node* n = At(i); if (!n) break; if ((n->flags & 0x14) == 0x10) { w = n; break; } i = n->sibling; }
    if (w == g_wNode) return w ? g_wFwd : a.fwd;
    g_wNode = w; g_weapon = w ? w->id : -1; g_wFwd = a.fwd;
    if (w) {
        static const int mark[][2] = {{83, 84}, {87, 88}, {85, 86}, {103, 102}, {371, 372}};   // BarrelStart, BarrelTarget
        bool got = false;
        for (auto& m : mark) {
            Node *s = Find(w, m[0]), *t = Find(w, m[1]); if (!s || !t || Len(Pos(t) - Pos(s)) < 500) continue;
            V3 d = Mul(Unit(Pos(t) - Pos(s), {1, 0, 0}), T(Rot(a.n[H])));
            if (Dot(d, a.fwd) > 0.5f) { g_wFwd = d; got = true; }
            break;
        }
        static int l = 0; if (l++ < 60) Log("Bracos: arma no ID %d, cano na mao (%.3f %.3f %.3f)%s", w->id, g_wFwd.x, g_wFwd.y, g_wFwd.z, got ? "" : " (sem marcadores: usa a direcao dos dedos)");
    } else { static int l = 0; if (l++ < 60) Log("Bracos: sem arma na mao"); }
    return g_wFwd;
}

V3 Xr(const Frame& f, V3 v) {                                                  // mesma conta de XrToGame (cocvr.cpp)
    float c = std::cos(-f.refYaw), s = std::sin(-f.refYaw), x = v.x * c + v.z * s, z = -v.x * s + v.z * c;
    const V3 r{f.right[0], f.right[1], f.right[2]}, fw{f.fwd[0], f.fwd[1], f.fwd[2]}, u{f.up[0], f.up[1], f.up[2]};
    return r * x + fw * -z + u * v.y;
}
V3 XrPos(const Frame& f, const float p[3]) { return V3{f.pos[0], f.pos[1], f.pos[2]} + Xr(f, {p[0] - f.refPos[0], p[1] - f.refPos[1], p[2] - f.refPos[2]}) * f.scale; }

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

void SolveArm(Arm& a, const Frame& f) {
    const vr::HandPose& hp = f.st.hand[a.hand];
    Node* par = At(a.n[C]->parent); if (!hp.valid || !par) { Undo(a); return; }
    const V3 up{0, 0, 1};
    const V3 bf = g_bf, out = Cross(bf, up) * a.side;
    // mao: posicao da palma (grip), direcao do controle (aim)
    V3 F_ = Xr(f, QRot(hp.aimQ, {0, 0, -1})), U_ = Xr(f, QRot(hp.aimQ, {0, 1, 0}));
    float pc = std::cos(g_pitch), ps = std::sin(g_pitch); V3 df = F_ * pc + U_ * ps, du = U_ * pc - F_ * ps;
    V3 hfwd = a.hand == 1 ? WeaponFwd(a) : a.fwd, hup = Perp(a.up, hfwd, {0, 0, 1});
    M3 Bh{{hfwd, hup, Cross(hfwd, hup)}}, Bw{{df, du, Cross(df, du)}}, Rh = Mul(T(Bh), Bw);
    const float ps0 = RowLen(par), cs = a.alt ? g_scale : a.anim[C].s, sc = ps0 * cs;   // escala acumulada abaixo da clavicula
    V3 hand = XrPos(f, hp.p) - Mul(a.fwd * (g_palm * sc), Rh);
    // ombro e alcance
    // clavicula: no lugar dela no tronco, com o giro minimo que leva o osso para fora do corpo; o ombro sai dai
    const M3 Rp = Rot(par); M3 Ra; { const Q4 q = a.anim[C].q;
        Ra = {{{1 - 2 * (q.y * q.y + q.z * q.z), 2 * (q.x * q.y - q.z * q.w), 2 * (q.x * q.z + q.y * q.w)}, {2 * (q.x * q.y + q.z * q.w), 1 - 2 * (q.x * q.x + q.z * q.z), 2 * (q.y * q.z - q.x * q.w)},
               {2 * (q.x * q.z - q.y * q.w), 2 * (q.y * q.z + q.x * q.w), 1 - 2 * (q.x * q.x + q.y * q.y)}}}; Ra = Mul(Ra, Rp); }
    M3 Rc; { const float cx = a.anim[U].t.x < 0 ? -1.f : 1.f; Rc.r[0] = out * cx; Rc.r[1] = Perp(Ra.r[1], Rc.r[0], Perp(Ra.r[2], Rc.r[0], up)); Rc.r[2] = Cross(Rc.r[0], Rc.r[1]); }
    const V3 sh0 = a.alt ? g_neck + out * (33 * sc) : Pos(par) + Mul(a.anim[C].t * ps0, Rp) + Mul(a.anim[U].t * sc, Rc);
    V3 sh = sh0;
    const float l1 = Len(a.anim[F].t) * sc, l2 = Len(a.anim[H].t) * sc; if (l1 < 1 || l2 < 1) { Undo(a); return; }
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
    n[F] = {ToQ(Mul(Rf, T(Ru))), a.anim[F].t * st, a.anim[F].s};
    n[H] = {ToQ(Mul(Rh, T(Rf))), a.anim[H].t * st, a.anim[H].s};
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
    if (!g_on || !g_have || !g_root) return;
    ULONGLONG now = GetTickCount64(); if (now - g_hookT > 200 || now - g_frameT > 200) return;
    if (!f.st.head.valid) return;
    __try {
        if (!SolveTorso(f)) return;
        for (Arm& a : g_arm) if (Resolve(a)) { ReadAnim(a); SolveArm(a, f); }
        // braco extra do jogo: recolhido a um ponto (o bit de esconder nao vale para malha com skinning), a menos que seja a reserva do esquerdo
        if (!(g_arm[0].found && g_arm[0].alt) && FindExtra(g_parked)) { ReadExtra(g_parked); Local l = g_parked.anim; l.s = 0.001f; PutExtra(g_parked, l); }
    }
    __except (EXCEPTION_EXECUTE_HANDLER) { static int e = 0; if (++e <= 5) Log("Bracos: excecao no IK"); if (e > 50) { g_on = false; Log("Bracos: IK desligado (excecoes repetidas)"); } }
}

// ---------------------------------------------------------------- hooks
typedef void(__fastcall* Void_t)(void*, void*); Void_t o_Arms = nullptr, o_Barrel = nullptr;
void __fastcall H_Arms(void* self, void* edx) {
    o_Arms(self, edx);
    __try { BYTE* am = *(BYTE**)((BYTE*)self + 4); g_root = am ? *(Node**)(am + 0x10) : nullptr; } __except (EXCEPTION_EXECUTE_HANDLER) { g_root = nullptr; }
    g_hookT = GetTickCount64();
    if (g_have) { Frame f = g_f; vr::GetStereo(&f.st); Solve(f); }   // para a logica/tiro: pose mais nova, corpo do ultimo quadro
    armprobe::OnArmsUpdate(self);
}
// Origem do tiro. O jogo a leva ao longo do cano ate um plano do jogador; com a arma apontada de lado esse ponto foge para longe.
void RealMuzzle(void* self) {
    Arm& a = g_arm[1]; if (!g_on || !g_muzzle || !a.applied) return;
    __try {
        Node* s = *(Node**)((BYTE*)self + 0x28); if (!s || !*(void**)((BYTE*)self + 0x30)) return;
        Node* n = s; for (int i = 0; i < 16 && n && n != a.n[H]; ++i) n = n->parent == 0xFFFF ? nullptr : At(n->parent);
        if (n == a.n[H]) *(V3*)((BYTE*)self + 0x10) = Pos(s);                   // so a arma do jogador
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
}
void __fastcall H_Barrel(void* self, void* edx) { o_Barrel(self, edx); RealMuzzle(self); armprobe::OnBarrel(self, _ReturnAddress()); }

const BYTE kArms[] = {0x56, 0x8b, 0xf1, 0x8b, 0x0e, 0xe8, 0x76, 0x98, 0xff, 0xff, 0x8b, 0x4e, 0x04, 0x5e, 0xe9, 0x3d};
const BYTE kBarrel[] = {0x83, 0xec, 0x44, 0x57, 0x8b, 0xf9, 0x83, 0x7f, 0x28, 0x00, 0x75, 0x14, 0x6a, 0x5f, 0x68, 0x28};
const BYTE kProp[] = {0x83, 0xec, 0x40, 0x53, 0x8b, 0xd9, 0x66, 0x8b, 0x03, 0x66, 0x0f, 0xb6, 0x4c, 0x24, 0x48, 0x25};
float IniF(const char* ini, const char* k, float def) { char b[32]; GetPrivateProfileStringA("Arms", k, "", b, sizeof b, ini); return *b ? (float)atof(b) : def; }
}  // namespace

bool Enabled() { return g_on; }
void Release() { if (!g_have) return; g_have = false; if (g_on) { __try { for (Arm& a : g_arm) Undo(a); UndoExtra(g_parked); UndoExtra(g_torso); } __except (EXCEPTION_EXECUTE_HANDLER) {} } }
void OnFrame(const Frame& f) { if (!g_on) return; g_f = f; g_have = true; g_frameT = GetTickCount64(); Solve(g_f); }
void BeforeRender() { if (g_have) Solve(g_f); }

void Init(const char* ini, bool codeOk, bool vrOn) {
    g_on = codeOk && vrOn && GetPrivateProfileIntA("Arms", "Enable", 1, ini) != 0;
    g_down = IniF(ini, "ShoulderDown", 22); g_back = IniF(ini, "ShoulderBack", 6);
    g_scale = IniF(ini, "ScalePct", 75) / 100; if (!(g_scale > 0.2f && g_scale < 3)) g_scale = 0.75f;
    g_pitch = IniF(ini, "HandPitch", 0) / 57.29578f; g_palm = IniF(ini, "PalmOffset", 8);
    g_muzzle = (int)GetPrivateProfileIntA("Arms", "RealMuzzle", 1, ini);
    char h[8]; GetPrivateProfileStringA("Arms", "Hand", "R", h, sizeof h, ini);
    if (g_on && memcmp((void*)0x564c80, kProp, sizeof kProp)) { Log("Bracos: prologo de 0x564c80 NAO confere, desligado"); g_on = false; }
    if (!g_on && !armprobe::Enabled()) { Log("Bracos nos controles: desligado"); return; }
    struct { DWORD va; const BYTE* p; size_t n; void* h; void** o; const char* name; } s[] = {
        {0x542850, kArms, sizeof kArms, (void*)H_Arms, (void**)&o_Arms, "CoCPlayerArms::Update"},
        {0x4ea5d0, kBarrel, sizeof kBarrel, (void*)H_Barrel, (void**)&o_Barrel, "WeaponBallistics::BarrelOrigin"}};
    for (int i = 0; i < 2; ++i) {
        MH_STATUS r = memcmp((void*)s[i].va, s[i].p, s[i].n) ? MH_ERROR_UNSUPPORTED_FUNCTION : MH_CreateHook((void*)s[i].va, s[i].h, s[i].o);
        if (r == MH_OK) r = MH_EnableHook((void*)s[i].va);
        Log("Bracos: hook %s @0x%x -> %s", s[i].name, s[i].va, r == MH_ERROR_UNSUPPORTED_FUNCTION ? "prologo NAO confere" : MH_StatusToString(r));
        if (r != MH_OK && i == 0) g_on = false;
    }
    Log("Bracos nos controles (fase 7b): %s | ombro baixo %.0f tras %.0f | escala %.2f | HandPitch %.0f PalmOffset %.0f RealMuzzle %d", g_on ? "LIGADO" : "desligado (so a sonda)",
        g_down, g_back, g_scale, g_pitch * 57.29578f, g_palm, g_muzzle);
    if (g_on && (h[0] == 'L' || h[0] == 'l')) Log("Bracos: Hand=L (arma na mao esquerda) ainda NAO implementado; usando a direita");
}
}  // namespace arms
