// doorhold.h - fase 7e: a porta de girar segue a mao enquanto o grip estiver apertado. [HandUse] HoldDoors no cocvr.ini.
#pragma once

namespace doorhold {
// Instala o gancho do passo da animacao (0x50d510) se HoldDoors=1. Chamar depois de MH_Initialize.
bool Init(const char* iniPath, bool codeOk);
// Logo depois de o "usar" do jogo comecar a mover a porta (estado 2 ou 3): a mao a segura. false = nao da para segurar (segue a animacao).
bool Begin(const unsigned char* door, int hand, const float handPos[3]);
// Uma vez por quadro de gameplay, com os controles no mundo do jogo.
void Update(const float hand[2][3], const bool handOk[2], const bool gripDown[2]);
// Solta: o jogo termina o movimento para o lado mais proximo.
void Drop(const char* why);
bool Holding(int hand);
const unsigned char* HeldDoor();                       // porta segurada (0 = nenhuma)
}
