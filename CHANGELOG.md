# Changelog

## v0.3.0 (2026-12-13)

### Novo
- **Andar físico** (`[VR] RoomScale=1`): o corpo do jogo segue a cabeça quando você anda no espaço real. Ajustes: `RoomScaleMs`, `RoomScaleMaxCm`.
- **Escadas de mão**: inclinar a cabeça para baixo/cima e empurrar o analógico para a frente desce/sobe (`[VR] LadderPitchDeg=25`; 0 desliga).
- **Lanterna mais forte e longa, com facho visível no ar** (fase 8f): `RangeM=18`, queda por `BeamFalloff`, facho volumétrico sem sombra com alcance próprio (`BeamVol`, `BeamVolRangeM`, `BeamVolSteps`). **F10** liga/desliga e relê o ini.
- **Cenas em que o jogo gira o corpo** (ex.: close no corpo pendurado): com o analógico direito parado, o yaw da cabeça é zerado enquanto a cena gira, então a câmera olha para onde a cena manda mesmo com você virado fisicamente. `[VR] ScriptedTurn=1`, `ScriptedTurnDeg=6`; 0 desliga.

### Observações
- Conversas com NPC ainda não foram testadas com o giro scriptado.
- Ao atualizar, extrair o zip sobrescreve o `cocvr.ini`; quem mudou valores (ex.: `Hand=L`) precisa refazê-los.
- `CamDriveLog=1` grava no log uma sonda da câmera girada pelo jogo (só diagnóstico).

## v0.2.0 (2026-12-12)

### Novo
- **Sombras da lanterna** (fase 8e-3): cenário, personagens e móveis projetam sombra com borda suave, nos dois olhos. Braços, arma e a própria lanterna não projetam. **F3** liga/desliga. Ajustes em `[Light]`: `Shadows`, `ShadowSize`, `ShadowSoftPx`, `ShadowBiasMm`, `ShadowSlope`, `ShadowRasterSlope`.
- **Personagens sem facetas sob a lanterna** (fase 8e-4): a luz usa a normal suavizada do modelo e o relevo da roupa e da pele. **F2** compara com o modo anterior. `[Light] NpcNormal`, `NpcNormalKey`.
- **Altura da cabeça reposta ao voltar ao jogo** depois de menu, pausa ou cutscene (só a altura; direção e posição ficam). `[VR] AutoHeightReset=1`; 0 desliga. **Ainda não testado no headset.**

### Observações
- No modo do feixe antigo (F4) não há sombra.
- Ao atualizar, extrair o zip sobrescreve o `cocvr.ini`; quem mudou valores (ex.: `Hand=L`) precisa refazê-los.

## v0.1.0 (2026-12-12)

Primeira release: estéreo e cabeça controlando a câmera, braços e armas nos controles Touch (IK, `Hand=L` para canhotos), interação pela mão (portas, notas, itens), painel curvo para menus e cutscenes, cursor pelo controle, lanterna com luz sobre a cor da textura, escurecimento, personagens e móveis iluminados como o cenário.
