// cull.h - Qp-B: corte por distancia dos objetos do mundo (decisoes: docs/04, rodada 20). [Cull] no cocvr.ini.
#pragma once

namespace cull {
// Instala o gancho na coleta de objetos visiveis (0x477a70) e troca a chamada do teste de esfera (0x477b6a).
// So o ini manda: [Cull] Enable=1 liga em qualquer modo (PC ou ponte). O ini e conferido a cada 2 s e relido se mudou (ajuste por adb durante o jogo).
void Init(const char* iniPath, bool codeOk);
// -1 = nao instalado, 0 = instalado e desligado pelo ini, 1 = cortando (vai na linha Perf:)
int State();
}
