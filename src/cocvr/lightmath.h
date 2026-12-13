// lightmath.h - fase 8b: conta do feixe da lanterna, so geometria (testada offline em tools/lighttest; o shader repete Beam()).
// Espaco do olho = o da view do jogo: +X direita, +Y cima, -Z frente (igual ao OpenXR do olho). Unidades do jogo = metros * scale.
#pragma once
#include <cmath>
namespace lightmath {
struct Beam {
    float pos[3];      // origem do feixe no espaco do olho (unidades do jogo)
    float dir[3];      // direcao unitaria
    float cosIn, cosOut, invRange;   // cone (cos do angulo interno e externo) e 1/alcance (unidades do jogo)
};
// Gira v pelo inverso do quaternio q (x,y,z,w): leva um vetor do mundo (LOCAL) para o referencial do olho.
inline void RotInv(const float q[4], const float v[3], float o[3]) {
    const float x = -q[0], y = -q[1], z = -q[2], w = q[3];   // conjugado (q unitario)
    const float tx = 2 * (y * v[2] - z * v[1]), ty = 2 * (z * v[0] - x * v[2]), tz = 2 * (x * v[1] - y * v[0]);
    o[0] = v[0] + w * tx + (y * tz - z * ty); o[1] = v[1] + w * ty + (z * tx - x * tz); o[2] = v[2] + w * tz + (x * ty - y * tx);
}
inline void Rot(const float q[4], const float v[3], float o[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float tx = 2 * (y * v[2] - z * v[1]), ty = 2 * (z * v[0] - x * v[2]), tz = 2 * (x * v[1] - y * v[0]);
    o[0] = v[0] + w * tx + (y * tz - z * ty); o[1] = v[1] + w * ty + (z * tx - x * tz); o[2] = v[2] + w * tz + (x * ty - y * tx);
}
// Feixe de um olho: olho (eq, ep) e controle (hp = palma, haimq = direcao apontada), tudo no espaco LOCAL do OpenXR em metros.
// offsetM: o feixe nasce tantos metros a frente da palma. coneInDeg/coneOutDeg: meio-angulos; rangeM: alcance em metros.
// ForEyeRay: o mesmo com a direcao pronta (unitaria) em vez do quaternio; fase 8g usa com o cano da arma.
inline void ForEyeRay(const float eq[4], const float ep[3], const float hp[3], const float aim[3], float scale, float offsetM, float coneInDeg, float coneOutDeg, float rangeM, Beam* b) {
    float rel[3] = {hp[0] - ep[0], hp[1] - ep[1], hp[2] - ep[2]}, p[3];
    for (int i = 0; i < 3; ++i) rel[i] += aim[i] * offsetM;
    RotInv(eq, rel, p); RotInv(eq, aim, b->dir);
    for (int i = 0; i < 3; ++i) b->pos[i] = p[i] * scale;
    const float rad = 3.14159265f / 180;
    b->cosIn = std::cos(coneInDeg * rad); b->cosOut = std::cos(coneOutDeg * rad); b->invRange = 1.0f / (rangeM * scale);
}
inline void ForEye(const float eq[4], const float ep[3], const float hp[3], const float haimq[4], float scale, float offsetM, float coneInDeg, float coneOutDeg, float rangeM, Beam* b) {
    const float fz[3] = {0, 0, -1}; float aim[3]; Rot(haimq, fz, aim);
    ForEyeRay(eq, ep, hp, aim, scale, offsetM, coneInDeg, coneOutDeg, rangeM, b);
}
// Eixos da mao no espaco do olho (fase 8c): x = direita da mao, y = cima da mao (o eixo da lanterna e o dir do feixe). pos = palma, em unidades do jogo.
inline void HandFrame(const float eq[4], const float ep[3], const float hp[3], const float haimq[4], float scale, float pos[3], float x[3], float y[3]) {
    const float ex[3] = {1, 0, 0}, ey[3] = {0, 1, 0}; float wx[3], wy[3], rel[3] = {hp[0] - ep[0], hp[1] - ep[1], hp[2] - ep[2]};
    Rot(haimq, ex, wx); Rot(haimq, ey, wy);
    RotInv(eq, rel, pos); for (int i = 0; i < 3; ++i) pos[i] *= scale;
    RotInv(eq, wx, x); RotInv(eq, wy, y);
}
// Profundidade linear (unidades do jogo) a partir do valor do depth buffer, com a projecao RH do D3DX: _33 = p22, _43 = p32.
inline float LinearZ(float d, float p22, float p32) { return p32 / (d + p22); }
// Ponto no espaco do olho de um pixel (u, v em 0..1, v para baixo) a profundidade linear zl, projecao simetrica tanH/tanV.
inline void Unproject(float u, float v, float tanH, float tanV, float zl, float p[3]) { p[0] = (2 * u - 1) * tanH * zl; p[1] = (1 - 2 * v) * tanV * zl; p[2] = -zl; }
// Fator do feixe (0..1) no ponto p, igual ao do shader (sem a mascara do ceu).
inline float Factor(const Beam& b, const float p[3]) {
    float v[3] = {p[0] - b.pos[0], p[1] - b.pos[1], p[2] - b.pos[2]};
    float dist = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (dist < 0.001f) dist = 0.001f;
    float c = (v[0] * b.dir[0] + v[1] * b.dir[1] + v[2] * b.dir[2]) / dist;
    float k = (c - b.cosOut) / (b.cosIn - b.cosOut); k = k < 0 ? 0 : k > 1 ? 1 : k; k = k * k * (3 - 2 * k);
    float att = 1 - dist * b.invRange; att = att < 0 ? 0 : att > 1 ? 1 : att;
    return k * att * att;
}
}
