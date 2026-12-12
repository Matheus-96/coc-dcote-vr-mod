// shadow.h - fase 8e-3: mapa de sombras da lanterna (decisoes em docs/04-decisoes.md, rodada 8).
// Na 1a passada do quadro (olho 1), cada desenho opaco de cenario, NPC ou movel (nunca bracos/arma/lanterna) e repetido com o vs e o ps do
// proprio jogo, sem cor, num INTZ quadrado, com c0-c3 = matFinal x inv(VP do olho 1) x VP da lanterna. O passe de luz (light.hlsl) dos dois
// olhos le esse mapa com PCF e multiplica a luz pela visibilidade. [Light] Shadows, ShadowKey (F3 alterna), ShadowSize, ShadowSoftPx, ShadowBias*.
#pragma once
#include <d3d9.h>

namespace shadow {
typedef HRESULT(STDMETHODCALLTYPE* DIP_t)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* DP_t)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);

void Init(const char* ini, DIP_t dip, DP_t dp);   // dip/dp: desenhos originais (sem os nossos hooks)
void ReadTuning();                                 // rele suavidade e vies do ini (F3 ao ligar, F4)
// Antes das passadas (LampEyes): lanterna no espaco do olho 1, unidades do jogo; unit = unidades do jogo por metro.
void SetLight(bool on, const float pos[3], const float dir[3], float cosOut, float invRange, float unit);
// Logo antes de cada passada (vista e projecao do jogo, row-vector). A 1a passada monta a VP da lanterna e zera o mapa.
void SetPassCamera(int pass, int eye, const float view[16], const float proj[16]);
bool LampWorld(float p[3]);                        // 8e-4: posicao da lanterna no mundo neste quadro (calculada na 1a passada); false = apagada
bool Recording();                                  // 1a passada, lanterna acesa, sombras ligadas: vale a pena classificar o desenho
// Depois do desenho do jogo (ja classificado como projetor pelo chamador). isStatic: so para a conferencia da matriz no log.
void Draw(IDirect3DDevice9* d, bool isStatic, bool mir, bool indexed, D3DPRIMITIVETYPE t, INT base, UINT mi, UINT nv, UINT start, UINT pc);
void OnGameDepthClear();                           // o jogo limpou o depth da cena: o que veio antes nao vale (ex.: reflexo)
// Passe de luz do olho: S = espaco do olho -> recorte da lanterna (linhas, c9-c12); c13/c14 do light.hlsl. false = sem sombra neste olho.
bool ForEye(int eye, float S[16], float c13[4], float c14[4], IDirect3DTexture9** tex);
void PollKeys();                                   // uma vez por quadro
void Release();                                    // antes de um Reset do device
}
