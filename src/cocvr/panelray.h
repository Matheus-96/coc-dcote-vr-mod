// panelray.h - fase "cursor pelo controle": raio do controle contra o painel (cilindro ou quad), sem dependencias do OpenXR.
// Espaco LOCAL do OpenXR (Y para cima, -Z para a frente). O painel fica a frente de 'pose' (-Z da pose), como na camada de composicao.
#pragma once
#include <cmath>

namespace panelray {
struct Panel {
    bool ok = false;
    bool curved = true;     // true = cilindro (eixo vertical passando por p); false = quad (p = centro, normal +Z da pose)
    float p[3] = {0, 0, 0}; // cilindro: centro do cilindro (a cabeca no recentrar); quad: centro da tela
    float q[4] = {0, 0, 0, 1};
    float r = 2.0f;         // cilindro: raio
    float ang = 1.0f;       // cilindro: angulo central (rad)
    float w = 3.2f;         // quad: largura (m)
    float aspect = 16.0f / 9.0f;   // largura / altura da imagem; no cilindro a largura e o arco (r * ang)
    int pw = 0, ph = 0;     // tamanho da imagem mostrada, em pixels do backbuffer do jogo (0 = desconhecido)
};

inline void Rotate(const float q[4], float x, float y, float z, float out[3]) {   // out = q * v
    float tx = 2 * (q[1] * z - q[2] * y), ty = 2 * (q[2] * x - q[0] * z), tz = 2 * (q[0] * y - q[1] * x);
    out[0] = x + q[3] * tx + (q[1] * tz - q[2] * ty); out[1] = y + q[3] * ty + (q[2] * tx - q[0] * tz); out[2] = z + q[3] * tz + (q[0] * ty - q[1] * tx);
}

// Raio saindo de 'o' na direcao -Z de 'aimQ'. Devolve u, v em 0..1 (v cresce para baixo), presos nas bordas.
// false = o raio nao acerta o painel (paralelo ou apontando para tras).
inline bool Hit(const Panel& s, const float o[3], const float aimQ[4], float* u, float* v) {
    if (!s.ok) return false;
    const float inv[4] = {-s.q[0], -s.q[1], -s.q[2], s.q[3]};
    float d[3], lo[3], ld[3];
    Rotate(aimQ, 0, 0, -1, d);
    Rotate(inv, o[0] - s.p[0], o[1] - s.p[1], o[2] - s.p[2], lo);
    Rotate(inv, d[0], d[1], d[2], ld);
    float uu, vv;
    if (s.curved) {
        const float a = ld[0] * ld[0] + ld[2] * ld[2];
        if (a < 1e-6f) return false;                                   // raio vertical
        const float b = 2 * (lo[0] * ld[0] + lo[2] * ld[2]), c = lo[0] * lo[0] + lo[2] * lo[2] - s.r * s.r;
        const float disc = b * b - 4 * a * c;
        if (disc < 0) return false;
        const float t = (-b + std::sqrt(disc)) / (2 * a);               // raiz maior: de dentro para fora
        if (t <= 0) return false;
        const float hx = lo[0] + t * ld[0], hy = lo[1] + t * ld[1], hz = lo[2] + t * ld[2];
        const float phi = std::atan2(hx, -hz), height = s.r * s.ang / s.aspect;
        uu = 0.5f + phi / s.ang; vv = 0.5f - hy / height;
    } else {
        if (std::fabs(ld[2]) < 1e-6f) return false;
        const float t = -lo[2] / ld[2];
        if (t <= 0) return false;
        const float hx = lo[0] + t * ld[0], hy = lo[1] + t * ld[1], height = s.w / s.aspect;
        uu = 0.5f + hx / s.w; vv = 0.5f - hy / height;
    }
    *u = uu < 0 ? 0 : uu > 1 ? 1 : uu; *v = vv < 0 ? 0 : vv > 1 ? 1 : vv;
    return true;
}
}  // namespace panelray
