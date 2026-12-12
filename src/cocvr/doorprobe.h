// doorprobe.h - sonda de interacao (antes da fase 7d): pontos de acao e portas. So log, nao altera o jogo. [DoorProbe] Enable=1.
#pragma once

namespace doorprobe {
// Instala os hooks se [DoorProbe] Enable=1 e o exe for o esperado. Chamar depois de MH_Initialize.
void Init(const char* iniPath, bool codeOk);
bool Enabled();
// Uma vez por quadro de gameplay: olho e controles (centro da palma) no mundo do jogo. hand[0] = esquerda.
void OnFrame(const float eye[3], const float hand[2][3], const bool handOk[2]);
// Chamados pelo dono dos hooks de 0x53d700 (escolha do alvo; node = o que o jogo vai usar) e 0x53dae0 (acao), handuse.cpp.
void OnPick(void* mgr, void* node, int itemMode);
void OnActBegin();
void OnActEnd();
}
