# Changelog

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
