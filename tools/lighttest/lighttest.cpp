// Teste offline da geometria do feixe da lanterna (lightmath.h): mao -> espaco do olho, desprojecao e cone. Nao prova o jogo, o INTZ nem o headset.
#include "lightmath.h"
#include <cstdio>
static int g_bad = 0;
static void Check(const char* w, bool ok) { printf("%s %s\n", ok ? "ok   " : "FALHA", w); g_bad += !ok; }
static bool Near(float a, float b, float e = 0.01f) { return std::fabs(a - b) < e; }
static void QY(float deg, float q[4]) { float h = deg * 3.14159265f / 360; q[0] = 0; q[1] = std::sin(h); q[2] = 0; q[3] = std::cos(h); }
static void QX(float deg, float q[4]) { float h = deg * 3.14159265f / 360; q[0] = std::sin(h); q[1] = 0; q[2] = 0; q[3] = std::cos(h); }
int main() {
    const float I[4] = {0, 0, 0, 1}; lightmath::Beam b;
    // mao 30 cm a frente (-Z), 20 cm a direita e 25 cm abaixo do olho, apontando reto: no espaco do olho = (0.2,-0.25,-0.3)*100
    { const float ep[3] = {0, 1.6f, 0}, hp[3] = {0.2f, 1.35f, -0.3f}; lightmath::ForEye(I, ep, hp, I, 100, 0, 20, 35, 10, &b);
      Check("olho sem giro: posicao em unidades do jogo", Near(b.pos[0], 20) && Near(b.pos[1], -25) && Near(b.pos[2], -30));
      Check("olho sem giro: direcao = -Z", Near(b.dir[0], 0) && Near(b.dir[1], 0) && Near(b.dir[2], -1)); 
      Check("alcance 10 m = 1000 u", Near(1 / b.invRange, 1000, 0.5f)); }
    // deslocamento do feixe a frente da palma (6 cm)
    { const float ep[3] = {0, 0, 0}, hp[3] = {0, 0, -0.3f}; lightmath::ForEye(I, ep, hp, I, 100, 0.06f, 20, 35, 10, &b); Check("offset de 6 cm a frente da palma", Near(b.pos[2], -36)); }
    // olho girado 90 graus para a esquerda (yaw +90: -Z do olho aponta para -X do mundo); mao a -X do olho fica a frente do olho
    { float eq[4]; QY(90, eq); const float ep[3] = {0, 0, 0}, hp[3] = {-0.5f, 0, 0}; lightmath::ForEye(eq, ep, hp, eq, 100, 0, 20, 35, 10, &b);
      Check("olho girado: mao no -X do mundo esta a frente do olho", Near(b.pos[0], 0) && Near(b.pos[2], -50));
      Check("olho girado: mira junto com o olho = -Z", Near(b.dir[2], -1) && Near(b.dir[0], 0)); }
    // mao apontando 90 graus para a esquerda enquanto o olho olha reto: no olho, a direcao e -X
    { float hq[4]; QY(90, hq); const float ep[3] = {0, 0, 0}, hp[3] = {0, 0, -0.3f}; lightmath::ForEye(I, ep, hp, hq, 100, 0, 20, 35, 10, &b); Check("mao virada 90 graus a esquerda: dir = -X", Near(b.dir[0], -1) && Near(b.dir[2], 0)); }
    // inclinar a mao para cima (pitch +30): dir.y = sin 30
    { float hq[4]; QX(30, hq); const float ep[3] = {0, 0, 0}, hp[3] = {0, 0, -0.3f}; lightmath::ForEye(I, ep, hp, hq, 100, 0, 20, 35, 10, &b); Check("mao inclinada 30 graus para cima: dir.y = 0,5", Near(b.dir[1], 0.5f) && Near(b.dir[2], -std::cos(0.5236f))); }
    // desprojecao: depth buffer de uma projecao RH near 8 / far 50000 e pixels conhecidos
    { const float zn = 8, zf = 50000, p22 = zf / (zn - zf), p32 = zn * zf / (zn - zf);
      // ponto a z linear 500: d = (p22*(-z)+p32)/z
      const float z = 500, d = (p22 * -z + p32) / z;
      Check("depth buffer -> z linear", Near(lightmath::LinearZ(d, p22, p32), 500, 0.5f));
      Check("d de near = 0 e de far = 1", Near((p22 * -zn + p32) / zn, 0, 1e-4f) && Near((p22 * -zf + p32) / zf, 1, 1e-4f));
      float p[3]; lightmath::Unproject(0.5f, 0.5f, 1.2f, 0.7f, 500, p); Check("pixel central = eixo a 500", Near(p[0], 0) && Near(p[1], 0) && Near(p[2], -500));
      lightmath::Unproject(1, 0, 1.2f, 0.7f, 500, p); Check("canto superior direito = (+tanH, +tanV) * z", Near(p[0], 600) && Near(p[1], 350) && Near(p[2], -500));
      lightmath::Unproject(0, 1, 1.2f, 0.7f, 500, p); Check("canto inferior esquerdo = (-tanH, -tanV) * z", Near(p[0], -600) && Near(p[1], -350)); }
    // cone: feixe na origem, para -Z, miolo 20, borda 35, 10 m (1000 u)
    { const float ep[3] = {0, 0, 0}, hp[3] = {0, 0, 0}; lightmath::ForEye(I, ep, hp, I, 100, 0, 20, 35, 10, &b);
      float p[3] = {0, 0, -200}; Check("no eixo a 2 m: perto de (1 - 0,2)^2 = 0,64", Near(lightmath::Factor(b, p), 0.64f, 0.005f));
      { p[0] = 200 * std::tan(10 * 3.14159265f / 180); const float dist = std::sqrt(200 * 200 + p[0] * p[0]); const float ax[3] = {0, 0, -dist};
        Check("10 graus fora do eixo: miolo pleno, igual ao eixo na mesma distancia", Near(lightmath::Factor(b, p), lightmath::Factor(b, ax), 0.005f)); }
      p[0] = 200 * std::tan(40 * 3.14159265f / 180); Check("40 graus: fora do cone = 0", Near(lightmath::Factor(b, p), 0));
      p[0] = 0; p[2] = -1100; Check("alem do alcance = 0", Near(lightmath::Factor(b, p), 0));
      p[2] = 200; Check("atras do feixe = 0", Near(lightmath::Factor(b, p), 0));
      float a[3] = {200 * std::tan(25 * 3.14159265f / 180), 0, -200}, c[3] = {200 * std::tan(30 * 3.14159265f / 180), 0, -200};
      Check("borda: 25 graus ilumina mais que 30", lightmath::Factor(b, a) > lightmath::Factor(b, c) && lightmath::Factor(b, c) > 0); }
    { float hq[4]; QY(90, hq); const float ep[3] = {0, 0, 0}, hp[3] = {0.1f, -0.2f, -0.3f}; float pos[3], x[3], y[3];
      lightmath::HandFrame(I, ep, hp, hq, 100, pos, x, y);
      Check("HandFrame: posicao = palma * escala", Near(pos[0], 10) && Near(pos[1], -20) && Near(pos[2], -30));
      Check("HandFrame: mao virada 90 graus: x = -Z e y = +Y", Near(x[2], -1) && Near(x[0], 0) && Near(y[1], 1)); }
    printf("%s\n", g_bad ? "HOUVE FALHAS" : "tudo ok"); return g_bad;
}
