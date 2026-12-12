// input.h - fase 5: controles Touch -> DirectInput8 do jogo (teclado e mouse injetados nas leituras do jogo).
#pragma once

namespace input {
// Instala o hook da IAT de DirectInput8Create. bindTable = a tabela de teclas do jogo (0x79f0f0) pode ser lida (exe conferido).
void Init(const char* iniPath, bool bindTable);
// Frame do jogo: true = gameplay (camera do jogador), false = menu/loading/cutscene sem camera.
void SetGameplay(bool on);
// Yaw do corpo do jogo (rad, antes do giro da cabeca), uma vez por frame: calibra contagens do mouse por grau.
void OnHeading(float rad);
// Modo menu estavel (cursor do jogo ativo ha >= 0,15 s, ou sem camera do jogador).
bool MenuActive();
// Um toque da acao "usar" (fase 7d), como se o botao A fosse apertado e solto. So vale em gameplay.
void PulseUse();
}
