// armprobe.h - fase 7a: sonda dos bracos do jogador (so log, nao altera o jogo). Ligada por [ArmProbe] Enable=1.
#pragma once

namespace armprobe {
// Instala os hooks da sonda se [ArmProbe] Enable=1 e o exe for o esperado. Chamar depois de MH_Initialize.
void Init(const char* iniPath, bool codeOk);
bool Enabled();
// Os hooks de 0x542850 e 0x4ea5d0 sao do arms.cpp (um hook por endereco); ele chama estas duas depois do original e do IK.
void OnArmsUpdate(void* self);
void OnBarrel(void* self, void* ret);
// Chamado no fim do UpdateView da camera do jogador (ordem bracos x camera, FOV/zoom).
void OnUpdateView(void* cam);
// Chamado no inicio do SetProjection com o FOV pedido pelo jogo (antes do override do VR): detecta zoom ao mirar.
void OnSetProjection(void* cam, float fov);
}
