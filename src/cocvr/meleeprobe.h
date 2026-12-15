// meleeprobe.h - fase 12a: sonda do corpo a corpo. So log, nao altera o jogo. [MeleeProbe] Enable=1.
// Eventos dos estados dos bracos (tempos, tipos, sons), teste de acerto (CoCWeapons::Fire), impactos, empurrao de objetos e quebra de portas.
#pragma once

namespace meleeprobe {
// Instala os hooks se [MeleeProbe] Enable=1 e o exe for o esperado. Chamar depois de MH_Initialize.
void Init(const char* iniPath, bool codeOk);
}
