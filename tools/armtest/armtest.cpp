// Teste offline do IK dos bracos: ossos do braco direito copiados do log da sonda 7a; o esquerdo e um espelho suposto.
#include "arms.cpp"
#include <cstdarg>
#include <cstdio>
void Log(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
static vr::Stereo g_s;
static int g_haptics = 0;
namespace vr { bool GetStereo(Stereo* o) { *o = g_s; return true; } void Haptic(int, float, float) { ++g_haptics; } }
namespace armprobe { bool Enabled() { return false; } void OnArmsUpdate(void*) {} void OnBarrel(void*, void*) {} }
namespace melee { void OnArmsUpdate() {} }
using namespace arms;
static void __fastcall Prop(Node* n, void*, int f) {          // 0x564c80: mundo = local x pai, recursivo
    Node* p = At(n->parent); M3 r = FromQ(n->l.q); float s = n->l.s; V3 t = n->l.t;
    for (auto& v : r.r) v = v * (s / Len(v));                // 0x536d50: linha x escala/|linha| (aceita negativa)
    if (p) { M3 pm{{{p->w[0], p->w[1], p->w[2]}, {p->w[4], p->w[5], p->w[6]}, {p->w[8], p->w[9], p->w[10]}}}; r = Mul(r, pm); t = Mul(t, pm) + Pos(p); }
    for (int i = 0; i < 3; ++i) { n->w[i * 4] = r.r[i].x; n->w[i * 4 + 1] = r.r[i].y; n->w[i * 4 + 2] = r.r[i].z; n->w[i * 4 + 3] = 0; }
    n->w[12] = t.x; n->w[13] = t.y; n->w[14] = t.z; n->w[15] = 1; n->flags &= ~0x1000;
    for (unsigned c = n->child; c != 0xFFFF; c = At(c)->sibling) Prop(At(c), nullptr, f);
}
static int g_n = 0;
static BYTE g_area[0x500000];
static int Add(int par, int id, Q4 q, V3 t, WORD fl = 9) {
    Node* n = At(g_n); memset(n, 0, sizeof *n); n->flags = fl; n->id = (WORD)id; n->parent = par < 0 ? 0xFFFF : (WORD)par; n->child = n->sibling = 0xFFFF;
    float k = 1 / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w); n->l = {{q.x * k, q.y * k, q.z * k, q.w * k}, t, 1};
    if (par >= 0) { n->sibling = At(par)->child; At(par)->child = (WORD)g_n; } return g_n++;
}
static const V3 kT[15] = {{5.6f, 3.3f, 6.1f}, {5.7f, 0.0f, 0.0f}, {3.6f, 0.0f, 0.0f}, {15.5f, -0.3f, 5.6f}, {4.2f, 0.0f, 0.0f}, {4.1f, 0.0f, 0.0f}, {15.2f, -1.4f, 1.8f}, {5.7f, 0.0f, 0.0f}, {4.5f, 0.0f, 0.0f}, {15.2f, -1.0f, -2.2f}, {4.0f, 0.0f, 0.0f}, {4.4f, 0.0f, 0.0f}, {13.7f, 0.4f, -5.7f}, {3.4f, 0.0f, 0.0f}, {3.3f, 0.0f, 0.0f}};
static void AddFingers(int hand, int first, float m) { for (int d = 0; d < 5; ++d) for (int j = 0, p = hand; j < 3; ++j) { int i = d * 3 + j; Q4 q = kOpen[i]; q.x *= m; q.y *= m; p = Add(p, first + i, q, {kT[i].x, kT[i].y, kT[i].z * m}); } }
static float QErr(Q4 a, Q4 b) { return 1 - fabsf(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w); }
// 0x536970 sobre a matriz crua, como o jogo faz (escala e reflexao incluidas)
static Q4* __fastcall GameQ(Node* n, void*, Q4* o) {
    const float* w = n->w; const float a = w[0], b = w[5], c = w[10]; float s;
    if (a + b + c >= 0) { s = sqrtf(a + b + c + 1); *o = {(w[9] - w[6]) * .5f / s, (w[2] - w[8]) * .5f / s, (w[4] - w[1]) * .5f / s, s * .5f}; }
    else if (c > a && c > b) { s = sqrtf(c - a - b + 1); *o = {(w[8] + w[2]) * .5f / s, (w[9] + w[6]) * .5f / s, s * .5f, (w[4] - w[1]) * .5f / s}; }
    else if (b > a) { s = sqrtf(b - a - c + 1); *o = {(w[4] + w[1]) * .5f / s, s * .5f, (w[9] + w[6]) * .5f / s, (w[2] - w[8]) * .5f / s}; }
    else { s = sqrtf(a - b - c + 1); *o = {s * .5f, (w[4] + w[1]) * .5f / s, (w[8] + w[2]) * .5f / s, (w[9] - w[6]) * .5f / s}; }
    return o;
}
static V3 g_shot; static void __fastcall FakeShot(void*, void*, BYTE* r) { g_shot = *(V3*)(r + 0x10); }
static float Ang(V3 a, V3 b) { return acosf(fmaxf(-1, fminf(1, Dot(Unit(a, {}), Unit(b, {}))))) * 57.3f; }
// Clarao e chumbos: eixo Z do no do cano (frente do clarao) pela conta do jogo e pela nossa; direcao que chega ao tiro da espingarda.
static float g_flash[2], g_pellet, g_npc; static double g_sum; static int g_cnt;
static void CheckShot(Node* s, Node* t, Node* other) {
    V3 z{s->w[8], s->w[9], s->w[10]}; Q4 q; GameQ(s, nullptr, &q); float e = Ang(FromQ(q).r[2], z); g_sum += e; ++g_cnt; g_flash[0] = fmaxf(g_flash[0], e);
    H_NodeQ(s, nullptr, &q); g_flash[1] = fmaxf(g_flash[1], Ang(FromQ(q).r[2], z) + 100 * fabsf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w - 1));
    BYTE self[0x50] = {}, req[0x30] = {}; const V3 look{.6f, .8f, 0}; *(Node**)(self + 0x28) = s; *(Node**)(self + 0x30) = t; req[0x24] = 1; *(V3*)(req + 0x10) = look;
    H_Shotgun(self, nullptr, req); g_pellet = fmaxf(g_pellet, Ang(g_shot, Pos(t) - Pos(s)) + 1000 * Len(*(V3*)(req + 0x10) - look));
    *(Node**)(self + 0x28) = other; H_Shotgun(self, nullptr, req); g_npc = fmaxf(g_npc, Len(g_shot - look));          // arma de NPC: pedido intacto
}
int main() {
    o_NodeQ = GameQ; o_Shotgun = FakeShot;
    // o exe fica em 0x400000 e g_area cobre 0x564c80 e 0x8a6768
    if ((DWORD)g_area > 0x560000 || (DWORD)g_area + sizeof g_area < 0x8b0000) { printf("area em %p nao cobre os enderecos\n", g_area); return 2; }
    DWORD old; if (!VirtualProtect((void*)0x564000, 0x1000, PAGE_EXECUTE_READWRITE, &old)) { puts("VirtualProtect"); return 2; }
    static BYTE reg[4 + 200 * 0x6d]; *(BYTE**)0x8a6768 = reg; BYTE* j = (BYTE*)0x564c80; j[0] = 0xe9; *(int*)(j + 1) = (int)((BYTE*)Prop - (j + 5));
    int root = Add(-1, 1, {0.006f, -0.048f, 0.737f, 0.675f}, {1000, 2000, 140}, 5), n2 = Add(root, 2, {.5f, .5f, .5f, .5f}, {0, 0, 0}), n4 = Add(Add(n2, 3, {0, 0, 0, 1}, {8.8f, 0, 0}), 4, {0, 0, 0, 1}, {3.9f, 0, 0});
    int c1 = Add(n4, 24, {.462f, 0, -.887f, 0}, {0, 0, -2.4f}), u1 = Add(c1, 25, {-.147f, .428f, .262f, .852f}, {30.7f, 0, 0}), f1 = Add(u1, 26, {0, 0, .432f, .902f}, {56.2f, 0, 0}), h1 = Add(f1, 27, {-.637f, .058f, -.225f, .735f}, {39.7f, 0, 0});
    AddFingers(h1, 28, 1);
    int w = Add(h1, 50, {-.769f, -.025f, -.018f, .639f}, {21.7f, 3.8f, 7.8f}, 0x11), bs = Add(w, 83, {0, -.707f, 0, .707f}, {10.2f, 9.9f, 1.1f}), bt = Add(w, 84, {0, -.707f, 0, .707f}, {2111.2f, 23.2f, -3.4f});
    int c0 = Add(n4, 5, {-.462f, 0, -.887f, 0}, {0, 0, 2.4f}), u0 = Add(c0, 6, {.147f, -.428f, .262f, .852f}, {30.7f, 0, 0}), f0 = Add(u0, 7, {0, 0, .432f, .902f}, {56.2f, 0, 0}), h0 = Add(f0, 8, {.637f, -.058f, -.225f, .735f}, {39.7f, 0, 0});
    AddFingers(h0, 9, -1);
    int rf = Add(h0, 53, {.066f, .817f, .572f, .027f}, {151.8f, -3.6f, -19.6f}, 0x15), rs = Add(rf, 89, {0, 0, 0, 1}, {140, 9, 3}), re = Add(rf, 90, {0, 0, 0, 1}, {-1750, 60, -90});
    int pk = Add(root, 313, {.945f, -.031f, .095f, .312f}, {-28.6f, -3.6f, .1f}), pe = Add(pk, 314, {.443f, .05f, -.04f, .894f}, {-12.6f, 0, 0}); pe = Add(Add(pe, 315, {0, 0, .143f, .99f}, {-54.2f, 0, 0}), 316, {.587f, .011f, -.008f, .809f}, {-55, 0, 0});
    Prop(At(root), nullptr, 1); static Node before[200]; memcpy(before, At(0), g_n * sizeof(Node)); int moved = 0;
    OffsetOf(50)->o = {5, -3, -15}; OffsetOf(53)->o = {-4, 2, 8};
    g_on = true; g_root = At(root); int bad = 0; float worstP = 0, worstA = 0, worstS = 0; srand(1);
    auto rnd = [](float a, float b) { return a + (b - a) * rand() / RAND_MAX; };
    for (int it = 0; it < 20000; ++it) {
        g_scale = it % 3 == 0 ? 0.65f : 1; Frame f{}; float y = rnd(-3, 3); f.fwd[0] = cosf(y); f.fwd[1] = sinf(y); f.right[0] = sinf(y); f.right[1] = -cosf(y); f.up[2] = 1; f.pos[0] = 1000; f.pos[1] = 2000; f.pos[2] = 175; f.scale = 100; f.refYaw = rnd(-3, 3);
        f.st.head = {{0, 0, 0, 1}, {0, 0, 0}, true};
        // maos a ate 70 cm da cabeca, no lado certo e a frente; controles com rotacao qualquer moderada
        for (int h = 0; h < 2; ++h) { auto& p = f.st.hand[h]; p.p[0] = rnd(-.6f, .6f); p.p[1] = rnd(-.7f, .3f); p.p[2] = rnd(-.8f, .3f); Q4 q{rnd(-.6f, .6f), rnd(-.6f, .6f), rnd(-.6f, .6f), 1}; float k = 1 / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + 1); p.aimQ[0] = q.x * k; p.aimQ[1] = q.y * k; p.aimQ[2] = q.z * k; p.aimQ[3] = k; p.valid = true; }
        for (int h = 0; h < 2; ++h) { f.st.hand[h].trigger = it % 2 ? 1.f : 0.f; f.st.hand[h].squeeze = it % 5 == 0 ? 1.f : 0.f; }
        At(w)->flags = it % 7 < 3 ? 0x15 : 0x11; const bool rifle = it % 7 == 1, armed = it % 7 >= 3 || rifle; At(rf)->flags = rifle ? 0x11 : 0x15;
        g_hookT = GetTickCount64(); OnFrame(f);
        for (int i = 0; i < 15; ++i) {
            const bool shut = i / 3 == 1 ? it % 2 : it % 5 == 0; Q4 r = shut ? kFist[i] : kOpen[i], l{-r.x, -r.y, r.z, r.w};
            if (QErr(Find(At(h0), 9 + i)->l.q, l) > 1e-3f || QErr(Find(At(h1), 28 + i)->l.q, armed ? kOpen[i] : r) > 1e-3f) ++bad;
        }
        V3 neck = XrPos(f, f.st.head.p) - V3{0, 0, g_down} - g_bf * g_back; if (Len(Pos(At(n4)) - neck) > .05f || Len(Pos(At(pe)) - Pos(At(pk))) > 1) ++bad;
        for (int h = 0; h < 2; ++h) {
            Arm& a = g_arm[h]; if (!a.applied) { ++bad; continue; }
            V3 ax = Xr(f, QRot(f.st.hand[h].aimQ, {0, 0, -1})), uu = Xr(f, QRot(f.st.hand[h].aimQ, {0, 1, 0}));
            V3 palm = Pos(a.n[H]) + Mul(a.fwd * (g_palm * g_scale), Rot(a.n[H])); worstP = fmaxf(worstP, Len(palm - XrPos(f, f.st.hand[h].p)));
            V3 dir = h && armed ? Unit(Pos(At(rifle ? re : bt)) - Pos(At(rifle ? rs : bs)), {}) : Mul(a.fwd, Rot(a.n[H])); worstA = fmaxf(worstA, acosf(fminf(1, Dot(dir, ax))) * 57.3f);
            // cima: sem arma, o dos dedos; com arma, o do tronco na pose original (before), perpendicular ao cano
            V3 u0 = a.up; if (h && armed) u0 = Perp(Mul(Rot(&before[n2]).r[0], T(Rot(&before[h1]))), Mul(dir, T(Rot(a.n[H]))), {});
            if (Dot(Mul(u0, Rot(a.n[H])), uu) < 0.98f) ++bad;
            if (h && armed) {   // relacao mao direita -> rifle igual a da pose original, na escala
                V3 x = Mul(Pos(At(rifle ? rs : bs)) - Pos(a.n[H]), T(Rot(a.n[H]))) * (1 / g_scale), y = Mul(Pos(&before[rifle ? rs : bs]) - Pos(&before[h1]), T(Rot(&before[h1])));
                const V3 fw = Mul(dir, T(Rot(a.n[H]))), o = rifle ? V3{-4, 2, 8} : V3{5, -3, -15}; y = y + fw * o.x + Cross(fw, u0) * o.y + u0 * o.z;
                if (Len(x - y) > 0.1f) ++bad;
            }
            float l1 = Len(Pos(a.n[F]) - Pos(a.n[U])) / g_scale; worstS = fmaxf(worstS, l1 / 56.2f / g_len);
            V3 fa = Mul(Unit(Pos(a.n[H]) - Pos(a.n[F]), {}), T(Rot(a.n[U]))); if (fa.y > 0.01f || fabsf(fa.z) > 0.01f) ++bad;   // dobra so em Z, no sentido do jogo
            V3 cl = Unit(Pos(a.n[U]) - Pos(a.n[C]), {}); if (fabsf(cl.z) > .01f || Dot(cl, Cross(g_bf, {0, 0, 1})) * a.side < .99f) ++bad;
            if (memcmp(&a.n[C]->l.t, &before[h ? c1 : c0].l.t, sizeof(V3))) ++moved;       // so quando a mao passa do alcance
        }
    }
    printf("posicao max %.3f u | cano/frente max %.3f graus | estica max %.3f | casos ruins %d | ombro deslocado em %d de 40000\n", worstP, worstA, worstS, bad, moved);
    // Hand=L: mesmo registro, tronco refletido. Arma no controle ESQUERDO, cano no aim dele, arvore refletida (det < 0) e sem acumular erro.
    float lp = 0, la = 0, lu = 0; int lbad = 0; g_left = true; At(w)->flags = 0x11; At(rf)->flags = 0x15; g_w = {}; UndoExtra(g_held);
    for (int it = 0; it < 20000; ++it) {
        if (it % 5000 == 2500) { At(w)->flags = 0x15; At(rf)->flags = 0x11; } if (it % 5000 == 0) { At(w)->flags = 0x11; At(rf)->flags = 0x15; }
        const bool rifle = it % 5000 >= 2500; Frame f{}; float y = rnd(-3, 3); f.fwd[0] = cosf(y); f.fwd[1] = sinf(y); f.right[0] = sinf(y); f.right[1] = -cosf(y); f.up[2] = 1; f.pos[0] = 1000; f.pos[1] = 2000; f.pos[2] = 175; f.scale = 100; f.refYaw = rnd(-3, 3);
        const float hy = rnd(-1, 1); f.st.head = {{0, sinf(hy), 0, cosf(hy)}, {rnd(-.3f, .3f), 0, rnd(-.3f, .3f)}, true};
        for (int h = 0; h < 2; ++h) { auto& p = f.st.hand[h]; p.p[0] = rnd(-.6f, .6f); p.p[1] = rnd(-.7f, .3f); p.p[2] = rnd(-.8f, .3f); Q4 q{rnd(-.6f, .6f), rnd(-.6f, .6f), rnd(-.6f, .6f), 1}; float k = 1 / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + 1); p.aimQ[0] = q.x * k; p.aimQ[1] = q.y * k; p.aimQ[2] = q.z * k; p.aimQ[3] = k; p.valid = true; }
        g_hookT = GetTickCount64(); OnFrame(f); Prop(At(root), nullptr, 1);                 // o jogo repropaga a partir dos locais
        if (!rifle) CheckShot(At(bs), At(bt), At(pe));
        for (int h = 0; h < 2; ++h) {
            Arm& a = g_arm[h]; const int c = 1 - h; if (!a.applied) { ++lbad; continue; }
            auto V = [](const Node* n, V3 v) { return V3{v.x * n->w[0] + v.y * n->w[4] + v.z * n->w[8], v.x * n->w[1] + v.y * n->w[5] + v.z * n->w[9], v.x * n->w[2] + v.y * n->w[6] + v.z * n->w[10]}; };
            const V3 ax = Xr(f, QRot(f.st.hand[c].aimQ, {0, 0, -1})), uu = Xr(f, QRot(f.st.hand[c].aimQ, {0, 1, 0}));
            lp = fmaxf(lp, Len(Pos(a.n[H]) + V(a.n[H], a.fwd * g_palm) - XrPos(f, f.st.hand[c].p)));
            const V3 dir = h ? Unit(Pos(At(rifle ? re : bt)) - Pos(At(rifle ? rs : bs)), {}) : Unit(V(a.n[H], a.fwd), {}); la = fmaxf(la, acosf(fminf(1, Dot(dir, ax))) * 57.3f);
            if (!h) lu = fmaxf(lu, acosf(fminf(1, Dot(Unit(V(a.n[H], a.up), {}), uu))) * 57.3f);
            const float* m = a.n[H]->w; if (Det(m, m + 4, m + 8) > -.1f) ++lbad;
            if (Dot(Pos(a.n[U]) - Pos(a.n[C]), Cross(g_bf, {0, 0, 1})) * -a.side < 1) ++lbad;    // braco do modelo aparece do outro lado do corpo
        }
    }
    printf("Hand=L: posicao max %.3f u | cano/frente max %.3f graus | cima max %.3f | casos ruins %d\n", lp, la, lu, lbad);
    printf("Hand=L: clarao fora do cano: conta do jogo media %.0f max %.0f graus, corrigida max %.3f | chumbos x cano max %.3f graus | NPC alterado %.4f\n", g_sum / g_cnt, g_flash[0], g_flash[1], g_pellet, g_npc);
    if (g_flash[1] > .2f || g_pellet > .2f || g_npc > 0) ++bad;
    // Hand=R, escala 0,75
    g_left = false; g_scale = .75f; g_flash[0] = g_flash[1] = g_pellet = 0; g_sum = 0; g_cnt = 0; At(w)->flags = 0x11; At(rf)->flags = 0x15;
    for (int it = 0; it < 5000; ++it) {
        Frame f{}; float y = rnd(-3, 3); f.fwd[0] = cosf(y); f.fwd[1] = sinf(y); f.right[0] = sinf(y); f.right[1] = -cosf(y); f.up[2] = 1; f.pos[2] = 175; f.scale = 100; f.refYaw = rnd(-3, 3); f.st.head = {{0, 0, 0, 1}, {0, 0, 0}, true};
        for (auto& p : f.st.hand) { p.p[0] = .2f; p.p[1] = -.3f; p.p[2] = -.4f; Q4 q{rnd(-.6f, .6f), rnd(-.6f, .6f), rnd(-.6f, .6f), 1}; float k = 1 / std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + 1); p.aimQ[0] = q.x * k; p.aimQ[1] = q.y * k; p.aimQ[2] = q.z * k; p.aimQ[3] = k; p.valid = true; }
        g_hookT = GetTickCount64(); OnFrame(f); Prop(At(root), nullptr, 1); CheckShot(At(bs), At(bt), At(pe));
    }
    printf("Hand=R: clarao fora do cano: conta do jogo media %.0f max %.0f graus, corrigida max %.3f | chumbos x cano max %.3f graus\n", g_sum / g_cnt, g_flash[0], g_flash[1], g_pellet);
    if (g_flash[1] > .2f || g_pellet > .2f) ++bad;
    // Fase 7c: mao de apoio na espingarda (ID 48), Hand=R e Hand=L. Controles fixos; o de apoio vai e volta do ponto de encaixe.
    int tbad = 0;
    for (int mode = 0; mode < 2; ++mode) {
        UndoExtra(g_held); g_left = mode == 1; g_scale = .75f; At(w)->id = 48; At(w)->flags = 0x11; At(rf)->flags = 0x15; g_w = {}; UndoExtra(g_held); g_tw = {}; g_tw.nids = 1; g_tw.ids[0] = 48; g_tw.aim = false; g_tw.key = 0; g_tw.poseIds[0] = 48; g_tw.nposes = 1;
        Frame f{}; f.fwd[1] = 1; f.right[0] = 1; f.up[2] = 1; f.pos[0] = 1000; f.pos[1] = 2000; f.pos[2] = 175; f.scale = 100; f.st.head = {{0, 0, 0, 1}, {0, 0, 0}, true};
        auto put = [&](int ctl, V3 m) {                                      // m = ponto no mundo do modelo; o controle fisico e a imagem refletida em Hand=L
            if (g_left) m = g_neck + Reflect(m - g_neck);
            const V3 d = m - V3{f.pos[0], f.pos[1], f.pos[2]}; auto& p = f.st.hand[ctl]; p.p[0] = Dot(d, {1, 0, 0}) / 100; p.p[1] = Dot(d, {0, 0, 1}) / 100; p.p[2] = -Dot(d, {0, 1, 0}) / 100;
            p.aimQ[0] = p.aimQ[1] = p.aimQ[2] = 0; p.aimQ[3] = 1; p.valid = true; };
        auto step = [&](int n) { for (int i = 0; i < n; ++i) { g_hookT = GetTickCount64(); OnFrame(f); Prop(At(root), nullptr, 1); Sleep(6); } };
        const int gunC = g_left ? 0 : 1, supC = 1 - gunC;                    // controle fisico de cada papel
        auto gunPt = [&]() { return V3{f.pos[0] + 12, f.pos[1] + 30, f.pos[2] - 32}; };
        put(gunC, gunPt()); put(supC, gunPt() + V3{-60, 30, 0}); step(2); put(gunC, gunPt()); put(supC, gunPt() + V3{-60, 30, 0}); step(3); Sleep(400); step(5);
        const bool settled = g_w.settled; if (!settled) { puts("7c: arma nao assentou"); ++tbad; }
        const int sv = SupportHand(); if (g_tw.att || sv != -1) { puts("7c: preso sem estar perto"); ++tbad; }
        // perto: 8 cm do ponto de encaixe
        V3 A = g_tw.A; put(supC, A + V3{0, 0, 8}); step(3); const bool att = g_tw.att;
        printf("7c[%s]: ponto de encaixe (%.1f %.1f %.1f) controle em %.1f %.1f %.1f | alcance %.0f de %.0f | preso %d\n", g_left ? "L" : "R", A.x, A.y, A.z, A.x, A.y, A.z + 8, Len(A - g_arm[0].sh0), g_arm[0].reach, att);
        if (!att) ++tbad; else {
            if (SupportHand() != (g_left ? 1 : 0)) { puts("7c: SupportHand errado"); ++tbad; }
            step(40); if (g_tw.w < .99f) { puts("7c: mistura nao chegou a 1"); ++tbad; }
            const V3 A2 = g_tw.A; Arm &l = g_arm[0], &r = g_arm[1];
            // no mundo fisico (o modelo e refletido em Hand=L): posicoes e direcoes com a matriz crua dos nos
            auto V = [](const Node* n, V3 v) { return V3{v.x * n->w[0] + v.y * n->w[4] + v.z * n->w[8], v.x * n->w[1] + v.y * n->w[5] + v.z * n->w[9], v.x * n->w[2] + v.y * n->w[6] + v.z * n->w[10]}; };
            auto Pp = [&](int c) { return XrPos(f, f.st.hand[c].p); }; auto Dp = [&](int c) { return Xr(f, QRot(f.st.hand[c].aimQ, {0, 0, -1})); };
            auto Ph = [&](const V3 m) { return g_left ? g_neck + Reflect(m - g_neck) : m; };
            auto palm = [&](const Arm& a) { return Pos(a.n[H]) + V(a.n[H], a.fwd * g_palm); };
            auto ang = [](V3 a, V3 b) { return acosf(fminf(1, Dot(Unit(a, {}), Unit(b, {})))) * 57.3f; };
            const float ePalm = Len(palm(l) - Ph(A2)), eGun = Len(palm(r) - Pp(gunC)), e1 = ang(Unit(Pos(At(bt)) - Pos(At(bs)), {}), Dp(gunC));
            printf("7c[%s]: mao de apoio x ponto %.3f u | mao da arma x controle %.3f u | cano x controle da arma (mira so da mao da arma) %.3f graus\n", g_left ? "L" : "R", ePalm, eGun, e1);
            if (ePalm > .2f || eGun > .2f || e1 > .2f) ++tbad;
            { Q4 fq = Find(At(h0), 9 + 4)->l.q; Q4 want_q = kFist[4]; want_q.x = -want_q.x; want_q.y = -want_q.y; if (QErr(fq, want_q) > 1e-3f) { puts("7c: punho nao fechou"); ++tbad; } }
            { const M3 want = Mul(g_w.supR, Rot(r.n[H])), got = Rot(l.n[H]); const float c = (got.r[0].x * want.r[0].x + got.r[0].y * want.r[0].y + got.r[0].z * want.r[0].z + got.r[1].x * want.r[1].x + got.r[1].y * want.r[1].y + got.r[1].z * want.r[1].z + got.r[2].x * want.r[2].x + got.r[2].y * want.r[2].y + got.r[2].z * want.r[2].z - 1) / 2;
              const float an = acosf(fmaxf(-1, fminf(1, c))) * 57.3f; if (g_left) { /* tronco refletido: compara so no modo R */ } else { printf("7c[R]: rotacao da mao de apoio x animacao do jogo %.3f graus\n", an); if (an > .5f) ++tbad; } }
            // mira de duas maos: ligada com a mao presa, o cano vai da mao da arma ao controle de apoio
            g_tw.aim = true; step(1); { const float e3 = ang(g_tw.A - CtlWorld(f, 1).p, CtlWorld(f, 0).p - CtlWorld(f, 1).p);
              printf("7c[%s]: mira de duas maos: ponto de encaixe x (mao da arma -> apoio) %.3f graus\n", g_left ? "L" : "R", e3); if (e3 > .5f) ++tbad; }
            auto mount = [&](const char* w8) {                                 // 8g: feixe exportado x cano e ponto de apoio visiveis
                float p[3], d[3]; if (!LampRay(p, d)) { puts("8g: sem feixe"); ++tbad; return; }
                V3 wp = XrPos(f, p), wd = Xr(f, {d[0], d[1], d[2]}), a = g_tw.A, bar = Pos(At(bt)) - Pos(At(bs));
                if (g_left) a = g_neck + Reflect(a - g_neck);   // os nos (cano) ja estao refletidos; A nao
                const float eP = Len(wp - a), eD = ang(wd, Unit(bar, {}));
                printf("8g[%s] %s: origem x apoio %.3f u | direcao x cano %.3f graus\n", g_left ? "L" : "R", w8, eP, eD); if (eP > .2f || eD > .2f) ++tbad; };
            mount("preso, mira de duas maos");
            step(60); if (!g_tw.att) { puts("7c: com a mira de duas maos ligada soltou sozinho (oscila)"); ++tbad; }
            g_tw.aim = false; step(3); if (!g_tw.att) { puts("7c: soltou ao ligar/desligar a mira"); ++tbad; }
            // histerese: a 15 cm continua preso; a 30 cm solta
            put(supC, A2 + V3{0, 0, 15}); step(3); if (!g_tw.att) { puts("7c: soltou a 15 cm (histerese)"); ++tbad; }
            put(supC, A2 + V3{0, 0, 30}); step(3); if (g_tw.att || SupportHand() != -1) { puts("7c: nao soltou a 30 cm"); ++tbad; }
            step(40); if (g_tw.w > .001f) { puts("7c: mistura nao voltou a 0"); ++tbad; }
            const float eAim2 = ang(Unit(Pos(At(bt)) - Pos(At(bs)), {}), Dp(gunC)), ePalmL = Len(palm(l) - Pp(supC));
            printf("7c[%s]: solta: cano x controle da arma %.3f graus | mao de apoio x controle %.3f u\n", g_left ? "L" : "R", eAim2, ePalmL);
            if (eAim2 > .2f || ePalmL > .2f) ++tbad;
            mount("solto");
            // prende de novo
            put(supC, A2 + V3{0, 0, 8}); step(3); if (!g_tw.att) { puts("7c: nao prendeu de novo"); ++tbad; }
            // mirar para o lado oposto da mao da arma (o braco de apoio cruza o corpo): continua preso, com a mira de duas maos
            g_tw.aim = true; { const V3 v0 = A2 - gunPt(); for (int k = 1; k <= 40; ++k) { const float th = -2.2f * k / 40, c = cosf(th), sn = sinf(th); put(supC, gunPt() + V3{v0.x * c - v0.y * sn, v0.x * sn + v0.y * c, v0.z}); step(2); } } step(30);   // arco em volta da mao da arma (distancia constante), da esquerda para a direita pela frente
            { const bool kept = g_tw.att; printf("7c[%s]: apoio cruzando o corpo: preso %d, ombro->ponto %.0f de %.0f\n", g_left ? "L" : "R", (int)kept, Len(g_tw.A - g_arm[0].sh0), g_arm[0].reach); if (!kept) { puts("7c: soltou ao mirar para o lado oposto"); ++tbad; } }
            mount("cruzando o corpo");                                       // cano fora do plano de simetria: pega reflexao errada em Hand=L
            { float p[3], d[3]; g_tw.grip = false; step(3); if (!LampRay(p, d)) { puts("8g: sem TwoHandGrip nao ha feixe"); ++tbad; } g_tw.grip = true; }
            g_tw.aim = false; put(supC, A2 + V3{0, 0, 8}); step(30);
            // fora do alcance do braco: nao prende
            put(supC, A2 + V3{0, 0, 8}); step(3); if (!g_tw.att) { puts("7c: nao prendeu de novo"); ++tbad; }
            put(gunC, gunPt() + V3{0, 140, 0}); put(supC, gunPt() + V3{-100, -60, 0}); step(10); if (g_tw.att) { puts("7c: ficou preso fora do alcance"); ++tbad; }
        }
        g_tw = {}; UndoExtra(g_held); g_w = {}; At(w)->id = 50;
    }
    printf("7c: casos ruins %d | vibracoes %d\n", tbad, g_haptics); bad += tbad; g_left = false; g_w = {}; UndoExtra(g_held);
    bad += lbad; worstP = fmaxf(worstP, lp); worstA = fmaxf(worstA, fmaxf(la, lu));
    Release(); float dl = 0; for (int i = 0; i < g_n; ++i) for (int k = 0; k < 16; ++k) { const float d = fabsf(At(i)->w[k] - before[i].w[k]); if (d > 0.01f) printf("Release: no %d (ID %d) campo %d difere %.3f\n", i, At(i)->id, k, d); dl = fmaxf(dl, d); }
    printf("Release: diferenca max do mundo original %.4f\n", dl);
    bool ok = !bad && worstP < 0.1f && worstA < 0.1f && worstS < 1.153f && dl < 0.01f; puts(ok ? "PASSOU" : "FALHOU"); return !ok;
}
