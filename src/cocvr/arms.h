// arms.h - fase 7b: bracos do jogador presos aos controles Touch (IK de dois ossos por braco). [Arms] no cocvr.ini.
#pragma once
#include "vr.h"

namespace arms {
// Referencial do corpo no quadro (o mesmo usado para desenhar os olhos) + amostra cabeca/olhos/maos.
struct Frame { float right[3], fwd[3], up[3], pos[3], refYaw, refPos[3], scale; vr::Stereo st; };
// Dono dos hooks de 0x542850 (bracos) e 0x4ea5d0 (origem do tiro); a sonda 7a e chamada daqui. Depois de armprobe::Init.
void Init(const char* iniPath, bool codeOk, bool vrOn);
bool Enabled();
// Camera do quadro pronta: guarda o referencial e refaz o IK (o gancho dos bracos pode ter rodado com a camera do quadro anterior).
void OnFrame(const Frame& f);
// Logo antes de desenhar: refaz com a amostra do quadro (a dos olhos), caso a animacao tenha rodado depois da camera.
void BeforeRender();
// Painel/cutscene: devolve os ossos a animacao do jogo.
void Release();
}
