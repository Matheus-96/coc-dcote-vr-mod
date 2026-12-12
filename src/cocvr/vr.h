// vr.h - ponte jogo (D3D9On12) -> OpenXR (D3D12). Fase 2: tela virtual. Fase 3: cabeca controla a camera. Fase 4: estereo.
#pragma once
#include <d3d9.h>
#include <d3d9on12.h>

namespace vr {
// Pose da cabeca no espaco LOCAL do OpenXR (Y para cima, -Z para a frente, mao direita).
struct HeadPose { float q[4]; float p[3]; bool valid; };   // q = x,y,z,w
// Pose de um olho (LOCAL) e seu campo de visao (rad: esquerda, direita, cima, baixo; esquerda/baixo negativos).
struct EyeView { float q[4]; float p[3]; float fov[4]; };
// Amostra da cabeca e dos dois olhos no mesmo instante (previsto para o proximo display). eye[0] = esquerdo.
struct Stereo { HeadPose head; EyeView eye[2]; bool eyesValid; };

// Informacao do frame que o jogo acabou de desenhar (passada a OnPresent).
struct FrameInfo {
    bool gameplay;      // true = frame de gameplay desenhado com a pose 'pose' (modo janela); false = menu/loading (tela de cinema)
    HeadPose pose;      // pose da cabeca usada para desenhar este frame
    float fovV;         // FOV vertical (graus) com que o frame foi desenhado
    bool stereo;        // true = os dois olhos foram capturados neste frame (CaptureEye 0 e 1)
    EyeView eyes[2];    // poses dos olhos usadas para desenhar (estereo)
    float tanH, tanV;   // meia-abertura (tangente) da projecao com que o frame foi desenhado (estereo: a simetrica dos dois olhos)
};

// Cria instancia/sessao OpenXR e o device+fila D3D12 (adaptador exigido pelo runtime).
// Deve ser chamado ANTES de criar o IDirect3D9. false = sem VR (jogo segue plano).
bool Init(const char* iniPath);
// Preenche os argumentos do Direct3DCreate9On12 com o device/fila criados em Init.
void FillOn12Args(D3D9ON12_ARGS* a);
bool Active();
// Ultima pose da cabeca publicada pela thread OpenXR (prevista para o proximo display). false = ainda sem pose valida.
bool GetHead(HeadPose* out);
// Cabeca + olhos da mesma amostra. false = sem pose da cabeca.
bool GetStereo(Stereo* out);
// Projecao simetrica que cobre os dois olhos (maior tangente de cada lado). false = olhos ainda desconhecidos.
bool StereoTan(float* tanH, float* tanV);
// Yaw de referencia (rad, em torno de Y do OpenXR) fixado ao recentralizar (F8): a direcao em que o jogador olhava = frente do corpo no jogo.
float RefYaw();
// Posicao da cabeca (LOCAL, metros) no ultimo recentrar: origem da translacao da cabeca (6DoF).
void RefPos(float out[3]);
// Copia o backbuffer atual (olho 'eye', 0 = esquerdo) para a textura do olho, aplicando a rampa de gamma do jogo. false = falhou.
bool CaptureEye(IDirect3DDevice9* dev, int eye);
// Rampa de gamma que o jogo passou a SetGammaRamp (o patch HD a aplica no Present dele; nos a aplicamos por olho).
void SetGammaRamp(const D3DGAMMARAMP* r);
// HUD em estereo: desvia o desenho para uma textura transparente (HudBegin) e depois a compoe reduzida e centrada
// no backbuffer (HudEnd; sx, sy = fracao da largura/altura). Chamadas dentro de BeginScene/EndScene do jogo.
bool HudBegin(IDirect3DDevice9* dev);
void HudEnd(IDirect3DDevice9* dev, float sx, float sy);
// Chamado a cada Present do jogo, antes do Present real.
void OnPresent(IDirect3DDevice9* dev, const FrameInfo& fi);
}
