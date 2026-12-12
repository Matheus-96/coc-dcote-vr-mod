// Teste offline do cursor pelo controle: geometria de panelray.h (cilindro e quad). Nao prova o jogo nem o headset.
#include "panelray.h"
#include <cstdio>
static int g_bad = 0;
static void Check(const char* w, bool ok) { printf("%s %s\n", ok ? "ok   " : "FALHA", w); g_bad += !ok; }
static bool Near(float a, float b, float e = 0.01f) { return std::fabs(a - b) < e; }
static void Yaw(float deg, float q[4]) { float h = deg * 3.14159265f / 360; q[0] = 0; q[1] = std::sin(h); q[2] = 0; q[3] = std::cos(h); }
static void Pitch(float deg, float q[4]) { float h = deg * 3.14159265f / 360; q[0] = std::sin(h); q[1] = 0; q[2] = 0; q[3] = std::cos(h); }
int main() {
    panelray::Panel c; c.ok = true; c.curved = true; c.r = 2.0f; c.aspect = 16.0f / 9.0f; c.ang = 2 * std::atan(3.2f / (2 * 2.0f));
    const float head[3] = {0, 1.6f, 0}; c.p[0] = 0; c.p[1] = 1.6f; c.p[2] = 0;
    float u, v, q[4] = {0, 0, 0, 1};
    // reto a frente da cabeca: centro
    Check("cilindro: reto = centro", panelray::Hit(c, head, q, &u, &v) && Near(u, 0.5f) && Near(v, 0.5f));
    // mao a 0,5 m de lado, apontando reto: o raio paralelo bate 0,5 m ao lado do centro, no cilindro de raio 2 (arco ~ r*asin(0,5/...))
    { const float hand[3] = {0.5f, 1.6f, 0}; bool ok = panelray::Hit(c, hand, q, &u, &v); float phi = std::atan2(0.5f, std::sqrt(4 - 0.25f)); Check("cilindro: mao deslocada, raio paralelo", ok && Near(u, 0.5f + phi / c.ang) && Near(v, 0.5f)); }
    // girar para a direita (yaw negativo) move o ponto para a direita (u cresce)
    Yaw(-10, q); bool r1 = panelray::Hit(c, head, q, &u, &v); Check("cilindro: virar a direita aumenta u", r1 && u > 0.5f && Near(v, 0.5f));
    float uR = u; Yaw(10, q); bool r2 = panelray::Hit(c, head, q, &u, &v); Check("cilindro: virar a esquerda diminui u, simetrico", r2 && u < 0.5f && Near(u, 1 - uR, 0.001f));
    // inclinar para cima diminui v
    Pitch(5, q); bool r3 = panelray::Hit(c, head, q, &u, &v); Check("cilindro: olhar para cima diminui v", r3 && v < 0.5f && Near(u, 0.5f));
    // angulo exato: yaw de 10 graus na cabeca no centro => phi = 10 graus
    Yaw(-10, q); panelray::Hit(c, head, q, &u, &v); Check("cilindro: 10 graus = 0,5 + 10/ang", Near(u, 0.5f + 10 * 3.14159265f / 180 / c.ang, 0.001f));
    // fora do arco: preso na borda
    Yaw(-80, q); bool r4 = panelray::Hit(c, head, q, &u, &v); Check("cilindro: fora do arco prende em 1", r4 && Near(u, 1.0f, 1e-5f));
    // apontando para tras ainda acerta o cilindro (de dentro): u fora, preso; apontando reto para cima: sem acerto
    Pitch(90, q); Check("cilindro: raio vertical = sem acerto", !panelray::Hit(c, head, q, &u, &v));
    // painel girado (recentrado a 90 graus): reto no eixo da pose = centro
    Yaw(90, c.q); Yaw(90, q); Check("cilindro girado: apontar na frente da pose = centro", panelray::Hit(c, head, q, &u, &v) && Near(u, 0.5f) && Near(v, 0.5f));
    // quad
    panelray::Panel s; s.ok = true; s.curved = false; s.w = 3.2f; s.aspect = 16.0f / 9.0f; s.p[0] = 0; s.p[1] = 1.6f; s.p[2] = -2;
    float qq[4] = {0, 0, 0, 1};
    Check("quad: reto = centro", panelray::Hit(s, head, qq, &u, &v) && Near(u, 0.5f) && Near(v, 0.5f));
    Yaw(-atanf(0.4f) * 180 / 3.14159265f, qq); Check("quad: 0,8 m a direita em 2 m = u 0,75", panelray::Hit(s, head, qq, &u, &v) && Near(u, 0.75f, 0.002f));
    Yaw(90, qq); Check("quad: paralelo/atras = sem acerto", !panelray::Hit(s, head, qq, &u, &v));
    panelray::Panel off; Check("sem painel = sem acerto", !panelray::Hit(off, head, qq, &u, &v));
    printf("%s\n", g_bad ? "HOUVE FALHAS" : "tudo ok"); return g_bad;
}
