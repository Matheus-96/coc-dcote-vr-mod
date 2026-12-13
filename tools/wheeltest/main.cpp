// Teste offline da geometria da roda (src/cocvr/wheelmath.h).
#include <cstdio>
#include "../../src/cocvr/wheelmath.h"
int main() {
    int fail = 0; auto check = [&](const char* n, int got, int want) { if (got != want) { ++fail; printf("FALHOU %s: %d (esperado %d)\n", n, got, want); } };
    const float a[3] = {0, 1, -0.4f};
    const struct { float head[3], rx, rz; const char* n; } h[] = {{{0, 1.6f, 0}, 1, 0, "de frente"}, {{-0.4f, 1.6f, -0.4f}, 0, 1, "olhando +X"}};
    for (auto& c : h) {
        float r[3]; wheelmath::Basis(a, c.head, r);
        check(c.n, std::fabs(r[0] - c.rx) < 1e-4f && std::fabs(r[2] - c.rz) < 1e-4f, 1);
        auto at = [&](float x, float y) { const float p[3] = {a[0] + r[0] * x, a[1] + y, a[2] + r[2] * x}; return wheelmath::Sector(a, r, p, 0.045f); };
        check("centro", at(0.01f, 0.02f), -1); check("alto", at(0, 0.1f), 0); check("baixo", at(0, -0.1f), 5);
        check("direita", at(0.1f, 0.035f), 2); check("esquerda", at(-0.1f, 0.035f), 8); check("alto-esq", at(-0.06f, 0.08f), 9);
    }
    printf(fail ? "%d falhas\n" : "ok\n", fail); return fail;
}
