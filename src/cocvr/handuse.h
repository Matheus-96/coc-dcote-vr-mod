// handuse.h - fase 7d: interacao pela mao. Mao perto do alvo + grip = "usar" do jogo naquele alvo. [HandUse] no cocvr.ini.
#pragma once

namespace handuse {
// Dono dos hooks de 0x53d700/0x53dae0 (repassa para a sonda). Chamar depois de doorprobe::Init.
void Init(const char* iniPath, bool codeOk, bool vrOn);
bool Enabled();
// Corpo do jogador no mundo do jogo: olhos, frente e direita (horizontais). O analogico esquerdo anda nessa base.
struct Body { float pos[3], fwd[3], right[3]; };
// Uma vez por quadro de gameplay. hand = controles no mundo do jogo (0 = esquerda). gunHand: mao que segura a arma (-1 = nenhuma).
// busy = a mao esta ocupada com outra coisa (ajuste da arma): nada dispara.
void OnFrame(const float hand[2][3], const bool handOk[2], int gunHand, bool busy, const Body& body);
// Painel/cutscene: esquece o alvo e o pedido pendente.
void Release();
}
