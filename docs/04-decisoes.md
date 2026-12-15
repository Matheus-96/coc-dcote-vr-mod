# Decisões tomadas

Texto migrado do AGENTS.md original em 2026-12-11. Marcação de confiança: sem marca = observado; **[web]** = fonte externa não testada; **[hipótese]** = a confirmar.

## Decisões

Tomadas em 2026-12-11 (sessão de grill):

| Tema | Decisão | Consequência |
|---|---|---|
| Ambição | Nível **C** primeiro (estéreo + 6DoF). ~~**D** é possibilidade futura, só mãos e armas flutuantes, **sem IK**~~ **Revertida em 2026-12-11 (rodada 4): D = braços do jogo nos controles com IK** | Não amarrar mira/arma à cabeça de forma que impeça passá-las para o controle depois |
| Conexão | **Virtual Desktop** | Runtime alvo: VDXR (32-bit pouco testado **[web]**); alternativas: SteamVR pelo próprio VD, ou host 64-bit. O Virtual Desktop Streamer ainda não está instalado no PC |
| Distribuição | Uso **pessoal** | Sem requisitos de publicação |
| Patch HD | Construir **em cima dele**; nosso mod é um plugin `.asi` separado | Cuidar da ordem dos hooks de `Present`/`Reset` |
| Código | Repositório git separado em `C:\Users\User1\Dev\coc-vr` (ainda não criado), com script de deploy para `Engine\` | Pasta do jogo fica fora do versionamento |

Rodada 2 (2026-12-11):

| Tema | Decisão |
|---|---|
| Primeiro passo | Protótipo descartável 32-bit D3D9 (cor diferente por olho + leitura da pose da cabeça) via Virtual Desktop, **antes** de tocar no jogo. Se o VDXR 32-bit falhar: SteamVR pelo VD ou host 64-bit |
| Entrada | Controles Touch (analógicos para andar/girar, botões para ações), mapeados pelo mod |
| Mira (etapa C) | Para onde a cabeça olha; analógico direito gira o corpo. Na etapa D passa para a mão |
| Giro | Suave e em degraus, configurável; **suave é o padrão** |
| Câmera tomada pelo jogo | Cabeça nunca perde a rotação. Balanço ao andar e tremores desligados; insanidade em versão suavizada; cutscenes que arrastam a câmera vão para tela virtual |
| Postura | Sentado, botão de recentralizar; agachar continua no botão |

Rodada 3 (2026-12-11):

| Tema | Decisão |
|---|---|
| Menus, inventário, diário, loading, vídeos | Painel curvo flutuante fixo no mundo, recentrável; cutscenes que tomam a câmera e vídeos usam o mesmo painel em tamanho de cinema |
| Taxa de atualização | Virtual Desktop a **120 Hz**, jogo a 60 FPS, reprojeção do runtime. Plano B: 72 Hz com o limitador do patch HD ajustado |
| Stack | C++ MSVC x86, CMake, MinHook, loader OpenXR 32-bit, entregue como plugin `.asi` |
| Primeiro marco | Capítulo 1 (`01_house`) jogável do início ao fim em estéreo, cabeça + controles Touch; acabamento de HUD/efeitos pode faltar |
| Testes | Janela espelho do olho esquerdo no monitor + log (pose, FOV, contagem de frames); headset só para julgamento humano (escala, conforto, profundidade) |

Rodada 4 (2026-12-11) — braços nos controles (nível D). Revê a Q1. Fatos de RE em `01-alvo-e-engenharia-reversa.md` (seção "Braços do jogador"):

| Tema | Decisão |
|---|---|
| Escopo | Braços do próprio jogo seguem os controles; cotovelo por IK. Mira sai da arma na mão; chave no ini para voltar à mira pela cabeça |
| Quando | **7a**: sonda só de log (desligada por padrão), pode rodar numa sessão de teste qualquer, antes do marco (a fase 5 já foi concluída). **7b**: ~~só depois do marco da fase 6~~ **antes da fase 6, com braços IK sempre visíveis (usuário, 2026-12-12)** |
| IK | Próprio do mod, dois ossos por braço, gravando pelas funções de nó do jogo (`0x564170`/`0x564c80`) depois de `CoCPlayerArms::Update` (`0x542850`). O `CoCPlayerArmIK` do jogo (só alcance de interação) serve de modelo, não é reaproveitado |
| Mão × controle | A mão nunca se separa do controle: o braço estica até ~15%; além disso o ombro acompanha |
| Ombros | Posição a partir do headset (offsets no ini); giro pelo yaw do corpo (`BodyYaw`) |
| Animações de arma (recarregar, trocar, sacar) | Rodam em volta da mão presa ao controle; chave para soltar durante a animação |
| Animações de alcance do jogo (`Ik*`) | Ignoradas no visual; a ação continua pelo "usar" |
| Usar / interagir | Continua pelo olhar da cabeça |
| Mãos visíveis | **Sempre**, com ou sem arma: conjunto `NoWeapon` + bit de visibilidade. Sem asset externo; se não der, mãos sem arma ficam para depois |
| Mão da arma | **Esquerda** por padrão, `Hand=L/R` no ini. Canhoto por espelhamento do conjunto braços+arma (reflexão na raiz + culling invertido no desenho deles); se quebrar, arma presa ao osso da mão esquerda |
| Armas de duas mãos | Direção só da mão da arma; a outra mão segue o próprio controle. **Refinado na Q25 (2026-12-12)**: a mão de apoio vem embutida no modelo da arma (subárvore filha da mão direita, [hipótese] ID 252); ela é escondida e o braço livre do esqueleto (IDs 313→316, com dedos) vai para o controle da outra mão com o mesmo IK. Encaixe da mão na arma por proximidade: depois (roadmap). **Premissa corrigida (2026-12-12, 7b)**: a ID 252 é outra arma, sempre escondida; nada a esconder. O braço esquerdo é ID 5→8 (confirmado no headset), simétrico ao direito 24→27; o 313→316 fica de fora |
| Corpo a corpo | ~~Pelo botão (animação do jogo)~~ **Revista na rodada 16 (2026-12-15): pelo movimento do controle** |
| Camadas de movimento | Balanço de caminhada e atraso da arma descartados; tremor de sanidade e recuo mantidos, suavizados, fator no ini |
| Origem do tiro | Posição real do cano (sem a projeção no plano do jogador), se a sonda confirmar que esse é o caminho do tiro |
| Mirar | Botão de mirar **descartado** (o deslocamento visual também). Bônus de precisão: **pendente**, avaliar no uso (pode nem ser necessário) |
| Botões | Atirar/recarregar seguem a mão da arma (com `Hand=L`: gatilho esq., X); analógicos inalterados. Grip da mão da arma só fecha os dedos |
| Dedos | Grip fecha a mão, gatilho dobra o indicador (por valor analógico), se houver ossos de dedo; com arma, pose da animação |
| `HeadNode` | Deixa de agir sobre os braços no modo mão |

Rodada 4 (fase 5, 2026-12-11, durante os testes):

| Tema | Decisão |
|---|---|
| Injeção dos controles | Touch → teclas/mouse nas leituras DirectInput do jogo, mapeados para **ações da tabela de teclas do jogo** (segue remapeamentos do menu de controles). Giro = deslocamento de mouse injetado (o yaw do jogo continua oficial) |
| Analógico direito | Horizontal gira (suave padrão; degraus opcional). **Para cima = pular, para baixo = agachar** (pedido do usuário), uma vez por movimento; nos menus vira cursor |
| Botões | A usar, B inventário (I), X recarregar, Y Backspace, gatilho dir. atirar, grip dir. mirar, gatilho esq. H, clique esq. Shift; grip esq. e clique dir. livres; Menu: toque = Esc, segurar = recentrar |
| Menus | A = Enter, B = Esc, analógico esq. = setas, analógico dir. = cursor, gatilho dir. = clique. O destino de cada botão fica **travado do aperto até soltar** (evita toque duplo quando a detecção de menu pisca) |
| Conforto | Vinheta e filtro de balanço existem, **desligados** por padrão (balanço medido 1–2 cm; tremores/insanidade não incomodaram) |
| Pendências aceitas para depois | Inventário esticado (com a 5b), HUD/legendas, processo preso ao fechar |

Rodada 5 (2026-12-12) — interação pela mão (fases 7d/7e). Complementa "Usar / interagir: continua pelo olhar" da rodada 4. Fatos de RE em `01-alvo-e-engenharia-reversa.md` (seção "Interação e portas"):

| Tema | Decisão |
|---|---|
| Interação | Aproximar a mão e apertar o grip, em tudo que hoje usa o "usar" (portas, gavetas, itens, botões…). NPCs continuam pelo olhar. Inclui os pontos de examinar, como notas (pedido de 2026-12-12), a até 30 cm |
| Portas de girar (**revista em 2026-12-12, depois do teste**) | Grip perto da maçaneta abre ou fecha inteira (7d), **ou** andar contra a porta fechada a abre. A porta seguindo a mão funcionou, mas o usuário não gostou: fica desligada (`HoldDoors=0`), e as linhas "Soltar no meio" e "Mão visível" só valem para ela. Antes: a porta segue a mão enquanto o grip estiver apertado (7e). Os outros tipos de porta só disparam a ação do jogo |
| Soltar no meio | O jogo termina o movimento para o lado mais próximo (aberta ou fechada) |
| Trancada ou emperrada | "Usar" normal do jogo (som, mensagem, chave) + vibração; a porta não se mexe |
| Qual mão | Com arma, só a livre; sem arma, as duas |
| Mão visível | Gruda no ponto segurado e solta se o controle se afastar mais de 25 cm. **Exceção** à regra "a mão nunca se separa do controle", só enquanto segura algo. Porta bloqueada: para, e a mão continua presa até esse limite |
| Aviso de alcance | Vibração curta ao entrar no alcance (**20 cm**, ajustável no ini; eram 15 antes da sonda); sem destaque visual |
| Ruído para NPCs | O fixo do jogo, uma vez por abertura |
| Botão A | Continua pelo olhar, como alternativa; chave no ini desliga a interação pela mão |
| Ordem | Sonda só de log (qualquer sessão de teste) → 7b → 7d → 7e |

Regras para o que medir (a 1ª pela sonda; a 2ª e a 3ª exigem gravar na porta, logo um teste ativo no início da 7e; a sonda só reúne indícios):

| Questão | Se a resposta for ruim |
|---|---|
| O ponto de interação fica na maçaneta? **Medido (4 portas de girar, 2 falsas): não, fica ≈ 31 cm à frente da porta, alinhado com ela.** **Regra decidida (2026-12-12)**: medir a mão até a linha entre os dois marcadores (até 13,9 cm em 12 toques) ou até o marcador único da porta falsa (até 16,3 cm em 4 toques), com alcance de **20 cm** em vez de 15 | Aumentar o alcance ou deslocar por tipo de porta; casos ruins ficam com o botão A |
| `0x50d420` aceita ser chamada a cada quadro, fora da animação? | Gravar a rotação direto e chamar só o teste de colisão do jogo; se falhar também, a porta fica como na 7d |
| Terminar o movimento a partir do meio funciona (som, scripts)? | A porta volta para a posição de onde saiu |

Rodada 6 (2026-12-12) — lanterna e escurecimento (fase 8). Fatos do jogo em `01-alvo-e-engenharia-reversa.md` (seção "Luz, lanterna e escuridão"):

| Tema | Decisão |
|---|---|
| Objetivo | Clima. Lanterna só visual: não muda IA nem furtividade |
| Escurecimento | Curva que esmaga sombras e meios-tons e preserva os claros, no nosso passe de gamma. Sempre ligado (independe da lanterna), força e ponto de corte no ini, **F12** liga/desliga para comparar. Só na imagem 3D; o painel curvo (menus, inventário, cutscenes) não escurece. HUD e legendas escurecem por enquanto (resolver com a pendência do HUD). Mexer por fase (ambiente/neblina) só se a curva ficar ruim em alguma |
| Lanterna | Elétrica de mão, feixe em cone: ~20° miolo / ~35° borda, ~10 m com queda gradual, levemente amarelada; sem facho no ar, sem tremulação, **sem sombras por enquanto**. Disponível desde o início, sem bateria. Tudo no ini |
| Mão | A livre (direita com `Hand=L`), sem arma ou com arma de uma mão (revólver, coltsemi, pé de cabra, faca). Com arma de duas mãos ela some e se apaga; ao voltar para uma de uma mão, volta acesa se estava ligada |
| Botão | Clique do analógico direito (`RStick`), configurável. Com arma de duas mãos não faz nada. O grip da mão da lanterna continua interagindo, com ela acesa |
| Técnica | Passe nosso: ler a profundidade da cena e iluminar os pixels dentro do cone que sai do controle (desfazer o escurecimento e clarear). Antes, sonda para provar que a profundidade é legível no D3D9 via 9On12; se não for, investigar o `Projector1` do jogo. `CoCDOBLightCone` descartada (objeto por fase, RE pesada, afetaria a furtividade) |
| Modelo | Primeiro sem modelo (mão fechada, feixe saindo dela). Depois procurar a malha de `NPC_TORCH`; reserva: cilindro simples desenhado pelo mod |
| Ordem | 8a sonda da profundidade + curva de escurecimento → 8b feixe → 8c modelo. Nenhuma começa sem autorização |

Rodada 7 (2026-12-12): melhoria da luz da lanterna (fase 8d). O feixe da 8b/8c foi aprovado, mas clareia a imagem final (textura × luz fixa do jogo), sem normal e sem sombra. Incômodos apontados pelo usuário: luz chapada, sem volume (a), e falta de sombra (b). Fato: o adaptador aceita ps_3_0 (`PixelShaderVersion=0xffff0300`, sonda da 8a). Limite do D3D9: ps_3_0 só funciona com vs_3_0, então não dá para usar o vs 1.1 do jogo com um ps 3.0 nosso.

| Tema | Decisão |
|---|---|
| Técnica | **Shader próprio, variante G1 (buffer de cor da textura, híbrido)**: cada desenho do cenário estático (shaders de lightmap) é repetido com o **vs do próprio jogo** e um ps nosso simples que grava só a cor da textura, sem a luz fixa, numa textura à parte. O passe de gamma (que passa a ps_3_0) lê esse buffer e a profundidade INTZ e ilumina a cor da textura em vez da imagem final. Objetivo: preservar as texturas. Variantes descartadas nesta iteração: G2 (passe aditivo com vs/ps nossos 3.0, exige achar as matrizes nas constantes dos shaders do jogo) e G3 (substituir os 20 ps 1.1 e os vs do jogo) |
| Alcance | Só o cenário estático recebe o buffer. Personagens, móveis, braços, água e partículas continuam com o feixe atual (pixel sem cor de textura gravada → caminho antigo) |
| Composição | Luz **somada** à imagem escurecida: `escurecido + cor da textura × cone × queda × N·L × cor da luz`. `BeamGain`/`BeamLift`/`BeamSat` passam a valer só para o feixe antigo |
| Volume | Normal reconstruída da profundidade (diferença entre pixels vizinhos, ps_3_0). Se ficar facetada ou serrilhada: G2 (normal de vértice) |
| Feixe | Cone 20°/35°, 10 m, queda e cor 100/93/52 iguais ao aprovado, para comparar só a técnica. Brilho de partida calibrado para o centro ficar parecido com o do feixe aprovado; ajuste por um valor novo (`BeamLight`) |
| Comparação | `[Light] BeamModel=0/1` (0 = feixe aprovado da 8b/8c, mantido como reserva); **F8** alterna (`BeamModelKey=119`); **F6** mostra o buffer de cor da textura nos olhos (`AlbedoViewKey=117`, diagnóstico). Trocar no ini se o jogo usar F6/F8. **Corrigido na 8d-1**: F6 e F8 já são do mod (F6 alterna o espelhamento dos braços com `Hand=L`, F8 recentra), então a vista usa **F5** (`AlbedoViewKey=116`); a tecla do `BeamModel` da 8d-2 também tem de ser outra: **F4** (`BeamModelKey=115`, 8d-2) |
| Fora | Sombras em tela, facho no ar e especular. Padrão do spot e luz rebatida ficam para uma rodada própria |
| Sombras | Depois, pelo caminho do shader próprio (mapa de sombras), não em tela |
| Etapas | **8d-1**: sonda (shaders, estágios de textura, formatos de vértice e contagem dos desenhos do cenário por olho) + gravação do buffer + vista F6, sem luz nova. Sucesso: texturas reconhecíveis sem a luz fixa, 60 fps, os dois olhos iguais e sem atraso de um quadro. **8d-2**: luz nova com normal + F8. Nenhuma começa sem autorização |
| Desempenho | Se a 8d-1 derrubar os 60 fps (os desenhos do cenário dobram): primeiro gravar o buffer em meia resolução; se ainda cair, G1 é descartada e G2 volta à mesa |

Rodada 8 (2026-12-12): sombras da lanterna e NPCs claros (fase 8e). Pedido do usuário depois da 8d: "seguir para as sombras"; os NPCs ficam claros demais, como os objetos fora do buffer antes do `BeamObj`. Causa: os NPCs (`Skinning_*`) vão pelo feixe antigo, cujo `lift` clareia muito os pixels escuros. Registradores conferidos offline (`fxc /dumpbin`): `Skinning_*`, `Skinning_*_Shadow`, `Movable_NoLight_*` e `Movable_VertexLight_*` usam todos `matFinal` em c0–c3 (row_major); nos `Skinning_*` a paleta dos ossos começa em c9. Em `Skinning_0.pso`, s0 `lmTexBase` é a cor e t1 é o mapa de normais. O nome `ShaderDefines` na sonda da 8d-1 é o include, não o vs.

| Tema | Decisão |
|---|---|
| NPCs claros | **NPCs e móveis entram no buffer de cor da textura** (s0 = cor) e recebem a mesma luz do cenário. Muda o "Alcance" da rodada 7. O feixe antigo continua só para o que sobra (água, partículas, desenhos com mistura). `BeamObj` mais baixo no ini fica como paliativo |
| Projetores de sombra | Cenário + NPCs + móveis. **Braços e lanterna nunca projetam**, porque estão na origem da luz |
| Técnica | Mapa de sombras da lanterna (rodada 7): repetir os desenhos opacos com o **vs do jogo** e c0–c3 = mundo × vista-projeção da lanterna, num INTZ só de profundidade. Mundo = `matFinal` × inversa da vista-projeção do olho (em double), ou lido de `0x6f6fd0`; a sonda decide qual. Gravado **uma vez por quadro**, na **1ª passada** (olho direito, 1: cada olho passa pelo gamma logo ao fim da própria passada, então gravar na 2ª deixaria o 1º olho um quadro atrasado); o outro olho reaproveita. Frustum: ângulo da borda do cone, alcance de 10 m |
| Borda | **Suave** (PCF, várias amostras), com viés pela inclinação |
| Aplicação | A visibilidade multiplica a luz nos dois caminhos (buffer e feixe antigo) |
| Limite aceito | Objetos fora do campo de visão do olho já foram descartados pelo jogo e não projetam. Isso deve ser raro, porque a lanterna fica perto do olho |
| Etapas | **8e-1** sonda, só log: nome real dos vs; grupos Skinning/Movable; erro entre `matFinal` e mundo × vista-projeção do olho; como separar braços e lanterna dos NPCs; formatos `NULL`/INTZ 1024² aceitos no 9On12. **8e-2** NPCs e móveis no buffer (F4 compara com o antigo). **8e-3** mapa de sombras + PCF, com tecla própria para comparar. Nenhuma começa sem autorização |
| Desempenho | Se cair dos 60 fps: mapa em 512², depois só os desenhos dentro do cone |

Rodada 9 (2026-12-12): andar físico (room-scale). Relato: andando com o headset só a câmera se move; braços acompanham, mas colisão e "usar" ficam no corpo parado.

| Tema | Decisão |
|---|---|
| Corpo | **Sempre** segue a cabeça (sem zona morta): o deslocamento horizontal da cabeça vira velocidade somada à do analógico em `0x5471e0`; a física do jogo faz a colisão |
| Parede | A câmera **para na parede**: o desvio câmera−corpo fica limitado (`RoomScaleMaxCm=15`); o excesso é descartado |
| Ordem | Direto, sem sonda; `[VR] RoomScale=1` (0 desliga), log "Andar fisico" a cada 5 s para calibrar |

Rodada 11 (2026-12-13): GUI de configuração (fase 9), empacotamento.

| Tema | Decisão |
|---|---|
| Formato | **.exe único** (PyInstaller `--onefile --windowed`, PySide6), sem Python na máquina de destino. `schema.json` e `default.ini` embutidos |
| Build | `scripts\build-gui.bat` → `build\gui\cocvr-config.exe` (precisa `pip install pyinstaller PySide6`) |
| Entrega | `deploy.bat` copia o .exe para `Engine\scripts` junto do `cocvr.asi`; o `cocvr.ini` existente nunca é sobrescrito. A GUI acha o ini ao lado do .exe, pelo registro do GOG ou no caminho padrão. Perfis em `%APPDATA%\cocvr-config\profiles` |

Rodada 12 (2026-12-13): roda de armas (fase 10). Substitui o ciclo de armas no Y (instalado, nunca aprovado).

| Tema | Decisão |
|---|---|
| Abrir | Segurar Y no jogo; a roda surge na posição da mão, parada no ar, virada para o jogador |
| Escolher | Mover a mão até o item e soltar; no centro cancela; vibração curta a cada item |
| Itens | Armas possuídas, mãos vazias e lanterna, cada um em posição fixa |
| Lanterna | Só liga/desliga, sem trocar a arma; apagada e não selecionável com arma de duas mãos |
| Visual | Desenhado pelo mod, por cima do cenário: nomes primeiro, silhuetas depois; destacado maior e mais claro |
| Tempo | O jogo continua correndo |
| Toque no Y | Volta à última arma usada **e** envia pular cena (Backspace) sempre |
| Cenas e menus | Sem roda; Y só pula a cena |
| Idioma | Todo texto que o mod mostra dentro do jogo é em inglês (2026-12-13) |
| Clique do analógico direito | Fica sem função (deixa de ser a lanterna) |

Fato em aberto: o Y não pulou uma cena. O mapeamento (ação 19 = Backspace) confere com a tela de controles; [hipótese] a cena não foi reconhecida e o ciclo de armas consumiu o botão.

Rodada 14 (2026-12-14): controles por ação (fase 9b; regras gerais na linha 9b de `09`). Decidido na implementação:

| Tema | Decisão |
|---|---|
| Clique nos menus | Só o gatilho da mão da arma clica (`m0` fixo); o outro continua com o destino atribuído |
| Print e lanterna | Disparam no aperto, então ocupam o botão inteiro: atribuir um limpa toque e segurar; e vice-versa |
| Botão da roda | O toque no jogo é fixo (pular cena + última arma). Atribuir a roda a um botão põe `b19` nele (cenas e menus); dar a ele outra ação desliga a roda |
| Segurar | Só no jogo; em cena e menu o botão vale o toque normal, no aperto |

Rodada 15 (2026-12-14): legendas 3D no gameplay (fase 11). Critérios na linha 11 de `09`; endereços em `01`, seção "Legendas".

| Tema | Decisão |
|---|---|
| Desenho | Texto redesenhado pelo mod em camada OpenXR própria, com o texto lido do jogo. Parede, braço, arma e iluminação não afetam |
| Onde | Solta no mundo, ~1,2 m à frente, ~20° abaixo do horizonte; nunca colada ao visor |
| Acompanhar | Andando, vai junto na hora; girando, fica parada até ~30° e então desliza até a frente |
| Aparência | Texto em inglês, branco; nome de quem fala em outra cor; fundo escuro semitransparente; duração do jogo |
| Original | A legenda do jogo some no gameplay. Cutscenes: nada muda (painel curvo) |
| Escopo | Só legendas de fala; HUD, avisos e dicas seguem pendentes |
| Painel aberto | Menu ou inventário: a legenda 3D some |
| Opção do jogo | Legendas desligadas no jogo: o mod também não mostra |
| Ajustes | Altura, distância, tamanho, folga do giro e liga/desliga no `cocvr.ini`; na GUI só depois de o visual ser aprovado |

Rodada 16 (2026-12-15): corpo a corpo pelo movimento do controle (fase 12). Revê "Corpo a corpo" da rodada 4. Fatos em `01-alvo-e-engenharia-reversa.md`, seção "Corpo a corpo".

| Tema | Decisão |
|---|---|
| Técnica | **Física (opção C)**: a cada quadro em que a arma passa da velocidade mínima, o mod chama o teste de acerto do jogo (`0x4e6db0`) direto, com várias linhas ao longo da lâmina/haste e do caminho da ponta desde o quadro anterior (a linha do jogo tem raio 0). Sem animação de golpe do jogo; a arma segue só a mão |
| Dano | Fixo, valores do jogo (faca 8, pé de cabra 12); não cresce com a velocidade |
| Botão | Não ataca com arma branca. Chave de reserva (ini) desliga o gesto e devolve o ataque ao botão |
| Armas | Faca e pé de cabra; pistola e revólver dão coronhada pela mesma rotina, com o registro 13 (`ranged_melee`, dano 5), **confirmado na 12a** como a coronhada do jogo. Gatilho continua atirando |
| Parte que acerta | Lâmina/haste, do cabo à ponta. Arma de fogo: a arma inteira + a mão |
| Direção | Qualquer |
| Quando conta | Velocidade mínima no ini. Golpe começa ao passar dela; recarga por arma no ini, contada do início do golpe, padrão = duração da animação do jogo medida na 12a: **faca 0,67 s, pé de cabra 1,17 s, coronhada 1,0 s** (pistola e revólver). **Um acerto com dano por golpe** (revisto em 2026-12-15: o teste do jogo não identifica o alvo, então o 1º impacto encerra o dano até o fim da recarga). Sem exigir desaceleração |
| Som | Do jogo. Faca e pé de cabra: som do golpe no ar ao começar (se não for localizado, sem som no ar, nada externo). Coronhada: som só no acerto. Impacto: o do jogo por material |
| Vibração | Só ao acertar |
| Ruído para NPCs | O do jogo (`ePlayerMeleeAttack` 300), uma vez por golpe, mesmo sem acerto (o mod refaz: a chamada direta pula o que `0x553900` faz) |
| Alvos | Inimigos e o que o teste do jogo já acerta, inclusive empurrar objetos físicos. Tábuas e portas quebráveis só se quebrarem com o golpe; se for script, ficam como hoje |
| GUI | Só `cocvr.ini` até a aprovação no headset |
| Ordem | **12a** sonda só de log (eventos `0x553c30` do golpe atual com tempos, retorno do teste para "um acerto por alvo" e vibração, registro 13, golpe numa tábua, som do golpe) → **12b** implementação. Nenhuma começa sem autorização |

Ambiente: Smart App Control desligado (`VerifiedAndReputablePolicyState` = 0); Defender ativo (pode exigir exclusão de pasta para a DLL do mod).

Em aberto (dependem de fatos, não de preferência), com a regra de decisão já combinada:

| Questão | Como será decidida |
|---|---|
| Rota de entrega de frames | Resultado do protótipo da Q6. VDXR 32-bit funcionando → OpenXR no próprio processo; se não, SteamVR pelo VD; se não, host 64-bit com texturas compartilhadas |
| Técnica de estéreo | Tentar primeiro renderizar a cena duas vezes por frame (um olho cada) re-entrando na função que renderiza a cena. Se a engine não permitir (estado interno, occlusion queries, lógica avançando), cair para duplicação de draw calls no proxy D3D9 |

Achado extra (análise estática, 2026-12-11): `0x434fd0` = `UpdateView` (`0x434ca0`) + `0x434c30`; tem 3 chamadores (`0x428ae0`, `0x539ba0`, `0x587c40`). `0x434fe0` tem 16 chamadores (`0x426c00`, `0x428ae0`, `0x51d750`, `0x51d950`, `0x524b20`, `0x524eb0`, `0x539b10`, `0x539e60`, `0x53a7c0`, `0x587d50`, `0x5d8860`, `0x5e3ca0`, `0x60bf40`, `0x60cb10`, `0x60cbd0`, `0x60cd90`). A câmera é usada por muitos sistemas; a função "renderizar a cena do jogador" **não** foi identificada estaticamente. Seguir por análise dinâmica (hooks com log) na fase 1, não por mais leitura estática.



Rodada 10 (2026-12-13): lanterna mais forte e facho no ar (fase 8f). Pedido: iluminava pouco, alcance curto, feixe pouco visível. Reverte "sem facho no ar" da rodada 6.

| Tema | Decisão |
|---|---|
| Alcance e queda | `RangeM` 10→18. Queda `att^BeamFalloff` (antes `att²`; padrão 1,2), segura o brilho até mais longe; perto quase igual. `BeamLight` 40→50 |
| Facho no ar | Ray-march por pixel no `light.hlsl` (olho→pixel, ou até o alcance no céu), cone×queda, leve fase (mais forte olhando ao longo do feixe), jitter por pixel. **Sem sombra** nesta versão (etapa futura se ficar bom) |
| Custo | `BeamVolSteps` 8 (1–16), `BeamVol` 12 %, `BeamVolOn`; tecla **F10** (`BeamVolKey`) alterna e relê o ini. `light.hlsl` 435/512 instruções |
| Validação | Só no headset; sem commit até aprovar |

Rodada 13 (2026-12-13): lanterna em arma de duas mãos (fase 8g, depois da 7c). Reverte, para quando for implementada, o "apaga com arma de duas mãos" das rodadas 6 e 12. Implementada em 2026-12-13, não testada no headset.

| Tema | Decisão |
|---|---|
| Armas | Duas mãos (espingarda, carabina, Tommy gun, lightning gun) podem ter a lanterna acesa. Uma mão e mãos vazias: sem mudança |
| Quando | Só depois da 7c implementada e aprovada nas quatro armas; até lá vale a regra atual |
| Mão de apoio | A lanterna funciona com a mão de apoio presa ou solta |
| Direção | A do cano (mira de duas mãos quando presa; da mão da arma quando solta) |
| Origem | Ponto de apoio da arma (vem da animação do jogo), sem chave de ajuste no ini. Atravessar parede é aceito |
| Modelo | Só o feixe: a lanterna não é desenhada na arma |
| Liga/desliga | Mesmo estado das armas de uma mão; o item da roda deixa de ficar cinza |

Rodada 17 (2026-12-15): **épico CoC Standalone** (versão sem PC no Quest; fases Q1–Q7 no roadmap). Pergunta do usuário: quão difícil é rodar o jogo sem PC. Fatos: exe x86 32-bit Windows D3D9, sem código-fonte; Quest = Android ARM64/Vulkan. O mod depende de MinHook (x86), 9On12 (profundidade da 8d) e VDXR. Headset do usuário: Quest 2 (`hollywood`), Android 14, ABIs `arm64-v8a, armeabi-v7a`, 25 GB livres (2026-12-15).

| Tema | Decisão |
|---|---|
| Objetivo | Jogar **sem PC**, no **Quest 2**, só para o usuário (sem distribuição) |
| Rota | **Emulação**: Wine + Box64 + DXVK (estilo Winlator). Reescrever a engine descartado |
| Perdas aceitas | Resolução menor, 36 fps com reprojeção, lanterna 8d simplificada ou removida |
| Q1 (teste descartável, `tools/`) | Winlator por sideload no Quest 2, jogo **original sem o mod** em tela 2D, medir fps numa cena pesada (Innsmouth à noite). Copiar só os arquivos originais do GOG |
| Critério de parada | Abaixo de **~60 fps em 2D**, parar (estéreo renderiza duas vezes → < 30 por olho) |
| Se passar | Nova rodada: ponte OpenXR Wine/x86 → runtime nativo do Quest (ninguém fez), e o que do mod sobrevive sem 9On12/VDXR |
| Prioridade | Mod de PC continua principal; fase Q em paralelo, sem prioridade |
| Resultado da Q1 (2026-12-15) | **Viável**: 720p ~60 fps/GPU 60%; 640x480 até 80 fps/GPU 50% (limite misto, CPU emulada). Estimativa VR ~36–45 fps → alvo **36 fps com reprojeção**. Vídeos WMV pulados (`pcvideo_off`). Detalhes no diário |
| Ponte (Q9) | **Fork do Winlator** (`winlator-app` + `vortek`, LGPL-2.1, uso próprio) como app VR imersivo: sessão OpenXR no lado Android (loader da Meta), DLL x86 nossa no Wine no lugar do loader OpenXR que o mod chama, repassando para o lado nativo; comando novo no Vortek para entregar a imagem de cada olho à swapchain. Descartados: modo cinema (tela 2D) e app VR separado (Android não compartilha textura entre apps) |
| Escopo da Q2 (2026-12-15) | **Imagem real**: o exe de teste x86 desenha vermelho/azul lado a lado na própria janela (D3D9 → DXVK → Vortek); o app pega a imagem da janela (AHardwareBuffer que o Vortek já entrega ao X server) e mostra cada metade num olho. Pose pela DLL ponte por TCP em `127.0.0.1`. **Sem alterar o Vortek** nesta fase (substitui o "comando novo no Vortek" acima, se a Q2 provar o caminho) |
| Onde fica a Q2 | Fork em `C:\Users\User1\Dev\winlator-vr` (git próprio, clone raso do `winlator-app`); exe de teste e DLL ponte em `tools/q2bridge/` (MSVC x86). Sessão OpenXR **dentro da `XServerDisplayActivity`** (o `onPause` dela suspende o Wine), marcada como imersiva no manifesto (`com.oculus.intent.category.VR`) |
| Pacote | O fork mantém `com.winlator` (o rootfs tem o caminho fixo); assinatura diferente obriga a desinstalar o oficial. Backup completo dos dados e do APK oficial em `C:\Users\User1\Dev\winlator-backup` (autorizado pelo usuário) |
| Escopo do mod (Q10) | Em degraus, cada um só depois do anterior aprovado no headset: estéreo + cabeça → controles → braços/IK e armas → resto (roda, legendas, portas, corpo a corpo) → lanterna 8d por último e opcional (depende do 9On12) |

Rodada 18 (2026-12-15): **Q3, estéreo + cabeça no Quest**. Fatos: as passadas por olho do mod (`H_SceneRender`, `CaptureEye`, gamma) são D3D9 puro e servem sob DXVK; só a parte D3D9On12/D3D12/OpenXR do `vr.cpp` não existe no Wine. O `cocvr.asi` importa `d3d12.dll` e `dxgi.dll` (loader OpenXR estático). O app da Q2 submete a imagem com a pose do quadro XR atual (o mundo seguiria a cabeça a 36 fps) e com o FOV assimétrico dos olhos.

| Tema | Decisão |
|---|---|
| Backend | Modo `Backend=Bridge` no ini: transporte em `vrbridge.cpp`, desvio mínimo no `vr.cpp` (mesma interface do `vr.h`); pose/olhos/FOV pela ponte TCP. Caminho do PC inalterado |
| Entrada | **Botões e analógicos dos Touch já na Q3**, pela ponte, usados pelo input do mod. Sem pose das mãos (braços e cursor apontado ficam na Q4) |
| Imagem | **Lado a lado no backbuffer do jogo** (cada olho espremido para metade). Resolução cheia (janela extra 2W×H) só se a imagem não bastar |
| Resolução | **1024x768** por olho antes de espremer |
| Trava de fps | **36** (`d3d9.maxFrameRate` do DXVK): cada quadro em 2 quadros do headset a 72 Hz |
| Pose de volta | O mod grava o número do quadro da pose usada numa faixa de pixels da imagem (também marcador de orientação); o app busca essa pose no próprio histórico e a usa na camada, com o FOV simétrico do mod |
| Menus/cutscenes | Quadro sem estéreo = painel plano parado à frente (camada quad no app), como a 5b do PC |

Rodada 19 (2026-12-15): **Q4, controles no Quest**. Fatos: na Q3 o mod já recebe botões/analógicos/gatilhos pela ponte, mas sem pose das mãos; o cursor apontado lê `g_panelSnap`, que só o `XrLoop` do PC preenche; `arms::LeftHanded()` só vale com `[Arms] Enable=1`, então o `Hand=L` do ini do Quest (`Arms=0`) não troca os gatilhos; a vinheta (`Vignette=74`, `VignetteOnMove=1` no Quest) é uma camada OpenXR que o modo ponte não desenha.

| Tema | Decisão |
|---|---|
| Escopo | Pose das mãos pela ponte, cursor apontado no painel, `Hand=L`/`R` sem os braços, vinheta e **roda de armas liberada já na Q4** (antes Q6, decidido pelo usuário). **Braços/IK continuam na Q5** (corrige a rodada 18, que dizia Q4) |
| Protocolo | `Q3State` ganha, por mão, posição do grip + orientação do aim (como o `LocateHands` do PC, no LOCAL, no `predictedDisplayTime` dos olhos) e bits de validade; magic novo (`Q4PS`) para app e mod de versões diferentes se recusarem em vez de dessincronizar. `Q3Frame` ganha a intensidade da vinheta. APK e `cocvr.asi` sempre instalados juntos |
| `Hand=L` | Lido de `[Arms] Hand` mesmo com os braços desligados (gatilhos trocados, clique dos menus, mão preferida do cursor, mão da lanterna). Com os braços ligados, como antes. **Muda também o PC com `Arms=0`** |
| Cursor | `BridgePresent` grava `g_panelSnap` do painel plano que manda ao app (mesma pose e tamanho) |
| Vinheta | Desenhada pelo **app**: quad preso à cabeça (espaço VIEW), mesma textura radial e escala do PC; o mod manda o alvo no `Q3Frame`, o app suaviza (6/s) e só desenha sobre quadro estéreo |

Rodada 20 (2026-12-15): **desempenho e resolução do CoC Standalone** (depois da Q4). Fatos: no capítulo 1 o jogo cai a 16–28 fps em trechos pesados ("warp": o compositor só reprojeta a rotação); headset sempre a 72. Cada olho já é renderizado a 1024x768 e **espremido** para 512x768 no backbuffer: a baixa resolução é do transporte, não do render. O compositor loga por segundo (logcat `VrApi`) níveis/clock de CPU e GPU, `GPU%`, `CPU%` e temperatura.

| Tema | Decisão |
|---|---|
| Ordem | **P1** sonda (só medir) → **P2** clocks → **P3** opções gráficas do jogo → **P4** resolução cheia por olho (janela extra 2W×H da rodada 18) e, se sobrar GPU, render mais alto (mais alto que largo, perto do FOV ~1:1). Cada passo comparado no mesmo lugar do mesmo save |
| P1 | Mod: linha por segundo com ms do quadro, de cada passada da cena, da captura, do Present (inclui a espera da trava de 36) e do resto (lógica). App: logar a extensão `XR_EXT_performance_settings`. Junto com o `VrApi` do logcat |
| P2 | Clock máximo de CPU e GPU pedido pelo app (`XR_EXT_performance_settings`), **aceito pelo usuário** (calor/bateria). Trocado em tempo real por `adb shell setprop debug.cocxr.perf` para comparar no mesmo lugar |
| P3 | Baixar opções gráficas do jogo **só se o ganho for claro**, uma por vez; o usuário escolhe quais manter |
| Box64 | Ajustes do recompilador **fora** (decisão do usuário: risco de travamento) |
| Resultado P2 (2026-12-15) | Clock máximo ~17% menos CPU por desenho (2419 vs 1862 MHz): **padrão do app**. P3 cai (o jogo não tem menu de gráficos). DXVK 2.x fora (Vortek < Vulkan 1.3). `DXVK_HUD` tirado do contêiner |
| Regra de qualidade (usuário, 2026-12-15) | **Tudo que reduzir a qualidade do gameplay** (corte por distância, olho reconstruído, etc.) entra com **chave no ini para ligar/desligar** |
| Próximos (no roadmap, ordem sugerida) | **Qp-A** resolução cheia por olho (janela 2W×H, sem espremer) → **Qp-B** corte por distância (achar o teste de visibilidade do jogo; distância no ini) → **Qp-C** um olho renderizado e o outro reconstruído pela profundidade (maior ganho, maior risco) |
| Qp-A (2026-12-15) | Janela própria do mod 2W×H com swapchain extra do D3D9, atrás da janela do jogo e sem foco; o app segue mostrando a maior janela (sem mudança no app). Chave `[VR] BridgeWide` (padrão 1; 0 = espremido da Q3). Só no modo ponte |
| Qp-B (usuário, 2026-12-15) | Corte por distância **mandado só pela chave do ini**, em qualquer modo (o código não olha o `Backend`). Padrão desligado; ligado no ini do Quest |
| Critério do corte | Objeto do mundo (coleta `0x477a70`) some quando **distância − raio > `[Cull] DistCm`** (Quest: 4000 = 40 m); opcional `MinAngleCdeg` pelo tamanho na tela. Ini conferido a cada 2 s e relido se mudou (troca por adb no meio do jogo) |

Rodada 21 (2026-12-15): **instalação sem PC** (pedido do usuário: instalar o APK, copiar o jogo para uma pasta e abrir o ícone).
| Decisão | Detalhe |
|---|---|
| Ícone | `CocSetupActivity` ("Call of Cthulhu VR") é o launcher; a `MainActivity` do Winlator fica como ícone "Winlator" (avançado) |
| Pasta do jogo | `Download/CoC` (drive D:), GOG 1.0(A) com HD Patch (confere `CoCMainWin32.exe` = 2961408 bytes e `dinput8.dll`) |
| Preparo | rootfs (se faltar) → contêiner "CoC VR" criado por código (sem `conteiner.tar`) → atalho → mod copiado dos assets (`cocvr.asi`, `torch.obj`, `dxvk.conf`; `cocvr.ini` só se não existir) → `pcvideo_off`, `FilmGrain=0` no `CoCHD.ini` (uma vez, com backup) → abre o jogo em VR. Repetível; depois do 1º preparo entra direto |
| Mão | **`Hand=R` no `cocvr.ini` padrão da release** (destro é a maioria); o usuário troca para `L` à mão ao jogar. Requisito do `Hand=L` no mod continua. `GiveWeaponsCombo=0` no padrão da release |
| Limite | O sideload do APK ainda exige PC/celular (SideQuest ou MQDH) |
