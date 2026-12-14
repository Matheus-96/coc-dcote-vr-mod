// Teste offline de holdmath.h.
#include <cstdio>
#include "holdmath.h"
using namespace holdmath;
static int g_bad = 0;
#define CHECK(x) do { if (!(x)) { ++g_bad; printf("FALHOU linha %d: %s\n", __LINE__, #x); } } while (0)

int main() {
    { State s; CHECK(Step(s, true, true, 0.0, 1.5) == None); CHECK(Step(s, true, false, 1.4, 1.5) == None); CHECK(Step(s, false, false, 1.45, 1.5) == Tap); CHECK(Step(s, false, false, 1.5, 1.5) == None); }
    { State s; Step(s, true, true, 0.0, 1.5); CHECK(Step(s, true, false, 1.5, 1.5) == Hold); CHECK(Step(s, true, false, 3.0, 1.5) == None); CHECK(Step(s, false, false, 3.1, 1.5) == None);
      CHECK(Step(s, true, true, 4.0, 1.5) == None); CHECK(Step(s, false, false, 4.1, 1.5) == Tap); }
    { State s; CHECK(Step(s, false, true, 0.0, 1.5) == Tap); CHECK(!s.down); }   // toque inteiro entre duas leituras
    { State s; CHECK(Step(s, false, false, 0.0, 1.5) == None); CHECK(!s.down); }
    printf("%d casos ruins\n", g_bad);
    return g_bad ? 1 : 0;
}
