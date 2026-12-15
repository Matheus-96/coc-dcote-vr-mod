// melee.h - fase 12b: corpo a corpo pelo movimento do controle (decisoes: docs/04, rodada 16). [Melee] no cocvr.ini.
#pragma once
#include "arms.h"

namespace melee {
// Instala o hook de impacto (0x5ef700) se [Melee] Enable=1 e o exe conferir. Antes da sonda 12a (as duas usam 0x5ef700).
void Init(const char* iniPath, bool codeOk);
bool Enabled();
// Referencial do quadro (o mesmo dos bracos), uma vez por quadro de gameplay.
void OnFrame(const arms::Frame& f);
// Thread do jogo, logo depois da atualizacao dos bracos (0x542850): detecta o golpe e chama o teste de acerto do jogo.
void OnArmsUpdate();
// Gatilho nao ataca com faca/pe de cabra enquanto o gesto estiver ligado (input.cpp descarta a acao 14).
bool BlockFire();
}
