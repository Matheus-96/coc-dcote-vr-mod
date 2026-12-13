# Roadmap

Visão geral do que foi feito e do que vem. Critérios de aceite detalhados de cada fase estão em `05-plano.md`; decisões em `04-decisoes.md`; descobertas em `08-discovery.md`.
**Regra atual (pedido do usuário, 2026-12-11): não iniciar a próxima fase sem autorização explícita.**

## Concluído
| Fase | Entrega | Resultado |
|---|---|---|
| 0 | Investigação, grill de escopo, docs | Decisões Q1–Q16 registradas |
| 1 | Sonda OpenXR 32-bit + plugin `.asi` com hooks de câmera | OpenXR 32-bit via VDXR funciona; `UpdateView`/`SetProjection` confirmados a 60/s; patch HD coexiste |
| 2 | Ponte de frames D3D9On12 → OpenXR D3D12, tela virtual | Jogo em "tela de cinema" no Quest 2, nítido, fluido, 120 Hz (jogo 60 fps), ponte ≈ 2,5 ms, gamma correto |
| 2b/2c | Mapa de render | Sequência por frame e cadeia de chamadas mapeadas; reentrada por olho em `0x45b1e0` |

## Concluída em 2026-12-11
**2c — Análise do render**: ponto de reentrada identificado (`HfeScene::Render` `0x45b1e0`; SetTransform `0x425490`). Pendências técnicas que a fase 4 deve resolver: o objeto do mundo (`0x5d4cb7`) chama `Present` por dentro; passada de texturas dinâmicas deve rodar 1×; custo ×2 dos ≈585 draws.

## Concluída em 2026-12-11
**Fase 3 — cabeça controla a câmera**: rotação perfeita, F8 OK, janela monoscópica ancorada na pose. Braços seguem "mais ou menos" (`HeadNode`); reavaliar com arma na fase 5. O corpo (direção de andar) segue o yaw da cabeça (`BodyYaw`), testado com headset.

## Concluída em 2026-12-11
**Fase 4 — estéreo real.** Confirmada no headset (passada dupla de `0x45b1e0`, camada de projeção, `WorldScale=100`, 60 fps). HUD/legendas ficaram como pendência (abaixo).

## Concluída em 2026-12-11
**Fase 5 — controles Touch + conforto.** Testada no headset pelo usuário: andar, giro suave (≈22,7 contagens/grau) e em degraus, pular/agachar no analógico direito, usar sem toque duplo, inventário (B = I), menus com setas/Enter/Esc e cursor (visível no headset), recentrar no Menu segurado. Balanço ao andar pequeno (1–2 cm); tremores/insanidade não incomodaram (sem tratamento). Detalhes em `07-diario.md`.

## Concluída em 2026-12-12
**Fase 5b — painel curvo.** Cutscenes que tomam a câmera (contador `0x7aadf4`) e menus com cursor (pausa/inventário) vão para a tela de cinema curva (cilindro OpenXR), com projeção original do jogo; abrir o painel não muda a frente do jogo. Testada pelo usuário ("deu certo") e confirmada no log.

## Em andamento (autorizada em 2026-12-12, antes da fase 6)
**Fase 7b — braços nos controles com IK.** 1ª parte **testada no headset em 2026-12-12 ("funcionou perfeitamente", só o tamanho foi ajustado)**: os dois braços, mira pelo controle direito. `Hand=L` (canhoto): **testado no headset em 2026-12-12, funciona** (dificuldade baixa); armas lisas e relevo das mãos adiados pelo usuário (ver "Pendências para resolver depois"). Espingarda (chumbos seguiam o olhar) e clarão torto: corrigidos e aprovados no headset. Efeitos da lightning gun: conferir na fase 10 (Air Filled Tunnels). Mãos na animação de recarga/troca: adiado pelo usuário (ver "Pendências para resolver depois"). Dedos pelo grip/gatilho, todas as 8 armas e o ajuste da arma na mão (F7) **testados no headset ("ficou perfeito")**. Detalhes em `07-diario.md`.

## Concluída em 2026-12-12
**Cursor dos menus apontado pelo controle.** **Testado no headset em 2026-12-12: funciona (aprovado).** raio da pose `aim` (mão da arma, ou a outra) contra o painel curvo, gancho em `0x4016d0` (ver `docs/01`). `[Controls] PointCursor=1`, `PointSmooth=60`. Teste offline: `tools/pointtest`. Roteiro e log na última entrada de `07-diario.md`.

## Concluída em 2026-12-12
**Fase 8e — NPCs e móveis no buffer de cor + sombras da lanterna.** 8e-1, 8e-2, 8e-3 e 8e-4 (normal de vértice dos NPCs) testadas e aprovadas no headset. Detalhes em `07-diario.md`.

## Próxima (aguarda autorização)
Fase 6 (marco do capítulo 1 completo em estéreo).

## Pendências para resolver depois
| Pendência | Estado | Pistas |
|---|---|---|
| **HUD e legendas ilegíveis no estéreo** | Em aberto; tentativas revertidas a pedido do usuário (2026-12-11) | O HUD ocupa o FOV inteiro do olho (~100° vertical) e as legendas ficam a ~37° abaixo do centro, na borda da lente. (1) Encolher o ortho do GUI (`0x4dfd90`) não move as legendas: o texto não usa a PROJECTION da engine. (2) Desviar o GUI (`0x45cfc0`) para uma textura e compô-la reduzida no centro: o usuário achou o resultado ruim (detalhe não registrado). Ideias: achar onde o texto/legendas (`CoCSubtitles`, `0x4c4010`; itens de texto em `+0x14/+0x174`) calcula as posições em pixels e deslocá-las; ou levar HUD/legendas para uma camada OpenXR própria (quad a ~2 m, nítida e com profundidade), separada da cena. Detalhes em `07-diario.md` (entradas "HUD encolhido" e "HUD por textura composta") |
| **Inventário esticado** | Resolvido pela 5b (painel 16:9), 2026-12-12 | Abre com B (tecla I) e funciona, mas a imagem sai esticada: provavelmente o mesmo problema do HUD (2D desenhado no backbuffer 16:9 e mostrado num FOV ~1:1 por olho). Deve ser resolvido junto com a fase 5b (menus/inventário em painel) |
| **Jogo não termina ao fechar** | Em aberto (2026-12-11) | Depois de fechar, `CoCMainWin32` ficou vivo sem janela e não pôde ser finalizado (`taskkill`: "não há ocorrência da tarefa"; processo em término, provavelmente preso no driver/runtime). Suspeita: a thread OpenXR é `detach` e nunca encerra sessão/instância (`xrEndSession`/`xrDestroyInstance`) nem a ponte D3D12 na saída. Para instalar com o processo preso: renomear `cocvr.asi` → `.old` e copiar. No teste seguinte o jogo fechou normalmente: intermitente |
| **Mãos seguem a animação na recarga e na troca de arma** (saiu da 7b) | Adiado a pedido do usuário (2026-12-12) | Hoje as mãos continuam nos controles: a esquerda não participa da recarga. Ideia: durante a animação, passar as duas mãos do IK para a pose do jogo e depois voltar, com transição suave e opção em `[Arms]` para ligar/desligar. Falta achar o sinal de "recarregando/trocando". Cuidado: a relação mão → rifle (nó 53, filho da mão esquerda) fica fixa em `arms.cpp` e teria de ser solta nesse intervalo |
| **Armas lisas, sem textura** | Adiado pelo usuário (2026-12-12) | Acontece com e sem espelhamento, logo não vem do `Hand=L`. [hipótese] As armas do F11 no capítulo 1 ficam sem as texturas, que viriam com as fases que têm armas. Primeiro passo: olhar uma arma numa fase que a tenha; comparar com F6 (espelhado/normal) e F9 (grava imagem) |
| **Relevo das mãos no modo canhoto** (opcional) | Adiado pelo usuário (2026-12-12) | Visto só na leitura dos shaders; o usuário não notou. `Skinning_*.vso` calcula a binormal como `n × t`, e a reflexão inverte um eixo do relevo. Corrigir exige trocar o shader nas malhas refletidas |
| **Bônus de precisão sem o botão de mirar** (fase 7) | Adiado (2026-12-11); pode nem ser necessário com a mira real na mão | Avaliar no uso. Se o tiro parecer impreciso, decidir entre aplicar o bônus direto nos valores de precisão/tremor ou manter o estado "mirando" ligado anulando zoom/lentidão. A sonda 7a registra o que mirar altera |

## Fases seguintes
| Fase | Objetivo | Critério de aceite |
|---|---|---|
| 3 ✔ | **Cabeça controla a câmera** (monoscópico): compor rotação da cabeça no `UpdateView`, aim segue a cabeça, giro do corpo no stick direito, recentralizar | Olhar em volta no headset muda o que o jogo desenha sem enjoo; cabeça nunca perde controle |
| 4 | **Estéreo real**: render por olho (projeção assimétrica do OpenXR, IPD), swapchain por olho, camada de projeção | Profundidade correta nos dois olhos; ≥ 60 fps de jogo sem artefatos de oclusão |
| 5 | **Controles Touch + conforto**: mapeamento completo, bob/shake off, efeitos de insanidade suavizados, vignette opcional, snap turn opcional | Capítulo 1 (`01_house`) jogável do início ao fim com cabeça + Touch |
| 5b | **Menus/inventário/diário/loading/vídeos** em painel curvo (cylinder layer); cutscenes que arrastam a câmera → tela virtual | Nenhuma situação força movimento de câmera no headset |
| 6 | **Marco: capítulo 1 completo em estéreo** + polimento (escala, performance, fence sem espera) | Capítulo 1 sem crash, sem desconforto grave |
| 7a ✔ | **Sonda dos braços** — concluída em 2026-12-12 (3 execuções; resultados em `07-diario.md`) (`armprobe.cpp`, `[ArmProbe]`) (só log, desligada por padrão; pode rodar em qualquer sessão de teste antes do marco): ossos ombro/cotovelo/mão/dedos a partir de `ArmsMain+0x10`; arma filha da mão?; tiro do jogador por `0x4ea870`/`0x4ea5d0` e efeito da projeção da origem; visibilidade com `NoWeapon`; qual matriz de `ArmsMain+0xa8…0x1a8` é balanço/tremor/recuo; o que o estado de mirar altera; ordem `0x542850` × `UpdateView` | Relatório no diário com cada item respondido |
| 7b | **Braços nos controles com IK** (decisões em `04-decisoes.md`, rodada 4): IK próprio após `0x542850`, mira pela arma, mão da arma esquerda por padrão (espelhamento), mãos sempre visíveis | Arma e mãos seguem os controles; tiro acerta onde o cano aponta; sem enjoo |
| 7c (depois da 7b, opcional) | **Encaixe por proximidade da mão de apoio** (pedido do usuário, 2026-12-12): com arma de duas mãos, aproximar a mão livre da empunhadura/guarda-mão a prende ali (pose de segurar), e afastar solta; [ideia] com as duas mãos presas, a direção da arma pode vir da linha entre elas (mira de duas mãos, Q7) | Mão encaixa e solta sem salto visível; arma não treme por causa do encaixe |
| Sonda de interação (antes da 7d; **implementada em 2026-12-12**, `doorprobe.cpp`, `[DoorProbe]`; 2 execuções no jogo, falta medir item, gaveta, botão e porta bloqueada) | Só log, desligada por padrão: posição dos pontos de interação em relação à maçaneta e à mão; tipo, estado, giros e bloqueios das portas | Diário responde se o ponto de ação ou o marcador fica na maçaneta e que estados a porta percorre. Chamar `0x50d420` fora da animação e terminar a partir do meio exigem gravar na porta: teste ativo no início da 7e |
| 7d ✔ (2026-12-12, **testada no headset em portas**; falta conferir item, gaveta, botão, NPC e com arma na mão) | **Interação pela mão** (começar por `10-interacao-portas.md`): aproximar a mão e apertar o grip dispara a ação do jogo em tudo que usa o "usar", inclusive portas (decisões em `04-decisoes.md`, rodada 5) | Portas, itens e botões do capítulo 1 respondem à mão; nada dispara sem o grip; botão A continua funcionando |
| 7e (**testada em 2026-12-12 e preterida**; no lugar, abrir andando (`WalkDoors`) e grip em notas e objetos (`ExamineNodes`), **testados e aprovados no headset em 2026-12-12**) | **Portas de girar seguem a mão** enquanto o grip estiver apertado; ao soltar, o jogo termina o movimento | Abrir, espiar e fechar com a mão; porta não atravessa jogador/NPC; trancada não se mexe; scripts e sons corretos |
| 8 (8a ✔ **testada e aprovada em 2026-12-12** (profundidade legível, MSAA desligado, curva corte 40/força 150); 8b ✔ **testada e aprovada em 2026-12-12**; 8c ✔ **testada e aprovada em 2026-12-12**: modelo `torch.obj` na mão, desenhado na passada da cena, punho inclinado e dedos fechados, feixe amarelado) | **Lanterna e escurecimento** (decisões em `04-decisoes.md`, rodada 6): **8a** sonda da profundidade legível + curva de escurecimento no passe de gamma (F12 compara); **8b** feixe em cone da mão livre, no clique do analógico direito, só sem arma ou com arma de uma mão; **8c** modelo na mão (`NPC_TORCH` ou cilindro) | Cantos escuros e lâmpadas legíveis; o feixe ilumina onde o controle aponta, com profundidade correta nos dois olhos; sem custo perceptível a 60 fps |
| 8d (planejada em 2026-12-12; 8d-1 ✔ **testada e aprovada no headset em 2026-12-12**; 8d-2 ✔ **testada e aprovada no headset em 2026-12-12**) | **Luz da lanterna sobre a cor da textura** (decisões em `04-decisoes.md`, rodada 7): repetir os desenhos do cenário estático com o vs do jogo e um ps nosso que grava só a cor da textura; o passe de gamma (ps_3_0) a ilumina com cone, queda e normal reconstruída da profundidade, somando à imagem escurecida. **8d-1** sonda + buffer + vista F5 (F6 é do espelhamento dos braços); **8d-2** luz nova + F4 (antigo ↔ novo, `BeamModel`; F8 é o recentrar) | 8d-1: texturas reconhecíveis sem a luz fixa, 60 fps, olhos iguais. 8d-2: luz com volume (ângulo da superfície), texturas preservadas, F4 mostra a diferença; feixe aprovado continua como reserva |
| 8e (planejada em 2026-12-12; 8e-1 ✔ **testada no headset em 2026-12-12** (sonda: resultados no diário); 8e-2 ✔ **testada e aprovada no headset em 2026-12-12**; 8e-3 ✔ **testada e aprovada no headset em 2026-12-12**) | **Sombras da lanterna + NPCs no buffer** (decisões em `04-decisoes.md`, rodada 8): **8e-1** sonda (vs reais, grupos Skinning/Movable, mundo × vista-projeção, braços × NPCs, formatos); **8e-2** NPCs e móveis no buffer de cor, com a mesma luz do cenário; **8e-3** mapa de sombras da lanterna (cenário, NPCs e móveis; braços nunca), uma vez por quadro, PCF | 8e-2: NPCs com brilho igual ao das paredes, F4 compara. 8e-3: sombras nos dois olhos, borda suave, sem acne nem sombra solta do objeto, 60 fps |

| 9 (planejada em 2026-12-13; tickets em `.scratch/config-gui/issues/`) | **GUI de configuração do mod** (Python + PySide6, `config/`): edita o `cocvr.ini` no lugar, em abas, com tooltips, restaurar padrão com backup, perfis e widgets visuais (captura de tecla, diagrama do controle, cone da lanterna). 5 tickets: 01 núcleo; 02 restaurar/backups/perfis; 03 controles visuais; 04 lanterna e mão visuais; 05 empacotar | Abrir a GUI, mudar valores e o jogo os lê no próximo início; comentários do ini preservados; reset restaura o padrão com backup |
| 10 ✔ **testada e aprovada no headset em 2026-12-13** | **Roda de armas** (decisões em `04-decisoes.md`, rodada 12): segurar Y, mover a mão e soltar; armas, mãos vazias e lanterna. Passos: (1) confirmar qual tecla de slot equipa qual arma; (2) seleção sem desenho, conferida pelo log; (3) desenho (nomes, depois silhuetas); (4) headset | Cada item seleciona o certo; soltar no centro não muda nada; toque no Y volta à última arma e pula cena; commit só depois de aprovado |

## Riscos que podem mudar o plano
1. Passada de cena não reentrante → fallback: duplicar draw calls num proxy D3D9.
2. Oclusão/queries e dependências de câmera (sombras, culling) quebrarem no 2º render.
3. Escala do mundo ≠ 1 u/cm → ajustar escala de IPD/translação.
4. Custo por frame: dois renders a 60 fps pode estourar CPU do jogo (mono-thread) → medir antes de investir.
