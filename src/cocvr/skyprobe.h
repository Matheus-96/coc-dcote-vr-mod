// skyprobe.h - diagnostico do ceu nos dois olhos (so log): pixels desenhados pelo vs Skydome em cada passada e estado do device que difere entre elas.
#pragma once
#include <d3d9.h>

namespace skyprobe {
void Before(IDirect3DDevice9* d, int eye);   // antes do desenho do jogo dentro de uma passada de olho (so age nos quadros de amostra)
void After();                                // logo depois do mesmo desenho
void EndFrame();                             // depois das duas passadas
}
