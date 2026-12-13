// albedo.h - fase 8d-1: buffer com a cor da textura do cenario estatico (sem a luz fixa do jogo), sonda dos desenhos e vista de diagnostico.
// Cada desenho do cenario (pixel shaders BackgroundDiffuse*) na passada de um olho e repetido logo depois, com o vs do jogo e um ps nosso,
// numa textura de cor e num depth INTZ proprios (so com cenario). No passe de gamma, o pixel em que a profundidade do buffer e igual a
// profundidade final do jogo tem cenario visivel; nos outros (personagem, movel, braco na frente) vale o caminho antigo.
#pragma once
#include <d3d9.h>

namespace albedo {
typedef HRESULT(STDMETHODCALLTYPE* DIP_t)(IDirect3DDevice9*, D3DPRIMITIVETYPE, INT, UINT, UINT, UINT, UINT);
typedef HRESULT(STDMETHODCALLTYPE* DP_t)(IDirect3DDevice9*, D3DPRIMITIVETYPE, UINT, UINT);

void Init(const char* ini);
// Logo depois de hookar DrawIndexedPrimitive/DrawPrimitive: originais (para repetir sem passar pelos nossos hooks) e hooks de criacao de shader.
void InstallHooks(void** vt, DIP_t dip, DP_t dp);
// Depois de cada desenho do jogo dentro de uma passada de olho. serial muda a cada passada. mir = o desenho foi feito com o culling trocado (malha refletida).
// Fase 8e-2: tambem NPCs (vs Skinning + ps Skinning_0/BumpSpec) e moveis (vs Movable sem ps), exceto bracos e arma; [Light] AlbedoObjects.
void AfterDraw(IDirect3DDevice9* d, unsigned serial, int eye, bool indexed, bool mir, D3DPRIMITIVETYPE t, INT base, UINT minIdx, UINT nv, UINT start, UINT pc);
// Passe de gamma do olho: o que foi gravado nesta passada. Marca o buffer como consumido (a proxima passada limpa de novo).
// normal (8e-4): 2o alvo, r = N.L da lanterna, a = 1 nos pixels de NPC com a normal do vertice; nulo sem o recurso (a luz usa a profundidade)
struct View { IDirect3DTexture9* color; IDirect3DTexture9* depth; IDirect3DPixelShader9* ps; bool has; float eps; IDirect3DTexture9* normal; };
bool Consume(IDirect3DDevice9* dev, View* out);   // out sempre preenchido (color/depth nulos sem buffer); true = vista de diagnostico ligada e pronta (out->ps valido)
bool IsSky(IDirect3DDevice9* d);                   // o vs atual e o Skydome (diagnostico do ceu)
void PollKeys();                                   // uma vez por quadro
// Fase 8e-1 (sonda, so log): logo antes de cada passada. pass = 1 ou 2 (ordem no quadro); vista e projecao do jogo (row-vector, como o D3DX).
void SetPassCamera(int pass, int eye, const float view[16], const float proj[16]);
// Fase 8e-1: formatos e tamanhos aceitos para o mapa de sombras (NULL, INTZ, R32F, D24X8); cria e solta na hora. Uma vez, fora das passadas.
void ProbeFormats(IDirect3DDevice9* dev);
void Release();                                    // antes de um Reset do device
}
