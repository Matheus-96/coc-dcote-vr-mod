// vr.h - ponte jogo (D3D9On12) -> OpenXR (D3D12). Fase 2: tela virtual. Fase 3: cabeca controla a camera. Fase 4: estereo.
#pragma once
#include <d3d9.h>
#include <d3d9on12.h>

namespace vr {
// Pose da cabeca no espaco LOCAL do OpenXR (Y para cima, -Z para a frente, mao direita).
struct HeadPose { float q[4]; float p[3]; bool valid; };   // q = x,y,z,w
// Pose de um olho (LOCAL) e seu campo de visao (rad: esquerda, direita, cima, baixo; esquerda/baixo negativos).
struct EyeView { float q[4]; float p[3]; float fov[4]; };
// Controle (LOCAL): p = centro da palma (grip), aimQ = direcao apontada (aim: -Z frente, +Y cima).
// trigger/squeeze: gatilho e grip analogicos (0..1).
struct HandPose { float p[3], aimQ[4]; bool valid; float trigger, squeeze; };
// Amostra da cabeca, olhos e maos no mesmo instante (previsto para o proximo display). eye[0] = esquerdo.
struct Stereo { HeadPose head; EyeView eye[2]; bool eyesValid; HandPose hand[2]; };   // hand[0] = esquerda

// Informacao do frame que o jogo acabou de desenhar (passada a OnPresent).
struct FrameInfo {
    bool gameplay;      // true = frame de gameplay desenhado com a pose 'pose' (modo janela); false = menu/loading (tela de cinema)
    HeadPose pose;      // pose da cabeca usada para desenhar este frame
    float fovV;         // FOV vertical (graus) com que o frame foi desenhado
    bool stereo;        // true = os dois olhos foram capturados neste frame (CaptureEye 0 e 1)
    EyeView eyes[2];    // poses dos olhos usadas para desenhar (estereo)
    bool panelHold;     // fase 5b: frame de painel com a camera do jogador viva (pausa/inventario/cutscene): mover o painel nao muda a referencia
    float tanH, tanV;   // meia-abertura (tangente) da projecao com que o frame foi desenhado (estereo: a simetrica dos dois olhos)
};

// Cria instancia/sessao OpenXR e o device+fila D3D12 (adaptador exigido pelo runtime).
// Deve ser chamado ANTES de criar o IDirect3D9. false = sem VR (jogo segue plano).
bool Init(const char* iniPath);
// Preenche os argumentos do Direct3DCreate9On12 com o device/fila criados em Init.
void FillOn12Args(D3D9ON12_ARGS* a);
bool Active();
bool Bridge();   // Q3: modo ponte (CoC Standalone, sem D3D9On12/OpenXR no processo)
int BridgePerfLevel();   // rodada 20: nivel de clock pedido pelo app (-1 = nenhum/padrao do sistema, 1..3)
// Ultima pose da cabeca publicada pela thread OpenXR (prevista para o proximo display). false = ainda sem pose valida.
bool GetHead(HeadPose* out);
// Cabeca + olhos da mesma amostra. false = sem pose da cabeca.
bool GetStereo(Stereo* out);
// Cursor pelo controle: onde o raio do aim da mao (0 = esquerda) acerta o painel visivel (menu/cutscene). u, v em 0..1 (v para baixo). false = sem painel, sem pose ou raio fora.
// pw, ph (opcionais): tamanho em pixels da imagem do painel (o backbuffer do jogo).
bool PanelPoint(int hand, float* u, float* v, int* pw = nullptr, int* ph = nullptr);
// Projecao simetrica que cobre os dois olhos (maior tangente de cada lado). false = olhos ainda desconhecidos.
bool StereoTan(float* tanH, float* tanV);
// Yaw de referencia (rad, em torno de Y do OpenXR) fixado ao recentralizar (F8): a direcao em que o jogador olhava = frente do corpo no jogo.
float RefYaw();
void AddRefYaw(float rad);   // soma ao yaw de referencia (zera o yaw relativo da cabeca quando rad = yaw relativo)
// Posicao da cabeca (LOCAL, metros) no ultimo recentrar: origem da translacao da cabeca (6DoF).
void RefPos(float out[3]);
// Andar fisico (RoomScale): a parte horizontal ja levada ao corpo do jogo sai da translacao da cabeca (metros, LOCAL).
void ShiftRefXZ(float dx, float dz);
// Fase 8b: feixe da lanterna de um olho, no espaco do olho (-Z frente), unidades do jogo. on = false: sem feixe.
// tanH/tanV: projecao simetrica com que o frame foi desenhado; p22/p32: _33 e _43 da projecao (z linear = p32 / (d + p22)). Estes quatro valem mesmo com on = false (vista de profundidade).
// Fase 8c: model = desenha a lanterna na mao; mp = palma, mx/my = eixos da mao (dir e o eixo da lanterna), tudo no espaco do olho; unit = unidades do jogo por metro; lensT = metros da palma ate a lente.
struct EyeLight { bool on; float pos[3], dir[3], cosIn, cosOut, invRange, tanH, tanV, p22, p32; bool model; float mp[3], mx[3], my[3], unit, lensT; };
void SetEyeLight(int eye, const EyeLight* l);
void DrawLampInPass(IDirect3DDevice9* dev, int eye);   // fase 8c: desenha a lanterna na passada da cena do olho 'eye' (chamar logo depois de um desenho dos bracos)   // l = nullptr limpa tudo
// Depth do jogo como textura INTZ (precisa do device sem MSAA). Create: logo depois do CreateDevice/Reset; Release: antes do Reset.
bool CreateGameDepth(IDirect3DDevice9* dev);
bool ReleaseGameDepth(IDirect3DDevice9* dev);
bool GameDepthReady();
IDirect3DSurface9* GameDepthSurface();   // fase 8d-1: superficie do INTZ do jogo (nullptr sem INTZ), para comparar com o depth ligado
// Copia o backbuffer atual (olho 'eye', 0 = esquerdo) para a textura do olho, aplicando a rampa de gamma do jogo. false = falhou.
bool CaptureEye(IDirect3DDevice9* dev, int eye);
// Rampa de gamma que o jogo passou a SetGammaRamp (o patch HD a aplica no Present dele; nos a aplicamos por olho).
void SetGammaRamp(const D3DGAMMARAMP* r);
// Chamado a cada Present do jogo, antes do Present real.
void OnPresent(IDirect3DDevice9* dev, const FrameInfo& fi);

// Fase 5: controles Touch (acoes OpenXR, perfil oculus/touch_controller), lidos pela thread XR a cada frame do headset.
enum Btn { BtnA, BtnB, BtnX, BtnY, BtnMenu, BtnLStick, BtnRStick, BtnLTrig, BtnRTrig, BtnLGrip, BtnRGrip, BtnCount };
struct Pad {
    float lx, ly, rx, ry;          // analogicos (-1..1; y > 0 = para a frente)
    bool btn[BtnCount];            // estado atual
    unsigned presses[BtnCount];    // contador de bordas de subida (um toque rapido entre duas leituras do jogo nao se perde)
    bool focused;                  // false = sessao sem foco (painel do Virtual Desktop/sistema): tudo solto
};
bool GetPad(Pad* out);             // false = sem acoes OpenXR
// Vibra o controle (0 = esquerdo): intensidade 0..1 e duracao (s). Aplicada pela thread XR no proximo quadro do headset.
void Haptic(int hand, float amplitude, float seconds);
void Recenter();                   // mesmo efeito do F8
// Vinheta de conforto (0 = nenhuma, 1 = maxima), presa a cabeca; a thread XR suaviza a transicao.
void SetVignette(float amount);
// Fase 11: legenda 3D solta no mundo (so sobre o gameplay). alpha <= 0 ou texto vazio = some.
void SetSubtitle(const char* who, const char* text, float alpha);
bool SubtitleOk();   // false = o painel falhou: nao esconder a legenda do jogo
}
