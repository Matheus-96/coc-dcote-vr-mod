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
Ainda a conferir: com arma, só a mão livre age; itens, gavetas e botões têm um dono diferente de `0x6907d8` (se não, ligar `ExamineNodes`); NPCs não disparam pelo grip.

## Fase 7e — a porta segue a mão
- Só portas de girar (vtables `0x6908b0`, `0x6910f8`, `0x691210`, `0x693d48`). Eixo vertical na raiz `+0x84`; fechada = `+0x198`, aberta = `+0x188`; medido: 90° em 1,0 s.
- Ângulo pela mão: direção raiz → mão no plano horizontal, menos o desvio no instante em que agarrou, limitado entre fechada e aberta; aplicar por `0x50d420(quat, sentido)`.
- Soltar: ir para o lado mais próximo por `0x50c9b0` (abrir) ou `0x50cb50` (fechar); as duas partem da rotação atual [hipótese: funcionam a partir do meio]. As duas partem da rotação atual (lido no código); argumentos em `01`, "Detalhes do usar".
- **Primeiro passo: teste ativo**, atrás de uma chave desligada no ini: (1) `0x50d420` aceita ser chamada fora da animação? (2) terminar a partir do meio dá som, estado e script certos? Planos B em `04-decisoes.md`, rodada 5.
- Bloqueada: `0x50d420` desfaz o giro e muda `+0xa4` para 9 ou 10, o que pode fazer a porta voltar sozinha enquanto a mão a segura. Nunca observado em execução.

## Ainda não medido
| O quê | Para quê | Como |
|---|---|---|
| Item para pegar, gaveta, botão | 7d | Grip encostado no objeto com `[DoorProbe] Enable=1` (já ligado no ini do jogo), depois o A; ver `MARCA` no log |
| Porta bloqueada pelo jogador ou NPC | 7e | Fechar ou abrir com o corpo no caminho; ver `BLOQUEADA` |
| DoorAnimated, ferrolho e portas quebráveis | 7d | Só em fases posteriores |
