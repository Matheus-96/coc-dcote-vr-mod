// vr.h - ponte jogo (D3D9On12) -> OpenXR (D3D12). Fase 2: tela virtual. Fase 3: cabeca controla a camera.
#pragma once
#include <d3d9.h>
#include <d3d9on12.h>

namespace vr {
// Pose da cabeca no espaco LOCAL do OpenXR (Y para cima, -Z para a frente, mao direita).
struct HeadPose { float q[4]; float p[3]; bool valid; };   // q = x,y,z,w

// Informacao do frame que o jogo acabou de desenhar (passada a OnPresent).
struct FrameInfo {
    bool gameplay;      // true = frame de gameplay desenhado com a pose 'pose' (modo janela); false = menu/loading (tela de cinema)
    HeadPose pose;      // pose da cabeca usada para desenhar este frame
    float fovV;         // FOV vertical (graus) com que o frame foi desenhado
};

// Cria instancia/sessao OpenXR e o device+fila D3D12 (adaptador exigido pelo runtime).
// Deve ser chamado ANTES de criar o IDirect3D9. false = sem VR (jogo segue plano).
bool Init(const char* iniPath);
// Preenche os argumentos do Direct3DCreate9On12 com o device/fila criados em Init.
void FillOn12Args(D3D9ON12_ARGS* a);
bool Active();
// Ultima pose da cabeca publicada pela thread OpenXR (prevista para o proximo display). false = ainda sem pose valida.
bool GetHead(HeadPose* out);
// Yaw de referencia (rad, em torno de Y do OpenXR) fixado ao recentralizar (F8): a direcao em que o jogador olhava = frente do corpo no jogo.
float RefYaw();
// Chamado a cada Present do jogo, antes do Present real.
void OnPresent(IDirect3DDevice9* dev, const FrameInfo& fi);
}
