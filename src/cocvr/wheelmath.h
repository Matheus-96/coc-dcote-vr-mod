// wheelmath.h - fase 10: geometria da roda (testada em tools/wheeltest). Espaco LOCAL do OpenXR (+Y cima, metros).
#pragma once
#include <cmath>
namespace wheelmath {
const int kItems = 10;
// Plano em pe, virado para a cabeca: right = direita de quem olha.
inline void Basis(const float anchor[3], const float head[3], float right[3]) {
    float nx = head[0] - anchor[0], nz = head[2] - anchor[2]; const float l = std::sqrt(nx * nx + nz * nz);
    if (l < 1e-4f) { nx = 0; nz = 1; } else { nx /= l; nz /= l; }
    right[0] = nz; right[1] = 0; right[2] = -nx;
}
// Item sob a mao: 0 = no alto, sentido horario; -1 = no centro (a menos de dead metros).
inline int Sector(const float anchor[3], const float right[3], const float hand[3], float dead) {
    const float d[3] = {hand[0] - anchor[0], hand[1] - anchor[1], hand[2] - anchor[2]};
    const float x = d[0] * right[0] + d[2] * right[2], y = d[1];
    if (x * x + y * y < dead * dead) return -1;
    const float step = 6.2831853f / kItems;
    return ((int)std::floor(std::atan2(x, y) / step + 0.5f) + kItems) % kItems;
}
}
