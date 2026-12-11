# Decisões tomadas

Texto migrado do AGENTS.md original em 2026-12-11. Marcação de confiança: sem marca = observado; **[web]** = fonte externa não testada; **[hipótese]** = a confirmar.

## Decisões

Tomadas em 2026-12-11 (sessão de grill):

| Tema | Decisão | Consequência |
|---|---|---|
| Ambição | Nível **C** primeiro (estéreo + 6DoF). **D** é possibilidade futura, só mãos e armas flutuantes, **sem IK** | Não amarrar mira/arma à cabeça de forma que impeça passá-las para o controle depois. `CoCPlayerArmIK` fica fora do escopo |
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

Ambiente: Smart App Control desligado (`VerifiedAndReputablePolicyState` = 0); Defender ativo (pode exigir exclusão de pasta para a DLL do mod).

Em aberto (dependem de fatos, não de preferência), com a regra de decisão já combinada:

| Questão | Como será decidida |
|---|---|
| Rota de entrega de frames | Resultado do protótipo da Q6. VDXR 32-bit funcionando → OpenXR no próprio processo; se não, SteamVR pelo VD; se não, host 64-bit com texturas compartilhadas |
| Técnica de estéreo | Tentar primeiro renderizar a cena duas vezes por frame (um olho cada) re-entrando na função que renderiza a cena. Se a engine não permitir (estado interno, occlusion queries, lógica avançando), cair para duplicação de draw calls no proxy D3D9 |

Achado extra (análise estática, 2026-12-11): `0x434fd0` = `UpdateView` (`0x434ca0`) + `0x434c30`; tem 3 chamadores (`0x428ae0`, `0x539ba0`, `0x587c40`). `0x434fe0` tem 16 chamadores (`0x426c00`, `0x428ae0`, `0x51d750`, `0x51d950`, `0x524b20`, `0x524eb0`, `0x539b10`, `0x539e60`, `0x53a7c0`, `0x587d50`, `0x5d8860`, `0x5e3ca0`, `0x60bf40`, `0x60cb10`, `0x60cbd0`, `0x60cd90`). A câmera é usada por muitos sistemas; a função "renderizar a cena do jogador" **não** foi identificada estaticamente. Seguir por análise dinâmica (hooks com log) na fase 1, não por mais leitura estática.

