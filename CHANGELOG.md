# Changelog

## v0.8.1 (2026-12-15)

### Mudado
- **O grip não tem mais atalho de botão** (`LGrip`/`RGrip` em `[Controls]`): conflitava com as ações. O grip só interage pela mão (portas, itens, notas).
- **Removido o atalho de teste que dava todas as armas** (`GiveWeaponsCombo`, tecla F11 e `GiveAmmo`): apertar sem querer estragava o jogo.
- Helper de config sem esses campos.

## v0.8.0 (2026-12-15)

**Atenção: as novidades desta versão foram aprovadas no Quest 2 standalone (jogo rodando no próprio headset), mas não foram testadas no PC com Virtual Desktop.** Se algo falhar no PC, use a v0.7.0.

### Novo
- **Versão sem PC (CoC Standalone):** o jogo e este mod rodam direto no Quest 2 pelo [fork do Winlator](https://github.com/Matheus-96/winlator-app/releases/latest) (instalação por APK, sem PC). Este mod ganhou o modo `Backend=Bridge` para isso; no PC o padrão continua `Backend=OpenXR` e nada muda.
- **Corpo a corpo pelo controle:** golpe com faca e pé de cabra e coronhada com pistola/revólver pelo movimento do controle (`[Melee]`, ligado por padrão; `Enable=0` devolve o botão).
- **Corte de objetos por distância** (`[Cull]`, desligado por padrão): ajuda o desempenho em áreas abertas.
- Atalho de teste dos dois analógicos para pegar todas as armas (`GiveWeaponsCombo`, desligado por padrão) e linha de desempenho no log (`PerfLog`, desligado).

### Observações
- Os controles por ação, segurar e captura da v0.6.0 seguem sem confirmação no headset.
- O golpe e o corte por distância foram aprovados só no Quest; no PC o ajuste fino pode variar.

## v0.7.0 (2026-12-14)

### Novo
- **Legendas 3D:** as falas aparecem num painel solto no mundo, um pouco abaixo do horizonte, com o nome de quem fala. Ele acompanha você andando e, no giro, só depois de ~30°. Parede, braço e iluminação não o afetam.
- A legenda original some enquanto o painel a substitui. Menus e cutscenes continuam como antes; com as legendas desligadas no jogo, nada aparece.
- Ajustes na aba **Geral/Display** da GUI ou em `[Subtitles]` no `cocvr.ini`: distância, altura, tamanho, folga no giro e desligar.

### Observações
- HUD, avisos e dicas do jogo continuam na borda da visão.
- Os controles por ação, segurar e captura da v0.6.0 seguem sem confirmação no headset.

## v0.6.0 (2026-12-14)

**Atenção: as novidades desta versão ainda não foram testadas no headset.** Se algo nos botões falhar, use a v0.5.0.

### Novo
- **Controles por ação na GUI:** uma linha por ação (jogo, roda de armas, print, lanterna), com vários botões por ação e aviso quando um botão sai de outra.
- **Segurar:** A, B, X, Y e cliques dos analógicos aceitam uma segunda ação após 1,5 s, com vibração (chaves `<botão>_Hold` e `HoldMs` em `[Controls]`).
- **Capturar botão pelo controle** (`cocvr-capture.exe`, headset conectado e jogo fechado). **Experimental:** não se sabe se o Virtual Desktop entrega os botões a esse auxiliar.

### Mudanças de comportamento
- Botão com ação de segurar: o toque dispara ao soltar, como pulso curto (ação sustentada não funciona nele).
- Dar ao botão da roda (Y) outra ação de toque ou uma de segurar **desliga a roda**.
- Nos menus, só o gatilho da mão da arma clica, mesmo com "Atirar" em outro botão.
- Segurar só vale no jogo; em menus e cutscenes o botão age ao apertar.
- O botão extra da lanterna passou para a aba Controles da GUI.

### Observações
- O `instalar.bat` mantém seu `cocvr.ini`; a GUI acrescenta as chaves novas quando você as usar.

## v0.5.0 (2026-12-13)

Primeira release publicada desde a v0.3.0; inclui o que estava na v0.4.0.

### Novo
- **Roda de armas**: segurar **Y**, mover a mão até o item e soltar (armas, mãos vazias e lanterna). Toque no Y volta à última arma e pula cena.
- **Mão de apoio** na espingarda, Tommy gun e carabina: aproximar a mão livre do cano prende; a mira vai da mão da arma à de apoio (**F1** alterna). A lightning gun fica só com a mão da arma.
- **Lanterna com arma de duas mãos**: o feixe sai do ponto de apoio e segue o cano. Testada pouco no headset; a lightning gun não foi conferida.
- **Print pelo controle**: clique do analógico direito (além de F9), `[VR] ShotButton`.
- `instalar.bat` cria o atalho **Configurar CoC VR** na raiz do jogo.

### Corrigido
- Céu aparecia só no olho direito.

## v0.4.0 (2026-12-13)

### Novo
- **`cocvr-config.exe`, interface gráfica para o `cocvr.ini`** (fase 9): .exe único, sem Python. Edita o ini no lugar (comentários e ordem preservados), com controles por tipo (sliders, caixas, teclas, mapeamento de botões) e dicas por campo.
- **Restaurar e backups:** padrão por campo, aba ou global. Antes do reset global grava `cocvr.ini.bak-AAAAMMDD-HHMMSS`. Opção de manter `[ArmsGrip]` e a altura dos olhos. Menu Backups lista e restaura as cópias.
- **Perfis nomeados** (ex.: Padrão, Conforto máximo): salvar, carregar e apagar, em `%APPDATA%\cocvr-config\profiles`.
- **Instalação em um passo:** o zip da release espelha a pasta do jogo e traz `instalar.bat` (acha o jogo pelo registro da GOG e **não sobrescreve** o `cocvr.ini` existente). Copiar a pasta `Engine` à mão também funciona.
- Scripts: `build-gui.bat` (gera o .exe), `package.bat` (monta o zip), `deploy.bat` instala também a GUI.

### Observações
- O mod em si (`cocvr.asi`) é o mesmo da v0.3.0; só a GUI e a instalação mudaram.
- O .exe da GUI foi testado só numa máquina com Python; o Windows pode mostrar o aviso do SmartScreen (binário sem assinatura).
- README: instalação por release é o caminho principal; compilar virou opcional.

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
