// wheel.h - fase 10: roda de armas. Segurar o botao (Y) abre no lugar da mao; mover e soltar escolhe. [Controls] WeaponWheel.
#pragma once
#include <d3d9.h>
#include "vr.h"

namespace wheel {
void Init(int button, bool codeOk);       // indice vr::Btn*, -1 = desligada; codeOk = exe conferido (posse das armas)
int Button();
// Thread do jogo, a cada leitura de controle. playing = jogo sem menu/cena. Devolve em acts as acoes do jogo a apertar (bN).
int Update(const vr::Pad& p, bool playing, double now, int acts[2]);
bool Owns();                              // o aperto atual do botao e da roda: nao aplicar o destino normal (fica ligado depois de soltar)
bool Busy();                              // botao da roda apertado agora em gameplay (roda aberta ou prestes a abrir)
void Frame(const vr::Stereo& st);         // uma vez por quadro, com a amostra dos olhos
void Draw(IDirect3DDevice9* dev, int eye, unsigned w, unsigned h, float tanH, float tanV);   // por cima da imagem ja pronta do olho
}
