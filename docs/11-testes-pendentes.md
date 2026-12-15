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
