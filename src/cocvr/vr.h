// vr.h - ponte jogo (D3D9On12) -> OpenXR (D3D12). Fase 2: tela virtual.
#pragma once
#include <d3d9.h>
#include <d3d9on12.h>

namespace vr {
// Cria instancia/sessao OpenXR e o device+fila D3D12 (adaptador exigido pelo runtime).
// Deve ser chamado ANTES de criar o IDirect3D9. false = sem VR (jogo segue plano).
bool Init(const char* iniPath);
// Preenche os argumentos do Direct3DCreate9On12 com o device/fila criados em Init.
void FillOn12Args(D3D9ON12_ARGS* a);
bool Active();
// Chamado a cada Present do jogo, antes do Present real.
void OnPresent(IDirect3DDevice9* dev);
}
