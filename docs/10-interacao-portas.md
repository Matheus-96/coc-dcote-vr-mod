# Interação pela mão e portas — ponto de partida das fases 7d e 7e

Escrito em 2026-12-12 para retomar sem o histórico do chat. Decisões do usuário: `04-decisoes.md`, rodada 5. Endereços e campos: `01-alvo-e-engenharia-reversa.md`, "Interação e portas". Medições: `07-diario.md`, entradas "Sonda de interação". Aqui fica só o que falta para implementar.

## Antes de começar
- O usuário é **canhoto** e usa `Hand=L`; a mão da arma vem de `arms::GunHand()`, nunca fixa na direita.
- Instalar (`scripts\deploy.bat`) só com o jogo fechado. O ini do jogo não é sobrescrito pelo deploy: chave nova tem de ser acrescentada à mão.
- Antes de o usuário reabrir o jogo, copiar o `cocvr.log` (cada execução pode sobrescrevê-lo).

## O que já existe
- `gamenodes.h`: leitura segura de pontos e portas (`ReadNode`, `ReadDoor`, `LivePos`, `ForEachNode`). `doorprobe.cpp`: sonda, só log; os hooks de `0x53d700`/`0x53dae0` são do `handuse.cpp`.
- `cocvr.cpp`, `ApplyHead`: converte os dois controles para o mundo do jogo (bloco `doorprobe::Enabled()`).
- `vr::GetPad`: `presses[BtnLGrip/BtnRGrip]` conta apertos; `btn[]` é o estado.
- `vr::Haptic(mão, intensidade, segundos)`: vibração.
- `arms::GunHand()`: controle que segura a arma (-1 = sem arma), já considerando `Hand=L`.

## Fase 7d — o grip dispara a ação (funcional em 2026-12-12, testada em portas de girar)
`handuse.cpp`; desenho, roteiro de teste e linhas de log na entrada "Fase 7d" de `07-diario.md`. O A continua pelo olhar.
Ainda a conferir: com arma, só a mão livre age; itens, gavetas e botões; NPCs não disparam pelo grip.

## Onde parou (2026-12-12)
Abrir portas andando (`WalkDoors=1`) e grip em notas e objetos de examinar (`ExamineNodes=1`, `ExamineCm=30`) **testados e aprovados no headset**, com commit. `HoldDoors=0`. Falta conferir: gaveta, botão, NPC e só a mão livre com arma empunhada.

## Fase 7e — a porta segue a mão (testada em 2026-12-12; funciona, mas o usuário preferiu não usar)
`doorhold.cpp`, desligada com `HoldDoors=0`. No lugar: grip na maçaneta (7d) ou andar contra a porta (`WalkDoors=1`, `handuse.cpp`), aprovado no headset. Ver a entrada "2º teste" em `07-diario.md`.

## Ainda não medido
| O quê | Para quê | Como |
|---|---|---|
| Item para pegar, gaveta, botão | 7d | Grip encostado no objeto com `[DoorProbe] Enable=1` (já ligado no ini do jogo), depois o A; ver `MARCA` no log |
| Porta bloqueada pelo jogador ou NPC | 7e | Fechar ou abrir com o corpo no caminho; ver `BLOQUEADA` |
| DoorAnimated, ferrolho e portas quebráveis | 7d | Só em fases posteriores |
