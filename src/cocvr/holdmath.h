// holdmath.h - fase 9b: toque x segurar num botao (sem jogo nem OpenXR; teste em tools/holdmathtest).
#pragma once

namespace holdmath {
struct State { bool down = false, fired = false; double t0 = 0; };
enum Event { None, Tap, Hold };

// held = apertado agora; pressed = houve borda de subida desde a ultima chamada (toque mais curto que um frame).
// Tap sai ao soltar; Hold sai uma vez ao completar holdS, e o soltar seguinte nao gera nada.
inline Event Step(State& s, bool held, bool pressed, double now, double holdS) {
    if (!s.down && (held || pressed)) { s.down = true; s.fired = false; s.t0 = now; }
    if (!s.down) return None;
    if (held) {
        if (!s.fired && now - s.t0 >= holdS) { s.fired = true; return Hold; }
        return None;
    }
    s.down = false;
    return s.fired ? None : Tap;
}
}  // namespace holdmath
