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

## 3. CoC Standalone: resolução cheia, sem granulado e corte por distância (2026-12-15)
**Feito (Quest):** Qp-A (olhos 1024x768 cada, sem espremer, `[VR] BridgeWide=1`), `FilmGrain=0` no `CoCHD.ini` e Qp-B (`[Cull] Enable=1`, `DistCm=4000` = 40 m). Detalhes no diário, mesma data.

**Testar** (mesmo save e lugar pesado da P2, de preferência na rua à noite: dentro de casa o jogo já descarta quase tudo que está longe, o ganho esperado é em área aberta):
1. Imagem visivelmente mais nítida; sem granulado.
2. Controles respondendo normalmente (a janela nova não pode tirar o foco do jogo).
3. Nada sumindo ou surgindo perto; olhar longe na rua: o que some a ~40 m incomoda? **Inimigos e NPCs distantes continuam visíveis?** (o log por tipo `t0`–`t7` ainda não diz qual tipo é personagem).
4. fps nos trechos que caíam a 16–28.
5. Antes/depois do corte no mesmo lugar: duas passadas curtas (uma com `Enable=1`, outra com `0`) ou, com o adb ligado, trocar no meio do jogo só o `Enable` do `[Cull]` (o ini tem vários `Enable`):
   `adb shell "sed -i '/^\[Cull\]/,$ s/^Enable=.*/Enable=0\r/' /sdcard/Download/CoC/Engine/scripts/cocvr.ini"` (para religar, `Enable=1`).

**Enviar:** `cocvr.log` (linhas `Ponte: janela dos olhos`, `Ponte: quadro ... destino`, `Corte:`, `Perf:` com `corte N`) e, se possível, logcat `CocXR` (`janela escolhida: 2048x768`, `faixa lida`).

**1º teste (2026-12-15):** fps aceitável, granulado resolvido; a imagem ainda pula ao girar a cabeça. Itens 1 (nitidez) e 3 (objetos) ainda sem resposta.

**Qp-A2 instalada (imagem pulando ao girar):** o app só desenha quadros inteiros, conferidos nos quatro cantos. Testar girando a cabeça no mesmo lugar:
1. Pulo some ou diminui? É grande (o mundo balança) ou pequeno (tranco/imagem dupla)?
2. A/B com o adb: `adb shell setprop debug.cocxr.sync 0` (como antes) e `1` (novo, padrão); vale em ~1 s, sem reiniciar.
3. fps e controles iguais ao 1º teste.

**Enviar:** `cocvr.log` (`Perf:` com `giro corpo` e `base corpo/casada/camera`); o logcat já grava em `logs/qpa2` se o adb estiver ligado (`sync 1 | quadros novos ... | pela metade`).
