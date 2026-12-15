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

## 2. Fase 9b: controles por ação e captura pelo controle (2026-12-14, na v0.6.0)
**Feito:** aba Controles da GUI com uma linha por ação; toque e segurar (1,5 s) no mesmo botão; captura do botão pelo controle (`cocvr-capture.exe`).

**Testar:** roteiro completo no diário, entrada "Fase 9b". Resumo:
1. VD conectado, jogo fechado: `cocvr-capture.exe` num console mostra `STATE 5`, `READY` e `X down/up`.
2. GUI → Controles → "Capturar": o botão aparece; segurar 1,5 s = "(segurar)".
3. Um botão com toque e segurar (ex.: B inventário / B segurado cura): cada um faz só o seu; vibra no segurar.
4. "Atirar" em outro botão: nos menus o gatilho da arma continua clicando.
5. Repetir 2 e 3 com `Hand=L`.

**Log:** linhas `Controles: botao`.

## 3. Restos da fase 7c (mão de apoio)
1. Carabina e Tommy gun: recarregar com a mão de apoio presa.
2. Trocar de arma com a mão presa.

## 4. Restos da fase 8g (lanterna em arma de duas mãos)
O log da v0.5.0 mostrou o feixe no cano com carabina e Tommy gun. Faltam a espingarda e a lightning gun: feixe segue o cano, mão presa e solta, nos dois olhos.

## 5. Céu nos dois olhos (2026-12-13)
Correção do cull do céu no olho esquerdo instalada; o diário não registra a aprovação. Confirmar: em lugar aberto, céu nos dois olhos (fechar um de cada vez).
