# Testes pendentes no headset

Fila do que está instalado e ainda não foi visto no headset. Ao aprovar ou reprovar, registrar no `07-diario.md` e tirar daqui.
Depois de cada sessão, enviar o `Engine\scripts\cocvr.log`.

## 1. Usar item do inventário com o corpo virado (2026-12-15)
**Feito:** o "usar item" do inventário procurava o alvo para onde o corpo do jogo apontava (sem o giro físico da cabeça e com a inclinação do mouse). Agora usa a direção da cabeça (giro e inclinação) do último quadro antes de abrir o inventário. `[VR] ItemUseHeadAim=1` (0 desliga). Detalhes no diário, mesma data.

**Testar:**
1. Sem usar o analógico, virar o corpo fisicamente ~90°, olhar para o pedestal, abrir o inventário e usar o cristal: deve aceitar.
2. Repetir olhando para longe do alvo: deve recusar, como antes.
3. Alvo baixo (olhando para baixo): deve aceitar.
4. Escada de mão: continua subindo/descendo pela inclinação da cabeça.

**Log:** linhas `Usar item` (diferença de yaw entre o jogo e a cabeça; alvo achado ou 0).

## 2. Golpe pelo movimento, fase 12b (2026-12-15)
**Feito:** faca e pé de cabra atacam pelo movimento do controle (o gatilho não ataca mais com elas); pistola e revólver dão coronhada pelo movimento. Um acerto com dano por golpe, vibração no acerto, som do golpe no ar (faca e pé de cabra). `[Melee]` no ini; `Gesture=0` devolve o ataque ao gatilho.

**Testar:**
1. Calibrar primeiro (faca e pé de cabra; pistola/revólver se a coronhada errar): Insert liga; encoste a frente do controle livre na **ponta** da arma e aperte o grip dele; depois no **cabo** (fim da empunhadura) e aperte o gatilho dele. Vibra curto a cada gravação. Insert desliga.
2. Golpear no ar: som do golpe, sem vibração.
3. Mover devagar: nada acontece.
4. Golpear parede ou móvel: vibra.
5. Um inimigo (save com inimigo): leva dano/morre.
6. Pistola e revólver: movimento rápido acerta coronhada; o gatilho continua atirando. Notar se mexer rápido ao mirar alerta inimigos (ruído).
7. Se houver: tábua ou objeto solto com o pé de cabra.
8. `[Melee] Gesture=0`: o gatilho volta a atacar com faca/pé de cabra.

**Log:** linhas `Golpe:` (`INICIO`, `ACERTO`, `fim`, `calibracao`).
