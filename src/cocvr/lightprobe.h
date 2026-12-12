// lightprobe.h - fase 8a: sonda (so log) para saber se a profundidade da cena e legivel no D3D9 sobre 9On12.
#pragma once
#include <d3d9.h>
namespace lightprobe {
// Roda uma vez, fora de BeginScene/EndScene (device do jogo). Nao altera o estado do jogo (estado salvo e devolvido).
void Run(IDirect3DDevice9* dev);
}
