// arms.h - fase 7b: bracos do jogador presos aos controles Touch (IK de dois ossos por braco). [Arms] no cocvr.ini.
#pragma once
#include "vr.h"

namespace arms {
// Referencial do corpo no quadro (o mesmo usado para desenhar os olhos) + amostra cabeca/olhos/maos.
struct Frame { float right[3], fwd[3], up[3], pos[3], refYaw, refPos[3], scale; vr::Stereo st; };
// Dono dos hooks de 0x542850 (bracos) e 0x4ea5d0 (origem do tiro); a sonda 7a e chamada daqui. Depois de armprobe::Init.
void Init(const char* iniPath, bool codeOk, bool vrOn);
bool Enabled();
bool LeftHanded();                                 // [Arms] Hand=L em uso (valido depois de Init); com os bracos desligados, o valor do ini
bool Adjusting();                                  // modo de ajuste da arma (F7) ligado
void SetHold(int ctl);                             // fase 8c: controle (0 esq, 1 dir) cuja mao segura a lanterna: dedos fechados em volta do cabo; -1 = nenhum
int SupportHand();                                 // fase 7c: controle (0 esq, 1 dir) da mao de apoio presa na arma de duas maos; -1 = nenhum
// fase 8g: origem e direcao (LOCAL do OpenXR, metros) do feixe na arma de duas maos: ponto de apoio e cano; false = sem leitura neste quadro
bool LampRay(float pos[3], float dir[3]);
int GunHand();                                     // controle que segura a arma agora: 0 esquerdo, 1 direito, -1 sem arma
bool CurrentWeapon(int* idx, bool* shown);       // arma atual do jogo (indice em CoCWeapons) e se esta erguida; false = sem leitura recente
int WeaponId();                                    // ID do no da arma em maos, -1 sem arma
bool WeaponAxes(float rows[9], float pos[3]);      // fase 12b (so log): eixos X/Y/Z unitarios e posicao do no da arma no mundo do jogo
bool TwoHanded();                                  // arma em maos que exige as duas maos (nao e revolver, coltsemi, pe de cabra nem faca)
// Dentro de DrawIndexedPrimitive: a malha deste desenho esta refletida (Hand=L), logo o culling tem de ser trocado.
bool MirroredDraw();
bool OwnDraw();                                    // o desenho que acabou de passar por MirroredDraw e malha na escala dos bracos (bracos/mao/arma)
bool DrawHooks();                                  // fase 8e-2: ganchos de desenho instalados (Hand=L); sem eles OwnDraw e sempre false
int DrawKind();                                    // fase 8e-1: 1 = dentro do desenho com skinning (0x4729c0), 2 = rigido (0x471750), 0 = fora (ganchos so com Hand=L)
void CullResult(int r);                            // so log: 0 = trocado, 1 = ja era NONE, 2 = GetRenderState falhou
// Camera do quadro pronta: guarda o referencial e refaz o IK (o gancho dos bracos pode ter rodado com a camera do quadro anterior).
void OnFrame(const Frame& f);
// Logo antes de desenhar: refaz com a amostra do quadro (a dos olhos), caso a animacao tenha rodado depois da camera.
void BeforeRender();
// Painel/cutscene: devolve os ossos a animacao do jogo.
void Release();
}
