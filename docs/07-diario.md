# Diário de desenvolvimento

Entradas em ordem cronológica; a mais recente fica no final. Registre resultados medidos, não intenções.

## 2026-12-11 — Fase 0: protótipo `tools/xrprobe`

**Feito**
- Repositório criado em `C:\Users\User1\Dev\coc-vr`; docs migradas do AGENTS.md original para `docs/`.
- `scripts/build.bat` compila em 32-bit com VS 2026 Build Tools + Ninja + CMake (OpenXR SDK 1.1.65 baixado via FetchContent). Gera `build\tools\xrprobe\xrprobe.exe` (PE32, i386).
- `tools/xrprobe`: processo 32-bit, OpenXR + D3D11, olho esquerdo vermelho / direito azul, log de pose/FOV/refresh em `xrprobe.log`. Uso: `xrprobe.exe [segundos]`.

**Resultados medidos**
1. Sem `ActiveRuntime` no registro, o loader 32-bit falha de forma limpa (`-51`), como esperado.
2. O Virtual Desktop Streamer está instalado em `C:\Program Files\Virtual Desktop Streamer` e traz **um runtime OpenXR 32-bit próprio** (`OpenXR\virtualdesktop-openxr-32.dll`). Está listado só em `AvailableRuntimes` (64 e 32-bit); **nenhum `ActiveRuntime` está definido**, provavelmente porque o Streamer não estava rodando.
3. Com `XR_RUNTIME_JSON` apontando para o json 32-bit (sem alterar o registro), o runtime **carrega dentro de um processo 32-bit** e expõe: `XR_KHR_D3D11_enable`, D3D12, Vulkan, OpenGL, `XR_FB_display_refresh_rate`, `XR_KHR_composition_layer_cylinder` (painel curvo das menus), `XR_KHR_visibility_mask`, `XR_EXT_hand_tracking`, `XR_EXT_local_floor`. Versão do runtime: VirtualDesktopXR 1.1.0.
4. `xrGetSystem` retornou `XR_ERROR_FORM_FACTOR_UNAVAILABLE`: nenhum headset conectado. Esperado.

**Conclusão parcial**: o risco "runtime OpenXR 32-bit" está praticamente descartado para o Virtual Desktop. Falta a prova com headset conectado.

**Bloqueio / precisa do usuário**: abrir o Virtual Desktop Streamer no PC, conectar o Quest 2 pelo app Virtual Desktop e rodar `build\tools\xrprobe\xrprobe.exe 20`. Se o `ActiveRuntime` não ficar definido após conectar, rodar com `XR_RUNTIME_JSON` (ver acima).

**Próximo**: fase 1 (plugin `.asi`: hooks de `Present` e de `0x4347c0`/`0x434ca0`, log). Exige o patch HD instalado (traz o ASI loader). Instalar altera a pasta do jogo: aguardando confirmação do usuário.

## 2026-12-11 — Patch HD 1.3: download e instalação

- Baixado de `https://github.com/BockwurstWilly/CoC-DCotE-HD-Patch/releases/tag/v1.3`. SHA-256 do zip (`c28e7b94…31d0`) e do instalador (`6dd44432…d235`) conferem com o publicado. Extraído em `C:\Users\User1\Dev\coc-vr-downloads\hdpatch-1.3\x\` (fora do repo e do jogo). Instalador **sem assinatura digital** (.NET WinForms, sem modo silencioso).
- Backup dos originais antes de instalar: `C:\Users\User1\Dev\coc-vr-downloads\backup-originals\` (`CoCMainWin32.exe` SHA-1 `84ad7487…`, `CoCDCoTELauncher.exe` SHA-1 `b890a414…`). O patch também faz o próprio backup e restaura byte a byte ao desinstalar.
- O que o patch faz (do readme dele): substitui o launcher; instala ASI loader + plugin `CoCHD.asi` em `Engine\`; marca o exe como Large Address Aware (**muda o SHA-1 do exe, só o bit do cabeçalho; os offsets de código não mudam**); fullscreen vira janela sem borda e o monitor fica em 60 Hz durante o jogo; trava 60 FPS; config em `Engine\scripts\CoCHD.ini`, log em `CoCHD.log` com `Log=1`.
- Instalador aberto para o usuário clicar em instalar (GUI, sem modo silencioso).

## 2026-12-11 — Fase 0 concluída: xrprobe com headset

**Resultado (medido, Quest 2 via Virtual Desktop, GPU RX 9060 XT)**
- Com o Streamer rodando e o Quest conectado, o Virtual Desktop **definiu sozinho o `ActiveRuntime`** (64-bit: `virtualdesktop-openxr.json`; WOW6432Node: `virtualdesktop-openxr-32.json`). Não foi preciso `XR_RUNTIME_JSON` nem mexer no registro.
- Processo 32-bit criou sessão OpenXR + D3D11 e rodou o laço completo (estados 1→5, SYNCHRONIZED/VISIBLE/FOCUSED). Sistema: `Oculus Quest2`, tracking de orientação e posição.
- Swapchain recomendado: **2112x2304 por olho**, formato 29 (`R8G8B8A8_UNORM_SRGB`). FOV por olho ≈ L −49° / R +45° / U +48° / D −50° (assimétrico).
- Taxa: período médio previsto 14,78 ms (~68 Hz medido com frames sem render incluídos; o headset estava em 72 Hz por padrão). 120 Hz ainda não testado (`XR_FB_display_refresh_rate` está disponível).
- Adaptador exigido pelo runtime: a RX 9060 XT.

**Conclusão**: risco "OpenXR 32-bit no Virtual Desktop" **eliminado**. Rota de entrega de frames: OpenXR **no próprio processo do jogo** (D3D11 no lado OpenXR); falta provar a ponte D3D9→D3D11 (D3D9Ex com surface compartilhada, ou D3D9On12 não é necessário).

**Confirmado visualmente pelo usuário**: cada olho viu uma cor (vermelho/azul). Fase 0 concluída.

## 2026-12-11 — Fase 1: plugin `src/cocvr` (cocvr.asi)

- Hooks (MinHook v1.3.4): `SetProjection` `0x4347c0` e `UpdateView` `0x434ca0` por endereço com checagem dos 16 bytes do prólogo (só mexe se o exe confere; o exe com LAA tem o mesmo código); IAT de `Direct3DCreate9` → `IDirect3D9::CreateDevice` → `IDirect3DDevice9::Present`. Encadeia com os hooks equivalentes do patch HD.
- `cocvr.ini`: `Log`, `FovOverride` (prova do gancho). Log em `Engine\scripts\cocvr.log`: por segundo, FPS de Present e, por câmera, updates/s, FOV, aspect, posição, forward.
- Instalado com `scripts\deploy.bat` em `Engine\scripts\`. Build: `scripts\build.bat`.
- **Ainda não executado dentro do jogo.** Próximo: usuário joga ~30 s e eu leio o `cocvr.log` para identificar a câmera do jogador.

## 2026-12-11 — Fase 1: primeiro log do jogo (cocvr.log)

**Medido** (GOG + patch HD 1.3 + cocvr, 1920x1080 janela, ~2 min no capítulo 1):
- Plugin carrega; hooks `SetProjection`, `UpdateView`, IAT `Direct3DCreate9`, `CreateDevice`, `Present` todos OK; coexiste com o patch HD. Present a 60/s (cai a 20–25/s em carregamentos).
- Só **2 câmeras** (`04550E64`, `0455317C`, endereços de heap desta execução) chamam `SetProjection`. FOV = **55°** (vertical), aspect 1,7778 (corrigido pelo Widescreen Fix).
- `04550E64` chamou `SetProjection` **a cada frame** (1244 chamadas): é a candidata à câmera do jogador (FOV recalculado todo frame pelo `CoCPlayerFovManager`).
- **`UpdateView` (`0x434ca0`) não disparou em gameplay** (0 updates/s; só 1 chamada isolada na outra câmera). Posição/forward em `+0x04/+0x10` ficaram zerados. Logo, **a matriz de view do jogador é escrita por outro caminho**; `0x434ca0` não serve como gancho de posição.

**Próximo**: log estendido (matriz de view/projeção lidas via `+0x114`/`+0x110`, `node` em `+0x120`, `setProj/s`) para ver se a view muda ao andar/olhar e identificar o escritor. Aguardando nova rodada de jogo.

## 2026-12-11 — Fase 1: câmera do jogador identificada

Segundo log, já em gameplay (giro lento e caminhada no capítulo 1):
- `UpdateView` (`0x434ca0`) dispara **60x/s** e a matriz de view muda com o giro → **é o gancho certo**. O "0 updates" da primeira rodada era o menu.
- Verificado numericamente: a view é `D3DXMatrixLookAtRH` com mundo Z-up. Detalhes em `01-alvo-e-engenharia-reversa.md` (seção "Confirmado em execução").
- Câmera do jogador/cena: `node` ≠ 0, FOV 55°, far 50000.

**Experimento preparado (`ExProbe=1` em `cocvr.ini`)**: troca `Direct3DCreate9` por `Direct3DCreate9Ex` e, no frame 120, testa (a) `QueryInterface(IDirect3DDevice9Ex)` e (b) `CreateTexture` com handle compartilhado. Decide se a ponte D3D9→OpenXR pode ser zero-copy. Aguardando rodada de jogo do usuário. Se falhar: renderizar com um segundo dispositivo D3D9Ex + cópia, ou D3D9On12/DXVK (ver `03-possibilidades-e-dificuldades.md`).

## 2026-12-11 — Fase 2: D3D9Ex descartado

**Experimento `ExProbe=1`** (substituir `Direct3DCreate9` por `Direct3DCreate9Ex`): o jogo **crasha** na inicialização, `0xC0000005` em `CoCMainWin32.exe+0x670e` (VA `0x40670e`), dentro de `FUN_00406450` (init do D3D, `CoCD3DManager.cpp`). Essa função cria um vertex buffer na pool DEFAULT e faz `Lock`; o código escreve no ponteiro devolvido sem checar. Num device D3D9Ex o `Lock` de recurso DEFAULT não dinâmico é proibido, então o ponteiro vem nulo. **Causa provável** (não confirmada com depurador). Também: o experimento pulou a cadeia do patch HD (`windowed=0` no log), o que é um fator de confusão, mas não explica o ponteiro nulo.

**Conclusão**: o device do jogo tem de continuar sendo D3D9 comum. Compartilhamento zero-copy via D3D9Ex não é viável.

**Rotas restantes** para levar a imagem ao OpenXR:
1. Textura compartilhada criada no device D3D9 comum (`CreateTexture` com `pSharedHandle`) — oficialmente só D3D9Ex; testar se o driver aceita (`ExProbe=2`).
2. **D3D9On12** (`Direct3DCreate9On12`, API documentada do Windows 10+): o jogo continua em D3D9 comum, e `UnwrapUnderlyingResource` entrega o recurso D3D12, que o VDXR aceita (`XR_KHR_D3D12_enable`) — como no mod de Splinter Cell (`ExProbe=3`). Implementado com detour no `Direct3DCreate9` real para ficar dentro da cadeia do patch HD.
3. Fallback: leitura por CPU (`GetRenderTargetData`) → upload D3D11. Lento (2 olhos 2112x2304 a 60 fps), serve só de prova.
4. DXVK (Vulkan), mais trabalhoso.

Plugin atualizado: `ExProbe` = 0 off / 2 textura compartilhada no device normal / 3 D3D9On12. Próxima rodada: `ExProbe=2`.

## 2026-12-11 — Fase 2: textura compartilhada no device D3D9 comum

**`ExProbe=2` (medido, RX 9060 XT, driver 32.0.32029.2010)**: o jogo roda normal (60 fps, sem crash). No frame 120:
- `QueryInterface(IDirect3DDevice9Ex)` → `E_NOINTERFACE` (esperado);
- `CreateTexture` RT/DEFAULT com `pSharedHandle` → **`0x8876086c` (`D3DERR_INVALIDCALL`)**, handle nulo.

**Conclusão**: compartilhamento direto de textura a partir do device D3D9 comum **não funciona** neste driver. Rota 1 descartada. Próximo: `ExProbe=3` (D3D9On12).

## 2026-12-11 — Fase 2: D3D9On12 FUNCIONA com o jogo

**`ExProbe=3` (medido)**: com um detour no `Direct3DCreate9` real do d3d9.dll (dentro da cadeia do patch HD), o jogo **abre e roda normal sobre D3D9On12**: 60 fps, câmera e hooks funcionando, `windowed=1` (patch HD ativo).
- `QueryInterface(IDirect3DDevice9On12)` → OK; `GetD3D12Device` → OK (ponteiro válido).
- Textura compartilhada continua `INVALIDCALL` (esperado; não é a rota).

**Conclusão**: rota de entrega de frames = **D3D9On12 → `UnwrapUnderlyingResource` → cópia D3D12 para o swapchain OpenXR D3D12** (VDXR 32-bit expõe `XR_KHR_D3D12_enable`). Nós criamos o device e a fila D3D12 (no adaptador exigido pelo runtime) e os entregamos ao D3D9On12 via `D3D9ON12_ARGS`.

**Fatos sobre a API** (spec `microsoft/DirectX-Specs/d3d/TranslationLayerResourceInterop.md`, SDK `d3d9on12.h` 10.0.26100): `ppD3D12Queues[0]` opcional (se nulo, 9On12 cria a sua); `NumQueues` 0 ou 1; Unwrap agenda esperas na fila passada para trabalho pendente; recurso fica "emprestado" até `ReturnUnderlyingResource(res, n, valores, fences)`; nenhum uso D3D9 do recurso enquanto emprestado. **A spec não diz em qual `D3D12_RESOURCE_STATE` o recurso chega nem se a fila precisa ser uma das registradas**: será descoberto por teste (`StageState` no ini).

## 2026-12-11 — Fase 2: módulo VR (tela virtual) escrito

`src/cocvr/vr.cpp`/`vr.h`, ligado por `[VR] Enable=1` no `cocvr.ini`:
- `vr::Init` (antes do `Direct3DCreate9`): instância OpenXR com `XR_KHR_D3D12_enable` (+ `XR_FB_display_refresh_rate` se existir), device e fila D3D12 no adaptador exigido pelo runtime, sessão, espaços LOCAL e VIEW, thread de frames. Sem runtime/headset → loga e o jogo segue plano.
- `FillOn12Args`: o detour do `Direct3DCreate9` real passa nossa fila/device ao `Direct3DCreate9On12`.
- `vr::OnPresent` (a cada Present, antes do real): `StretchRect` do backbuffer → textura-estágio D3D9 → `UnwrapUnderlyingResource` → `CopyResource` para a imagem do swapchain OpenXR (barreiras RT↔COPY_DEST) → `ReturnUnderlyingResource` com a fence. Síncrono (espera a fence), serve de prova.
- Thread OpenXR: laço `xrWaitFrame/BeginFrame/EndFrame` na taxa do display, camada **quad** (tela virtual) fixa no espaço LOCAL, posicionada à frente da cabeça (só yaw) no primeiro frame e recentrada com **F8**. Pede `RefreshRate` (120) via `xrRequestDisplayRefreshRateFB`.
- Parâmetros no ini: `ScreenWidthCm`, `ScreenDistCm`, `StageState` (estado D3D12 do recurso desembrulhado; a spec não o define), `RefreshRate`.
- **Ainda não testado com headset.**

## 2026-12-11 — Fase 2: ponte D3D9On12 → OpenXR rodando com headset

**Medido (log, Quest 2 via Virtual Desktop, ~50 s de jogo, `StageState=0`)**:
- Sequência completa OK: runtime VDXR → adaptador RX 9060 XT (FL 0xc000) → sessão OpenXR D3D12 → `Direct3DCreate9On12` com nosso device/fila → sessão FOCUSED → tela virtual posicionada → frames copiados (`copiado=1` desde o frame 0). **Nenhum erro de Unwrap/Return, nenhum crash.**
- Backbuffer do jogo: 1920x1080, D3DFMT 21 (X8R8G8B8), **MSAA 4x** (o `StretchRect` resolve para o estágio sem problema). Recurso D3D12 desembrulhado: DXGI 87 (`B8G8R8A8_UNORM`). Swapchain OpenXR: formato 91 (`B8G8R8A8_UNORM_SRGB`), 3 imagens. Formatos oferecidos pelo VDXR em D3D12: 29 91 28 87 93 88 10 40 20 45 55.
- Jogo se manteve em **~60 Present/s** (cai a ~18/s só em carregamento).
- Custo da ponte (síncrona): **1,0 a 6,8 ms por frame (média ≈ 3,5 ms)**, orçamento de 16,6 ms. A variação vem da espera de fence; dá para melhorar com ring de allocators/fences sem espera de CPU.
- **Taxa de display: 13,9 ms = 72 Hz.** `XR_FB_display_refresh_rate` listou **só `72`** como suportada; o pedido de 120 não teve efeito. Logo, **120 Hz depende do app Virtual Desktop/Quest** (configuração do usuário), não do OpenXR.
- Com 72 Hz e jogo a 60 fps a cadência é irregular (não múltiplo): precisa de 120 Hz (decisão Q13) ou 60 Hz.
- `StageState=0` (COMMON) funcionou sem barreira para o recurso desembrulhado. Sem camada de debug D3D12 disponível, a correção do estado ainda não está verificada além de "não deu erro".

**Pendente**: feedback visual do usuário (nitidez, cores, posição da tela, fluidez).

## 2026-12-11 — Fase 2: feedback visual do usuário e correção de ordem do gamma

**Feedback do usuário (headset)**: a tela apareceu à frente como uma grande tela de cinema; **nítida, sem tremer, "perfeita"** em fluidez; **um pouco acinzentada**.

**Hipótese para o cinza**: o patch HD aplica o gamma/brilho do jogo numa passada própria dentro do seu hook de `Present`; nosso hook ficava **por fora** (hookávamos a entrada do vtable que o patch HD já tinha trocado), então copiávamos o backbuffer **antes** do gamma. 
**Correção**: criar um device 9On12 descartável só para descobrir os endereços **reais** dos métodos (`Present` = vtable[17], `BeginScene` = [41], `EndScene` = [42]) e hookar esses por MinHook. Assim o nosso `OnPresent` roda por dentro da cadeia, depois do gamma e do limitador do patch HD. (`HookRealDeviceMethods` em `cocvr.cpp`; ativa só com VR.)

**Também nesta versão (pesquisa para o estéreo)**: log do backtrace de cada `BeginScene` nos 4 primeiros frames depois do início do gameplay e contagem de `BeginScene` por frame. Objetivo: achar a função da engine que renderiza a cena do jogador (que precisaremos chamar duas vezes, uma por olho).

**Pendente**: o usuário confirmar se o cinza sumiu; 120 Hz (só o app Virtual Desktop/Quest pode oferecer).

## 2026-12-11 — Fase 2 concluída: gamma OK, 120 Hz OK

**Feedback do usuário**: com a correção do hook, "funcionou tudo perfeito" (cinza resolvido; hipótese do gamma confirmada).

**Medido (log, Quest 2 via Virtual Desktop)**:
- `XR_FB_display_refresh_rate` agora lista **120** (o usuário habilitou no Virtual Desktop/Quest). Pedido de 120 aceito: **período de display 8,35 ms = 120 Hz**, estável. Jogo a 60 fps → razão exata 1:2 (decisão Q13 cumprida).
- Custo da ponte: **0,7–3,5 ms/frame** (síncrona), p.ex. média ≈ 2,5 ms.
- `dummy device`: endereços reais em `d3d9on12`: `Present`=`0x73D602A0`, `BeginScene`=`0x73CE6570`, `EndScene`=`0x73CE6670` (valem só nesta execução/ASLR).
- Gameplay tem **2 `BeginScene` por frame**.
- O backtrace via `CaptureStackBackTrace` só deu 2 frames **dentro do d3d9.dll** (o exe é compilado sem frame pointers e o hook estava no método interno do 9On12, que o jogo chama via wrappers do d3d9.dll).

**Mudança**: `BeginScene` agora é hookado no vtable do device **do jogo** (o jogo chama esse endereço) e o chamador é obtido por **varredura heurística de pilha** (valores em `.text` do exe logo após um `CALL`). Objetivo: mapear a cadeia de chamadas até a função que renderiza a cena do jogador.

**Fase 2 (tela virtual) concluída.** Próximo: mapa de render → fase 3/4 (cabeça controla a câmera, estéreo).

## 2026-12-11 — Mapa de render coletado; docs consolidados
Varredura de pilha no `BeginScene` (2 por frame) coletada e resolvida no Ghidra (ver `08-discovery.md` §5). Criados `08-discovery.md` e `09-roadmap.md`. **Pedido do usuário: não iniciar a próxima fase ainda** (aguardando autorização; a análise 2c e a fase 3 não foram começadas).

## 2026-12-11 — Fase 2c iniciada: correção do mapa de render
Decompilação de `FUN_004b7450` mostrou que é o render da **tela de loading** (string `CoCStateGameLoadingScreen.cpp`); o mapa anterior estava no alvo errado. `FUN_00401410` = wrapper de BeginScene, `FUN_00457040` = wrapper de Present (`CoCD3DManager`). Nova instrumentação instalada: traço de eventos por frame (UV/SP/BS/ES/draws/PRESENT) após 600 frames de gameplay. Aguardando teste do usuário.

## 2026-12-11 — Fase 2c concluída
Traço de gameplay (3 frames idênticos): `SP UV → BS/ES[0 draws] → BS/ES[≈585 draws] → Present`. Cadeia: `RenderFrame 0x58eb30 → HfeScene::Render 0x45b1e0` (seta VIEW/PROJ via `Dev_SetTransform 0x425490`, passada 1 de texturas dinâmicas de personagens `0x49b070`, laço de objetos → objeto do mundo em `0x5d4cb7` com os ≈585 draws e que chama o Present por dentro). Registrado em `08-discovery.md` §5 e `01-...md`. Fase 3 não iniciada.

## 2026-12-11 — Fase 3 iniciada (autorizada pelo usuário): cabeça controla a câmera — implementada, NÃO testada com headset
**RE (REA/Ghidra, sem execução)**: `0x434ca0` UpdateView: se há nó (`+0x120`), puxa a matriz de mundo do nó (`node+0x30`, via `0x435e60`/`0x435d00`), posição de `node+0xc`, e `0x434a20` deriva `cam+0x10` (fwd), `+0x28` (up), `+0x1c` (3º vetor) e copia a matriz para `cam+0x124`; depois `D3DXMatrixLookAtRH(*(cam+0x114), pos, pos+fwd*1000, up)`. `0x434c30` = recalcula os 4 planos do frustum a partir da inversa da matriz de view (`cam+0x114`), grava em `cam+0x50..`.
**Implementado** (`cocvr.cpp` `ApplyHead`, `vr.cpp`):
- Thread OpenXR publica a pose da cabeça (VIEW em LOCAL, prevista para o próximo display) a cada frame.
- Depois do `UpdateView` original, na câmera do jogador (`node`≠0, ≥5 updates): base do corpo = yaw do jogo (`BasePitch=0`) ; cabeça = pose do headset relativa ao yaw de referência (fixado ao recentrar, **F8**; também ao voltar de gameplay para menu). Mapa OpenXR→jogo: (x,y,z)→(direita=x, frente=−z, cima=y). Recalcula a view (LookAtRH idêntico ao do jogo), grava `cam+0x10/+0x28` (`HeadAim=1`, para que código que lê a câmera siga a cabeça) e chama `0x434c30` (frustum).
- FOV da câmera do jogador forçado em `SetProjection` (`[VR] FovV`, padrão 75°).
- Exibição (monoscópica): em gameplay o frame vira uma **janela** (quad no espaço LOCAL) orientada na direção da pose usada para desenhar aquele frame, com tamanho pelo FOV/aspecto, seguindo só a posição da cabeça; assim a latência vira borda preta, não balanço da imagem. Menu/loading continuam na tela de cinema.
- Novas chaves `[VR]` no ini (opcionais): `HeadTrack`(1) `FovV`(75) `BasePitch`(0) `HeadAim`(1).
**Pendente (teste humano)**: olhar em volta muda a imagem sem enjoo? direção certa (yaw/pitch/roll)? F8 recentra? o aim/interação segue a câmera (HeadAim) ou só o nó? Log: linhas `Cabeca:` a cada 300 frames em `cocvr.log`.

## 2026-12-11 — Fase 3: teste do usuário e correção dos braços
**Teste (headset)**: rotação da cabeça "perfeita"; **braços não acompanham** (ficam no aim do jogo/mouse). F8 não testado (fica para depois).
**Hipótese [hipótese]**: braços/arma derivam do nó de cena (`cam+0x120`, matriz de mundo em `node+0x30`), só a câmera foi girada. **Tentativa** (`HeadNode=1`, padrão): depois de calcular a orientação da cabeça, gira a parte 3x3 de `node+0x30` por Rd (referencial do jogo → cabeça; detecta em tempo de execução se os eixos estão em linhas ou colunas: log `Node ...: eixo frente casa com linha=/coluna=`), e restaura a matriz original no início do próximo `UpdateView` se o jogo não a recalculou (evita acumular). Não testada. Convenções de matriz do engine: D3D row-major (`0x536dd0` = multiplicação).
**Se não resolver**: braços usam outra cadeia (ver `CoCPlayerArms*`, `CoCPlayerArmIK`); próximo passo é medir quem lê `node+0x30`/escreve a pose dos braços.

## 2026-12-11 — Fase 3 concluída
**Teste (headset)**: rotação da cabeça perfeita; **F8 recentraliza (OK)**; com `HeadNode=1` os braços seguem a cabeça "mais ou menos" — sem arma não ficam visíveis, **reavaliar quando houver arma** (fase 5). Pendências herdadas: aim/interação seguirem a cabeça (`HeadAim`) não foi confirmado explicitamente; posição da cabeça (6DoF) só faz sentido com estéreo (fase 4); giro do corpo pelo stick direito (Touch, fase 5).

## 2026-12-11 — Fase 3: head aim (movimento) — corpo segue o yaw da cabeça
**Problema (usuário)**: ao girar a cabeça, o jogador continua andando na direção do corpo do jogo (o movimento lê o yaw do corpo, não a câmera).
**RE**: `0x541e30` = `PlayerMovement::Update` (CoCPlayerMovement.cpp). Chama `0x53f4d0` (controlador de rotação; grava o **quaternion (x,y,z,w) em `this+0xa0`**), depois `0x541660` (posição), e converte o quaternion em matriz com `0x5381e0` (matriz D3D = `R(q)` sem transpor: **linhas = eixos locais no mundo**, linha 0 = frente). Matriz de mundo do nó da câmera: linha 0 = frente (log `Node ...`).
**Implementado** (`BodyYaw=1`): hook em `0x53f4d0` (prólogo conferido): depois do original, `q' = q ⊗ qz(−D)` com `D` = yaw relativo da cabeça (CCW=esquerda); `ApplyHead` passa a usar como base de yaw da câmera o heading do corpo **antes** do patch (`atan2(m1,m0)` do quaternion + constante `c` calibrada no 1º frame, sem patch), para não somar duas vezes. `BodySign=-1` inverte o sentido se andar for para o lado oposto. Log: `Calibracao do corpo ...`, `Corpo: ...` a cada 300 frames. **Hipóteses a confirmar**: ordem x,y,z,w do quaternion; sentido de D; movimento realmente lê `+0xa0` depois do hook.

## 2026-12-11 — Fase 3: BodyYaw revisado antes do primeiro teste (análise estática)
A versão anterior do `BodyYaw` nunca rodou (o último `cocvr.log` é de 16:52, o plugin de 16:57). Revisão do disassembly:
- **Confirmado no código**: quaternion em `+0xa0` é x,y,z,w; `0x5381e0` grava `R(q)` e `0x537f10` faz `v·M`, então frente = linha 0. `q' = q ⊗ qz(−D)` gira o rumo em +D sem mexer no pitch (conferido numericamente). `0x53e030` = getter da frente do jogador (lê `+0xa0`); `0x45d130` = getter do quaternion, usado pela câmera em `0x539ba0`. `0x540ec0` = singleton do jogador (`0x7AB310`): só existe um objeto nesse caminho.
- **Corrigido**: (1) `0x53f4d0` não reescreve `+0xa0` com a pilha de controladores vazia → o giro acumularia a cada frame; (2) `0x53f770` (remove controlador, novo hook) passa `+0xa0` ao próximo controlador → o corpo herdaria o yaw da cabeça; nos dois casos o quaternion original é devolvido antes. (3) Update do jogador pulado com a câmera ainda saindo do quaternion girado → yaw somado em dobro. (4) calibração `c` só aceita frame com |c| < 10° (usa 0); após 300 frames ruins aceita o valor medido e loga `SUSPEITA`.
- **Conhecido, não tratado**: um save (`0x540290`) grava `+0xa0` já girado; efeito ao carregar não verificado.

**Pendente (teste com headset)**: parado, olhar 90° para o lado e andar para a frente → anda para onde olha? Girar com o mouse → imagem gira igual? Voltar a cabeça ao centro → corpo volta? Algum salto ao passar por porta/evento de script? Salvar e carregar com a cabeça virada → direção certa? Log: `Calibracao do corpo` (medido ≈ 0) e `Corpo:`.

## 2026-12-11 — Fase 3: BodyYaw testado com headset, OK
**Teste (usuário)**: "tudo funcionando perfeito". **Log** (22:05, sessão curta, ~40 s): `Calibracao do corpo` medido=0.0 na primeira tentativa; câmera e corpo coerentes com a cabeça entre −31° e +89°; 60 fps; ponte 0,95–2,2 ms/frame; nenhum erro de hook. `BodySign=1` é o sentido certo.
**Não confirmado item a item**: salto ao passar por porta/evento de script e salvar/carregar com a cabeça virada; observar em sessões mais longas.

## 2026-12-11 — Fase 4 iniciada (autorizada pelo usuário): análise e desenho (o código veio na entrada seguinte)
Tudo abaixo vem de leitura do disassembly (`dumpbin /disasm`), sem execução.

**Correção do mapa de render (`08-discovery.md` §5)**: não existe um "objeto do mundo" em `0x5d4cb7`. A lista da cena tem três objetos separados: `BeginScene` (vtable `0x6a5c10`, render `0x5d4da0`), `EndScene` (`0x6a5c04`, `0x5d4d10`) e `Present` (`0x6a5bf8`, `0x5d4ca0` → `0x457040`). O mundo e os efeitos são outros objetos da mesma lista (mundo: `0x5d48a0` → `0x5dcda0` → `0x477fa0`).

**Fatos para o estéreo**
- `0x45b1e0(this=cena, dev)`: câmera em `cena+0x10`; relê view/proj pelos getters `0x434f70`/`0x434fa0` a cada chamada. O mundo também usa esses getters e copia os planos de `cam+0xb0` (`0x59c8a0`) durante o render: culling por passada.
- `cam+0x50..0x8c` = planos em espaço de view (de `SetProjection`); `cam+0xb0..` = em espaço de mundo (`0x434c30`). `cam+0x11c` = setor atual, recalculado no render a partir de `cam+4`.
- `0x49b070` (texturas dinâmicas): thiscall, 2 argumentos (`ret 8`).
- `0x457040` (Present): thiscall, 4 argumentos (`ret 10h`); device D3D9 em `dev+0x68`. Depois do Present zera caches de estado.
- Água `0x5d8600`: a flag `0x8b2d78` alterna a cada chamada (1 = texturas de reflexo, 0 = desenha a superfície). [hipótese] duas chamadas por cena, o que se preserva com duas passadas. O reflexo chama `SetProjection` numa câmera espelhada (`0x5d7f0e`) dentro do render.
- Pós-efeitos (`0x45c040`) partem de cópia do backbuffer, por passada.
- Gamma: as 4 chamadas do jogo a `SetGammaRamp` passam antes por `0x4be240(ramp)` (cdecl, 1 argumento, D3DGAMMARAMP; arredonda os valores no próprio buffer). O patch HD aplica a rampa no Present dele: `lut[c]`, por canal.

**Desenho escolhido**
1. Hook em `0x45b1e0`: se a câmera da cena é a do jogador e há pose válida, chamar o original 2x, direito e depois esquerdo (o monitor fica com o esquerdo). Por olho, gravar `cam+4`, fwd/up, view, projeção e planos; restaurar tudo no fim.
2. Hook em `0x457040`: na 1ª passada só copia o backbuffer (`StretchRect`) para a textura do olho e devolve 0; na 2ª copia e chama o original. Sem cópia dos dois olhos, usar o caminho mono atual.
3. Hook em `0x49b070`: pular na 2ª passada.
4. `H_SetProj` dentro de uma passada: impor a projeção do olho (reflexo da água).
5. Projeção **simétrica** igual nos dois olhos (maior tangente de cada eixo; OpenXR aceita qualquer fov na camada), para HUD/legendas ficarem no infinito em vez de divergirem. Desvia do "assimétrica" do roadmap. O FOV da câmera na fase de update deve cobrir os dois olhos.
6. `vr.cpp`: `xrLocateViews` (poses + fov), um swapchain por olho, camada de projeção com as poses usadas no desenho, 6DoF relativo à posição do recentrar (F8), escala 100 unidades/m no ini.
7. As texturas dos olhos são copiadas **antes** do gamma do patch HD: capturar a rampa com hook em `0x4be240` e aplicar num passe D3D12 próprio. Não chamar o Present do patch HD por olho: o limitador de 60 fps daria 30.

**Prólogos (16 bytes)**: `0x457040` 53 56 57 8b f1 8b 1e 68 2c 01 00 00 53 ff 15 e0 | `0x45b1e0` 51 53 8b d9 8d 43 04 50 8d 4c 24 08 e8 5f 8d 0f | `0x49b070` 83 ec 24 53 55 56 8b 74 24 34 57 8b f9 33 ed 8d | `0x4be240` 8b 44 24 04 05 00 04 00 00 b9 00 01 00 00 8b ff

**A observar no teste**: partículas/água em velocidade dobrada, queries de oclusão (`CreateQuery` em `0x4567e4`/`0x456f9e`, uso não analisado), custo de CPU, nitidez (backbuffer 1920x1080 por olho; `Resolution` em `CoCHD.ini`).

## 2026-12-11 — Fase 4: estéreo implementado e instalado, NÃO testado com headset
Implementa o desenho da entrada anterior (`cocvr.cpp`, `vr.cpp`, `gamma_ps.hlsl` → `gamma_ps.h` pré-compilado com `fxc /T ps_2_0`).
- `H_SetProj`: a câmera do jogador recebe projeção **simétrica** que cobre os dois olhos (`tanH`/`tanV` = maiores tangentes de `xrLocateViews`); aspecto ≈ 0,97 no Quest 2.
- `ApplyHead` guarda o referencial do frame (base do corpo, posição do nó, yaw/posição de referência, olhos). `H_SceneRender` (`0x45b1e0`) desenha a cena 2×: direito, depois esquerdo (o monitor fica com o esquerdo). Por olho, grava pos (`+4`), fwd/up, view e os planos de mundo (`0x434c30`); restaura tudo no fim. Posição do olho = nó + (olho − posição do recentrar) × `WorldScale`. A flag da água `0x8b2d78` volta ao valor inicial antes do 2º olho.
- `H_DevPresent` (`0x457040`): em cada passada captura o backbuffer para a textura do olho (`vr::CaptureEye`: resolve MSAA → passe de gamma D3D9 com a rampa do jogo → textura). Na 1ª passada limpa cor/Z/stencil e **não** chama o Present; na 2ª chama, e o `Present` real recebe `FrameInfo.stereo`.
- `H_DynTex` (`0x49b070`) não roda na 2ª passada. `H_Ramp` (`0x4be240`) captura a rampa de gamma.
- `vr.cpp`: thread XR chama `xrLocateViews`; swapchain estéreo 2W×H (olhos lado a lado, `CopyTextureRegion`); **camada de projeção** com as poses dos olhos usadas no desenho e o fov simétrico. Menus/loading seguem na tela de cinema; frames mono de gameplay seguem na janela, agora dimensionada pelas tangentes reais da projeção.
- Hooks de estéreo opcionais: prólogo não confere ou falha → log e jogo segue mono.
- Novas chaves `[VR]`: `Stereo` (1; 0 desliga), `WorldScale` (100 unidades/m), `EyeGamma` (1). Acrescentadas ao `cocvr.ini` do jogo.

**Checagem estática**: `0x4645f0` (chamada no topo de `0x45b1e0`) só zera a global `0x78bc78`. O fecho de chamadas do render tem ~7500 funções; incrementos de globais encontrados ali não foram analisados: velocidade dobrada de animações/partículas fica para o teste.

**Esperado e não é defeito**: backbuffer 16:9 num FOV ~1:1 por olho → HUD/legendas espremidos na horizontal (~55%) e ~11 px/grau na vertical (mais macio que a tela de cinema). A melhora é uma `Resolution` mais alta/quadrada no `CoCHD.ini`.

**Checklist do teste (log `cocvr.log`)**:
1. `Hook HfeScene::Render / Dev_Present / Characters_UpdateDynTextures / GammaRamp -> OK`.
2. `VR: olhos: IPD≈63 mm` e o fov de cada olho.
3. `Olho 1/0: ... desloc(...)`: deslocamentos laterais ≈ ±3 unidades, sinais opostos.
4. `frame estereo ... copiado=1` e `estereo no total` subindo ~60/s; 60 Present/s; custo da ponte.
5. `rampa de gamma do jogo capturada` (sem ela os olhos saem acinzentados).
6. Dump `proj`: `[0]≈1/tanH`, `[5]≈1/tanV` (se `[0]` continuar 0,733, algo como o Widescreen Fix reescreve o aspecto).
Teste humano: profundidade e escala, água, velocidade de partículas/animações, cintilação entre olhos, HUD, F8.

## 2026-12-11 — Fase 4: primeiro teste ("ambas as imagens pareceram iguais") e diagnóstico
**Medido**: todos os frames de gameplay saem pela camada estéreo; 2 passadas de ~570 draws. Na hora de cada captura, a view da engine difere exatamente 6,3 unidades no eixo X da câmera entre os olhos (IPD 63 mm × `WorldScale` 100). Imagens gravadas (`cocvr_olhoN_{esq,dir}.bmp`, F9 ou 300º frame estéreo): 16–24% dos canais diferem > 8/255; disparidade medida por blocos de **−10 a −73 px** (olho direito deslocado para a esquerda = sinal correto), coerente com objetos a ~0,8–2 m. **Conclusão: o estéreo chega correto às texturas e ao swapchain (olho 0 = view 0 = esquerdo).** A percepção de "iguais" fica a explicar: disparidade real pequena para cena escura/de baixo contraste, ou escala do mundo ≠ 1 u/cm.
**Teste seguinte**: `WorldScale=250` no ini do jogo (exagera a separação 2,5×; o mundo deve parecer pequeno). Se a diferença ficar evidente, o caminho está confirmado no headset e a escala certa é ajustada depois.

## 2026-12-11 — Fase 4: estéreo confirmado no headset
**Teste (usuário)**: com `WorldScale=250` a profundidade ficou evidente (exagerada); com 100 "estava bem melhor". O estéreo funciona de ponta a ponta; **`WorldScale=100` (1 u ≈ 1 cm) mantido** (o ini do jogo voltou a 100). Desempenho com estéreo: **60 Present/s** estáveis, ponte 1–4,7 ms/frame.
**Ainda não avaliado**: água/reflexo, velocidade de partículas/animações, HUD/legendas (espremidos, esperado), nitidez (`Resolution` do `CoCHD.ini`), sessões longas. Diagnóstico F9 (grava os olhos em BMP) fica no código.

## 2026-12-11 — Fase 4: avaliação do usuário e HUD encolhido
**Teste (usuário)**: estéreo correto; animações ok; nitidez ok; água quase sem reflexo, provavelmente o normal do jogo (usuário); **HUD e legendas tão embaixo que não dá para ler**.
**RE**: o GUI é um objeto da cena (vtable `0x631524`, render `0x45cfc0`); `0x4dfd90` (thiscall, args dev/largura/altura, `ret 0Ch`, só chamado por `0x45d01d`) grava PROJECTION = `Ortho(w, h)` (`0x488c84`, thunk D3DX), VIEW = WORLD = identidade (`0x425490` tipos 3, 2, 0x100). Legendas: `CoCSubtitles.cpp` (`0x4c4120`), [hipótese] desenhadas pelo mesmo GUI.
**Implementado** (`H_GuiSetup`): só nas passadas estéreo, depois do original, lê a PROJECTION do cache (`dev+0x8cc+3*0x40`), escala x/y e regrava via `0x425490`. `sy = HudScale` (padrão 40% da altura do olho ≈ ±25°), `sx` corrige a proporção (w:h no FOV do olho), então o texto deixa de sair espremido. Nova chave `[VR] HudScale` (100 = desliga). **Não testado.**

## 2026-12-11 — Fase 4: legendas continuam embaixo; HUD por textura composta
**Teste**: com o ortho do GUI encolhido (o hook rodou nas passadas: `HUD: Ortho 1920x1080 encolhido sx=0.737 sy=0.400`), as legendas **não** mudaram (imagens F9: cutscene de abertura, texto a ~82% da altura). Logo o texto não usa a PROJECTION do cache da engine. Diagnóstico (`HudDiag`): desenhos `XYZRHW` via `0x404a90` (wrapper de `DrawPrimitive`, chamado por ~20 funções), `DrawPrimitiveUP` com declaração (`0x465900`); `0x4257c0` (fim do GUI) desenha lote fixo FVF `0x142`. `0x45cc10` **remove** item do GUI (não adiciona). Legendas: `CoCSubtitles` (`0x4c4010` ctor; itens de texto em `+0x14/+0x174`, polígonos em `+0x2d4/+0x420`).
**Nova abordagem**: hook do render do GUI `0x45cfc0` (thiscall, 2 args). Nas passadas estéreo, `vr::HudBegin` desvia o destino de desenho para uma textura A8R8G8B8 transparente (DS nulo; alfa separado ONE/INVSRCALPHA → imagem pré-multiplicada) desde o início do GUI até o `Present` da passada; `vr::HudEnd` a compõe centrada e reduzida (`HudScale`, padrão agora 55%, proporção 16:9 preservada), abrindo `BeginScene` se necessário. O ortho encolhido foi retirado. Log único da ordem dos objetos da cena (`Cena: N objetos (vtables)`). **Não testado.**

## 2026-12-11 — Fase 4: HUD revertido
**Usuário**: a composição do HUD por textura "não está bom"; pediu para voltar ao estado anterior e deixar o problema no roadmap. Código revertido para o de `7154e46` (estéreo confirmado: sem `HudScale`, sem hooks `0x4dfd90`/`0x45cfc0`/diagnóstico de desenho 2D); chave `HudScale` removida do ini do jogo. Pendência registrada em `09-roadmap.md` ("Pendências para resolver depois").

## 2026-12-11 — Fase 5: controles Touch, giro, vinheta, medição do balanço (NÃO testado com headset)
**RE** (detalhes em `01`, seção "Entrada"): o jogo lê só teclado e mouse por DirectInput8; as ações vêm de uma tabela de teclas viva em `0x79f0f0` (padrões em `0x642298`). Padrão do jogo: W/X/A/D andar, **S = usar**, C agachar, Espaço pular, botão esq. atirar, dir. mirar, R recarregar, Q/E inclinar.
**Implementado**:
- `vr.cpp`: ações OpenXR (perfil `oculus/touch_controller`): analógicos, A/B/X/Y, menu, cliques dos analógicos, gatilhos, grips; `xrSyncActions` por frame do headset; sem foco (painel do VD) = tudo solto. Contador de toques para um toque curto não se perder entre leituras do jogo.
- `input.cpp` (novo): hook da IAT `DirectInput8Create` → `CreateDevice` → `GetDeviceState`/`GetDeviceData` do teclado e do mouse; soma ao que o device real devolveu (teclado/mouse físicos continuam valendo). Botões mapeiam para **ações da tabela do jogo** (`bN`, segue o que o usuário configurar), tecla (`kXX`) ou botão do mouse (`mN`). Padrão: A usar, B pular, X recarregar, Y `I`, gatilho esq. `H`, gatilho dir. atirar, grip esq. agachar, grip dir. mirar, clique esq. Shift, clique dir. Backspace; menu: toque = Esc, segurar 0,8 s = recentrar. Nos menus (frame sem câmera do jogador): analógico esq. = setas, A = Enter, B = Esc, analógico dir. = cursor, gatilho dir. = clique.
- Giro no analógico direito por deslocamento de mouse injetado (o yaw do jogo continua sendo o oficial): suave (`TurnSpeed` °/s, curva quadrática) ou degraus (`TurnMode=1`, `SnapDeg`, num frame só). Contagens/grau autocalibradas pelo yaw do corpo (`0x53f4d0`) e logadas.
- Vinheta: quad preso à cabeça (espaço VIEW, alfa radial, textura 512²), abre/fecha mudando o tamanho; só em gameplay. `Vignette=0` por padrão.
- Balanço: log a cada 5 s do desvio rms da altura da câmera e da velocidade; `BobFilterMs>0` desenha os olhos na altura suavizada.
- Novas chaves: `[VR] BobFilterMs`; seção `[Controls]` (`Enable`, botões, `Deadzone`, `TurnMode`, `TurnSpeed`, `SnapDeg`, `TurnCountsPerDeg`, `TurnAutoCalib`, `CursorSpeed`, `Vignette`, `VignetteOnMove`). Acrescentadas ao ini do jogo.

**Checklist do teste (log)**: `Controles: hook ...` (CreateDevice, GetDeviceState/Data); `perfil de controle ... touch_controller`; `leituras/s` (qual caminho o jogo usa; falhas do mouse = janela sem foco); a tabela de teclas logada confere com o padrão (códigos de mouse 6/7); `calibracao do giro` estabiliza; `Balanco:` rms parado vs. andando.
**Teste humano**: andar/strafe, usar, pular, agachar, mirar/atirar, recarregar; giro suave e em degraus (degrau num frame só?); menus (cursor, Enter/Esc, pausa, salvar/carregar); o que fazem Y/gatilho esq./clique dir. (I, H, Backspace); conferir a tela de controles do jogo. Insanidade/tremores: observar e relatar, ainda sem tratamento.
**Execução curta (40 s, menu principal, headset conectado, sem jogar)**: hooks OK; teclado e mouse usam o **mesmo** `GetDeviceState` (um hook só), **60 leituras/s cada, inclusive no menu**, `GetDeviceData` nunca chamado; leitura do mouse funciona no menu (1 falha só na criação). A tabela viva confere com os padrões (`12/13:m07`, `14/15:m06`). Ações OpenXR criadas; foco perdido quando o headset ficou ocioso (`xrSyncActions 8`), como esperado. Logs extras para o teste: mudança gameplay/menu, bordas de cada botão com o alvo resolvido, Esc injetado. O jogo importa `GetCursorPos` uma vez **[hipótese]**: o cursor dos menus vem dos deltas do DirectInput (o mouse é lido a 60/s no menu); confirmar no headset.

## 2026-12-11 — Fase 5: pular/agachar no analógico direito
Pedido do usuário. Analógico direito para cima = pular (`RStickUp=b10`), para baixo = agachar (`RStickDown=b9`): dispara uma vez ao passar de 70%, rearma no centro; com o analógico mais na vertical que na horizontal o giro fica suspenso. Botões reorganizados: **B = I (inventário [hipótese])**, Y = Backspace, grip esquerdo e clique do analógico direito livres. Ini do jogo atualizado. Não testado.

## 2026-12-11 — Fase 5: primeiro teste dos controles (log)
**Log**: perfil `oculus/touch_controller` nos dois controles; todos os botões chegam com o alvo certo (A→S, B→I, X→R, gatilho dir.→mouse 6, grip dir.→mouse 7, gatilho esq.→H, clique esq.→Shift); analógico direito ↑/↓ registrado. **Giro**: no começo 400 contagens injetadas = 0° (trecho em que o jogo não deixa girar, provável abertura); depois calibrou estável em **≈22,7 contagens/grau** → novo padrão `TurnCountsPerDeg=22.7` (o degrau usava 5, ~4,5× pequeno). **Balanço**: andando a 60–290 u/s a altura oscila 0,4–2,2 u rms (≈1–2 cm); picos de 11–20 u coincidem com pulos/agachar → balanço do jogo é pequeno; `BobFilterMs` continua opcional. Modo gameplay/menu piscava por 1–2 frames (frames sem `UpdateView`) → agora só vira "menu" após 15 frames seguidos.
**Falta do usuário**: impressão subjetiva (giro, menus/cursor, inventário na tecla I, pausa/salvar), tremores e insanidade.

## 2026-12-11 — Fase 5: avaliação do usuário e cursor nos menus
**Usuário**: giro suave OK; pular/agachar no analógico OK; B abre o inventário (I), mas a imagem fica **esticada** (pendência no roadmap, para depois); nos menus o cursor anda na horizontal mas **não na vertical**; tremores/insanidade: nada incomodou.
**Causa (log)**: com pausa/inventário abertos o jogo continua chamando `UpdateView`, então o mod ficava em modo gameplay. O analógico direito na horizontal girava, e o giro move o cursor; na vertical virava pular/agachar.
**Correção**: modo menu também quando o cursor do jogo está visível: byte `0x6c7ffc`, gravado por `0x4016b0`, chamado pelo gerenciador de mouse `0x417e90` (1 com menu ativo, 0 sem). Log `Controles: cursor do jogo VISIVEL/oculto`. Não testado.

## 2026-12-11 — Fase 5: "toque duplo" no botão de ação
**Usuário**: cursor nos menus OK, mas o botão de ação (A) parecia dar toque duplo.
**Causa (log)**: o byte do cursor `0x6c7ffc` ficou 1 durante o jogo inteiro (desde 23:36:19 todas as entradas saíam como `[menu]`). Só o gerenciador de mouse dos menus `0x417e90` grava esse byte, e ele não roda no jogo, então o último valor fica. Em modo menu, A virava **Enter** em vez de S (usar).
**Correção**: hook em `0x417e90` (prólogo conferido; `__fastcall` para preservar ecx). Menu = `0x417e90` rodou há menos de 150 ms **e** ligou o cursor. Medido sem headset no menu principal: 60 chamadas/s, cursor=1. Log a cada 5 s: `menu-mouse N/s cursor= byte=`. **A confirmar no headset**: no jogo deve dar `menu-mouse 0/s`.

## 2026-12-11 — Fase 5: toque duplo, causa real
**Log**: `0x417e90` roda 60/s **também no jogo**; o cursor liga quando a tela de menu atual não é "BLANK" (`0x40e490`), e isso pisca por 1–2 frames o tempo todo durante o jogo (avisos/telas 2D). Um A apertado em modo jogo (tecla S) virava Enter quando o modo piscava para menu, e depois S de novo = segundo "usar".
**Correção**: botões e analógico esquerdo têm o **mesmo destino em qualquer modo** (saíram A=Enter, B=Esc e as setas dos menus). Só o analógico direito depende do modo (cursor × giro + pular/agachar), que só troca depois de 0,15 s estável (log `analogico direito em modo JOGO/MENU`). Nos menus: cursor + gatilho direito (clique) + Menu (Esc).

## 2026-12-11 — Fase 5: menus com teclas de volta e cursor no headset
**Usuário**: toque duplo resolvido; mas nos menus só o cursor funciona (ruim) e **o cursor não aparece no headset**, só no monitor.
**Causa do cursor**: o jogo desenha o cursor em `0x404f40` (cdecl, arg = wrapper do device), chamado dentro de `Dev_Present` `0x457040` (em `0x457054`), **depois** da nossa captura dos olhos. Fora do estéreo (menu principal) a captura é no Present real e o cursor aparece.
**Correções**: (1) nas passadas estéreo, com modo menu estável e o byte do cursor ligado, `H_DevPresent` chama `0x404f40` antes de capturar (se `0x6c7ff8` estiver pendente, não chama: ela o consome). (2) Nos menus voltam A = Enter, B = Esc e analógico esquerdo = setas, agora **com trava por toque**: cada botão/direção guarda o modo do momento em que foi apertado até ser solto (é o que evita o toque duplo). Não testado; instalação pendente (jogo aberto).

## 2026-12-11 — Fase 5 concluída
**Usuário**: cursor aparece no headset; menus com setas/A/B e cursor OK; "usar" sem toque duplo. Fase 5 encerrada (roadmap). Ao fechar, o jogo terminou normalmente desta vez (o travamento na saída segue como pendência intermitente).

## 2026-12-11 — Planejamento da fase 7: braços nos controles com IK (grill)
Sessão de grill com o usuário: a Q1 ("D sem IK") foi revertida. Decisões na rodada 4 de `04-decisoes.md`, fases 7a/7b em `09-roadmap.md`.
**RE estático** (detalhes em `01`, seção "Braços do jogador"): os braços são um esqueleto de HfeNode (árvore com quaternion/translação locais e mundo = local × pai), skinning na GPU. O jogo já grava ossos pela API de nó (`0x564170`/`0x564c80`); gancho candidato depois de `CoCPlayerArms::Update` (`0x542850`). O `CoCPlayerArmIK` do jogo só serve às animações de alcançar objetos (um braço, lei dos cossenos). A direção do tiro vem dos marcadores `BarrelStart`/`BarrelTarget` da arma, não da câmera, mas a origem é projetada num plano do jogador. Há animações `NoWeapon`. Nada disso foi medido em execução.
Próximo passo (com autorização): sonda 7a só de log, numa sessão de teste qualquer (a fase 5 já está concluída).

## 2026-12-12 — Fase 5b: painel para cutscenes e menus (NÃO testado com headset)
Autorizada pelo usuário. **RE** (detalhes em `01`, seção "Cutscenes"): cutscene que toma a câmera = contador global `0x7aadf4` > 0 (`0x51d750` incrementa e troca a câmera ativa pela da cutscene; `0x51d950` decrementa e devolve a câmera salva em `0x7aadf8`). `VM_FUNCTION_PLAYCAMERAANIMATION` é stub no PC.
**Implementado** ("modo painel"):
- `cocvr.cpp`: painel = (`PanelCutscenes` e contador > 0) ou (`PanelMenus` e `input::MenuActive()`, o mesmo modo menu estável de 0,15 s da fase 5 = cursor do jogo ligado: pausa/inventário/diário). Decidido no `SetProjection`/`UpdateView` da câmera do jogador. No painel: projeção **original do jogo** (16:9), sem cabeça na câmera, sem estéreo, corpo sem o yaw da cabeça; o frame vai para a tela de cinema. Cada câmera guarda o último pedido de projeção do jogo; se o modo mudar e a câmera não chamar `SetProjection` de novo (ex.: câmera da cutscene criada antes), o `UpdateView` reaplica a projeção certa (log `Painel: projecao da camera ... refeita`).
- Controles: o modo jogo/menu agora depende de "câmera do jogador vista" (não da pose usada), senão o painel prenderia o modo menu; em cutscene os controles ficam no modo menu (cursor/Enter/Esc).
- `vr.cpp`: painel **curvo** (`XR_KHR_composition_layer_cylinder`, ativada se o runtime oferece; `PanelCurved=0` volta ao quad plano). Cilindro com eixo na posição da cabeça do recentrar, raio = `ScreenDistCm`, arco com o mesmo ângulo da tela aprovada (2·atan(largura/2·dist) ≈ 77°).
- Entrar no painel com a câmera do jogador viva (pausa/inventário/cutscene) **só move o painel** para a frente da cabeça; a referência de yaw/posição do jogo não muda (senão o mundo giraria ao fechar o inventário). Menu principal/loading, F8 e Menu segurado continuam recentrando tudo.
- Novas chaves `[VR]`: `PanelCutscenes`, `PanelMenus`, `PanelCurved` (padrão 1). Acrescentadas aos dois ini.

**Checklist do teste (log `cocvr.log`)**:
1. `VR: inicializado (... painel CURVO)`.
2. Inventário (B), diário, pausa: `Painel: LIGADO (cutscene=0 menu=1)` e `tela virtual posicionada ... (so o painel)`; imagem 16:9 sem esticar. Se o inventário **não** ligar o painel, o cursor não acende nele e a pendência do inventário esticado continua.
3. Cutscene: `Painel: LIGADO (cutscene=1 ...)`, `projecao da camera ... refeita` se for câmera própria; volta a `desligado` no fim e depois de carregar um save.
4. Ao fechar o painel, o mundo não gira (mesma frente de antes).
**Teste humano**: o cilindro aparece de frente (se aparecer atrás/de lado, a convenção da pose está errada); conforto nas cutscenes; legendas legíveis nas cutscenes (bônus esperado); vídeos de abertura e loading no painel; algum trecho ainda arrasta a câmera?

## 2026-12-12 — Fase 7a: sonda dos braços implementada e instalada (NÃO testada)
`src/cocvr/armprobe.cpp` (só log; nada é gravado no jogo). Ligada por `[ArmProbe] Enable=1`, já ligada no ini do jogo; `cocvr.cpp` só chama `armprobe::Init/OnSetProjection/OnUpdateView`. Prólogos conferidos no exe (REA).
- Hook depois de `CoCPlayerArms::Update` (`0x542850`): raiz `ArmsMain+0x10` e índice no registro de nós (`*(0x8a6768)+4+idx*0x6d`, confirmado em `0x5641f0`/`0x4d7120`); despejo da árvore de ossos (pré-ordem: índice, ID, flags, pai, posição na base da câmera frente/direita/cima, comprimento até o pai, quaternion/translação locais) ao mudar arma/visibilidade, a cada `DumpSec` e no F10; linha por segundo com visibilidade (bit 0x4 da raiz, `+0x95`), arma `+0xa0/+0xa4`, velocidade, FOV pedido pelo jogo e, para as 5 matrizes `+0xa8…+0x1a8`, máximo de rotação/translação no segundo; diff de campos inteiros pequenos/bools em `ArmsMain`, objeto da arma (`+0xa0`, 0x300 bytes) e jogador (`0x7ab000`, 0x800 bytes), silenciando os que mudam sempre.
- Hook de `0x4ea5d0` (origem do tiro, thiscall sem args): `BarrelStart/Target`, direção, ângulo com a câmera, origem − cano (efeito da projeção), cadeia de pais do cano marcando os nós da árvore dos braços (responde "arma filha da mão?").
- Hook de `0x544e20` (`ArmsMain::Show(char)`, `ret 4`): argumento, quem chamou, arma.
- Ordem: tempo médio braços→UpdateView e UpdateView→braços (240 amostras).
- `0x4ea870` não foi ganchada (Ghidra não a reconhece como função; a direção sai dos mesmos marcadores).

**Roteiro do teste** (anotar o horário aproximado de cada passo): parado sem arma ~10 s; andar ~10 s; sacar o revólver/pistola, ficar parado; mirar (grip) 3× segurando ~2 s; atirar 3× com intervalo; recarregar; andar com a arma; trocar de arma e guardar. F10 no teclado marca o log. Depois, mandar o `cocvr.log`.

**Acréscimo (pedido do usuário, sem armas no capítulo 1)**: F11 em gameplay dá as armas do jogador chamando `Inventário::AddWeapon` (`0x42aad0`) com os nomes lidos da base `CoCWeapons`, filtrados por nome (revólver, colt, espingarda, thompson, springfield, faca, pé de cabra…), 60 de munição; o log lista todas as entradas (`Armas: #i 'nome'`). Chaves `GiveWeaponsKey` (122 = F11, 0 desliga) e `GiveAmmo`. Risco: modelo/animação da arma pode não estar carregado no capítulo 1 (crash possível); não salvar o jogo depois de usar.

## 2026-12-12 — Fase 5b concluída
**Usuário**: "deu certo". **Log** (sessão de ~3 min): `painel CURVO`; menu com cursor liga o painel (`menu=1`) e desliga ao fechar; duas cutscenes ligaram o painel (`cutscene=1`), com a projeção da câmera refeita para a do jogo (55°, 1,778) e o painel movido sem recentrar (`so o painel`); o contador voltou a 0 no fim de cada uma. Sem falhas OpenXR.
**Não verificado separadamente**: diário, vídeos de abertura, contador depois de carregar um save, animações de câmera por script (stub no PC).
**Próximo candidato** (aguarda autorização): apontar o cursor dos menus com o controle (raio da pose `aim` contra o painel). Precisa achar as globais da posição do cursor do jogo (o cursor anda por deltas do DirectInput).

## 2026-12-12 — Fase 7a: primeira execução da sonda (log)
F11 deu as 8 armas do jogador (`CoCWeapons`: 0 noname, 1 coltrevolver, 2 shotgundouble, 3 crowbar, 4 knife, 5 coltsemi, 6 tommygun, 7 springfieldrifle, 8 lightninggun; 9–23 são de NPCs/objetos: axe, nightstick, claws, torch, binoculars…); troca entre elas sem crash. **`ArmsMain+0xa0` é o ID da arma** (índice em `CoCWeapons`), não ponteiro.
**Árvore dos braços** (raiz `ArmsMain+0x10` = nó idx 73, ID 1 = raiz do animador; registro de nós `0x7ae810`):
- Braço da arma: ID 24 (#113, clavícula) → **ID 25 ombro** (#115) → **ID 26 cotovelo** (#117, braço 56,2 u) → **ID 27 mão** (#119, antebraço 39,7 u). As armas são subárvores **filhas da mão ID 27** (ID 50 com marcadores 83/84, ID 353…; a arma em uso: ID 51 → ID 87 = `BarrelStart`). Cadeia do cano: 87 ← 51 ← 27 ← 26 ← 25 ← 24 ← 4 ← 3 ← 2 ← 1 (raiz) → **a arma é filha da mão: mover a mão move a arma e o tiro.**
- Outro braço: ID 313 → 314 → **315** (54,2 u) → **316 mão** (55,0 u), com **ossos de dedo** (4 dedos × 3 juntas: 317–319, 321–323, 325–327, 329–331). Com arma de uma mão fica ~1,7 m para o lado (fora da vista) [hipótese: é assim que o jogo "esconde" a mão livre].
- Lados (esq./dir.) não determinados: a base de câmera usada na sonda (`*(0x7ab004)` +0/+0xc) dá ângulos incoerentes (tiro a 81–179° da "frente"); distâncias entre ossos valem, direções relativas à câmera não.
**Matrizes `ArmsMain+0xa8…`**: só `+0x128` se mexe (1–4°, inclusive parado) → tremor/oscilação da mira; `+0xa8/+0xe8/+0x168/+0x1a8` ficaram identidade o tempo todo (recuo e balanço não estão nelas).
**Tiro**: `0x4ea5d0` chamado 2× por tiro, sempre do mesmo `CoCWeaponBallistics`; origem final ≠ cano por 44 a 1835 u (a projeção no plano mexe muito) → a investigar antes da 7b.
**FOV**: 55 → 39,5 duas vezes **sem arma** (`FieldOfVisionMax` = 39,5); com arma ficou em 55 o tempo todo.
**Visibilidade**: `ArmsMain::Show(0)` chamado (de `0x525093`, `0x524b30`, `0x524ad2`); o bit 0x4 da raiz não acompanha a arma (0 com arma na mão) → não é o indicador de visível.
**Inconclusivo**: ordem braços × `UpdateView` (intervalos de 0,03–0,04 ms nos dois sentidos: o método por tempo não serve); diff de campos estourou o limite (600 linhas) sem horário das ações do usuário.

## 2026-12-12 — Fase 7a: segunda execução (grip e tiros com horário) e sonda v2
**Usuário**: braços e arma apareceram e seguiam a cabeça (`HeadNode=1`); mexer o mouse para cima/baixo dava uma "rotação estranha" nos braços (o jogo monta a raiz com a matriz da câmera dele, que inclui o pitch do mouse; o `HeadNode` a substitui sem esse pitch; na 7b os braços deixam de depender da câmera). Mirar: a arma sobe "um pouco"; nenhum travamento.
**Mirar** (botões do controle com horário × diff): grip apertado → `ArmsMain+0x94` e `+0x96` = 1 e estado `ArmsMain+0x4` 2 → 3 no mesmo quadro; `+0x95` = 1 ≈0,5 s depois (arma erguida); tudo volta ao soltar. **Sem mudança de FOV** com arma (o 55 → 39,5 da 1ª execução foi sem arma). [hipótese] o bônus é o `SteadinessAimed` 1,0 × `SteadinessNotAimed` 0,8 do XML de configurações (`PlayerArmsSteadiness`).
**Tiro**: com o revólver o cano é o nó ID 83 e o alvo ID 84 (subárvore ID 50 da mão). `0x4ea5d0` roda também 1×/s enquanto mira. **A origem é recuada ≈55 u ao longo do próprio cano** (origem − cano ≈ −55·direção): mesma linha de tiro, só o ponto de partida volta para perto do jogador. Logo a direção do tiro é a do cano; a projeção não desvia o tiro.
**Sonda v2**: base de câmera = `HfeCamera` +0x04/+0x10 lida logo após o `UpdateView` original (antes da cabeça do VR), para dizer qual braço é esquerdo/direito; `MaxDiffLines` 3000. A ordem braços × `UpdateView` deixa de ser pergunta: na 7b os ossos são gravados depois de `0x542850` em coordenadas de mundo, sem depender da câmera.

## 2026-12-12 — Fase 7a: terceira execução (sonda v2, lados) — sonda concluída
Base da câmera corrigida (HfeCamera logo após o `UpdateView`; "dir" = direita). Coordenadas em u ≈ cm, relativas ao olho do jogo.
- Raiz dos braços (ID 1) ≈ 54 atrás e 35 abaixo do olho (bate com `PlayerArmMain` `OffsetBack` 25 + `OffsetDown` 34,8 do XML).
- **Braço da arma = braço DIREITO**: clavícula ID 24 no centro (dir ≈ 1), ombro ID 25 em dir ≈ +28, cotovelo ID 26, mão ID 27 (dir +16…+44). Confirma a premissa da Q16 (modelo destro → canhoto por espelhamento).
- Sem arma (ID 0): mão ID 27 fica ≈ 1 m abaixo do olho (cima ≈ −107…−120) → fora da vista; a malha existe e é posta pela animação `NoWeapon`. Para "mãos sempre visíveis" (Q4) basta a 7b posicionar a mão.
- Com arma (coltsemi, crowbar, knife, shotgun): mão ID 27 a 20–60 à frente, 16–33 à direita, 25–60 abaixo do olho.
- **O outro braço (IDs 313→314→315→316, com dedos 317–331)** sai do mesmo lado (dir ≈ +28) e a mão fica estacionada ≈ 1,5 m à direita em **todas** as armas, inclusive a espingarda → não é usado no manejo de arma; [hipótese] é o braço do IK de alcance (`CoCPlayerArmIK`).
- Sob a mão ID 27 ficam várias subárvores de arma ao mesmo tempo (ID 50 com marcadores 83/84, ID 51 com 87, ID 353, ID 252 com ≈ 70 nós incluindo cadeias de 3 juntas tipo dedos (IDs 290–306) a ≈ 56 da mão [hipótese: mão esquerda/apoio embutida no modelo de arma de duas mãos]). A mão da arma (ID 27) não tem ossos de dedo próprios.
**Em aberto para o início da 7b**: onde fica a mão esquerda nas armas de duas mãos (dump limitado a 220 nós; ver subárvore ID 252) e se a malha dos braços aparece quando a mão sem arma é trazida para a frente.

**Usuário (3ª execução)**: sem arma não viu mão (coerente: mão ≈ 1 m abaixo do olho); com a espingarda a mão esquerda segurava a arma — mas o braço livre do esqueleto (313–316) ficou estacionado, logo **a mão de apoio vem embutida no modelo da arma**. Decisão Q25 (`04-decisoes.md`): esconder essa mão embutida e levar o braço livre ao controle da outra mão; encaixe por proximidade registrado como fase 7c no roadmap.

## 2026-12-12 — Fase 7b, 1ª parte: braços nos controles com IK (NÃO testada com headset)
Pedido do usuário: 7b antes da 6, braços IK sempre visíveis. A releitura dos despejos corrigiu a 7a e a Q25 (ver `01`, fim da seção dos braços): bit `0x4` = escondido, ID 252 não é mão de apoio, braço esquerdo provável 5→8.
**Implementado** (`arms.cpp`, `[Arms]`):
- `vr.cpp`: poses `grip` (posição) e `aim` (direção) dos dois controles, na mesma amostra dos olhos.
- Tronco (ID 2) preso abaixo da cabeça e virado para o yaw dela; IK de dois ossos por braço; escala padrão 60% (em 100% o braço tem ≈ 1,6× o real); estica até 15% e depois o ombro acompanha; metade da torção do punho vai ao antebraço. Roda depois de `0x542850` (lógica/tiro), no fim do `UpdateView` e antes do desenho.
- O cano (`BarrelStart→BarrelTarget`) é alinhado ao `aim`, medido uma vez por arma. A origem do tiro passa a ser o cano (`RealMuzzle`), só para a arma do jogador.
- Braço esquerdo: tenta 5→8; se não existir, usa 313→316 (Q25) e o log diz qual. O 313 sem uso é encolhido a um ponto (Ik* ignoradas no visual).
- `HeadNode` desligado e grip direito sem "mirar" neste modo. Em painel/cutscene ou sem pose, os ossos voltam à animação do jogo.
- Os hooks de `0x542850`/`0x4ea5d0` agora são do `arms.cpp`, que chama a sonda.
**Verificado offline** (`tools/armtest`, ossos direitos do log, esquerdo espelhado por suposição, 20 mil poses): mão no controle e cano na direção do `aim` (erro < 0,1 u / 0,1°), restauração exata. Isso não prova malha, visibilidade nem IDs do esquerdo.
**Ainda não feito**: `Hand=L` (a decisão é esquerda por padrão; por ora direita), dedos pelo grip/gatilho, chave para soltar a mão nas animações, recuo.
**Teste no headset**: (1) sem arma, as duas mãos aparecem? a esquerda é mesmo mão esquerda? (2) F11 dá armas: a mira segue o controle? o tiro acerta? (3) tamanho (`ScalePct`), posição (`PalmOffset`), inclinação (`HandPitch`); (4) andar/girar: as mãos tremem?; (5) espingarda e recarga; (6) abrir/fechar o inventário; (7) olhar para a direita, para trás e para baixo: sobra braço solto ou malha esticada?; (8) atirar com a arma atravessando parede/porta: com `RealMuzzle` o tiro pode começar do outro lado.
**Log**: `Bracos: esquerdo ok`/`direito ok` (ou `NAO encontrada`), `erro` ≈ 0, `arma no ID`, `pose do controle ... VALIDA`.

## 2026-12-12 — Planejamento da interação pela mão (grill, fases 7d/7e)
Pedido do usuário: levar a mão até a porta para executar a ação. Decisões na rodada 5 de `04-decisoes.md`, fases em `09-roadmap.md`. Nenhum código alterado.
**RE estático** (detalhes em `01`, seção "Interação e portas"): o "usar" passa por uma lista central de nós de ação; `0x53d700` escolhe o alvo por olhar, distância e centro da tela, e pode ser desviada para escolher pela mão. A porta de girar tem função própria (`0x50d420`) que aplica a rotação, testa bloqueio e desfaz.
**Dificuldade estimada**: média-baixa para disparar a ação com a mão (7d); alta para a porta seguir a mão (7e). Nada medido em execução.
**Próximo**: concluir a 7b (em andamento). A sonda de interação pode vir antes, mas o código dela aguarda autorização do usuário.

## 2026-12-12 — Fase 7b, 1ª parte: teste no headset
**Usuário**: braços pequenos, "frágeis e delicados"; "o resto funcionou perfeitamente". **Log** (~3 min): braço esquerdo = IDs 5–8 (a reserva 313–316 não foi usada), torção natural ±90/101°, erro da mão 0,00 u e até 0,04° nas amostras conferidas; faca (69), coltsemi (51) e espingarda (48) reconhecidas; 35 registros de origem do tiro, todos com origem − cano = 0; sem exceções.
**Mudança**: `ScalePct` 60 → **75** (padrão e ini do jogo), a confirmar no headset.
**Falta na 7b**: `Hand=L`, dedos pelo grip/gatilho, chave para soltar a mão nas animações.

## 2026-12-12 — Fase 7b, 2ª parte: dedos pelo grip/gatilho (NÃO testada com headset)
Os despejos do teste da 1ª parte deram as duas poses, feitas pelo próprio jogo: aberta (`NoWeapon`) e punho (segurando a faca). A mão esquerda é o espelho exato da direita (x e y do quaternion trocam de sinal). Dedos: polegar 28–30, indicador 31–33, médio 34–36, anelar 37–39, mínimo 40–42; esquerda = −19.
**Implementado**: `vr.cpp` lê gatilho e grip analógicos; `arms.cpp` interpola aberta → punho (gatilho = indicador; grip = os outros, polegar incluído). Mão direita com arma: pose da animação. `[Arms] Fingers=0` desliga. `armtest` cobre os dedos (passou).
**Teste no headset**: fechar/abrir cada mão sem arma; só o indicador no gatilho; sacar e guardar a arma (a mão direita deve pegar e soltar a pose dela); mão esquerda com a arma na direita; tamanho com `ScalePct=75`.

## 2026-12-12 — Sonda de interação implementada e instalada, ligada no ini do jogo (NÃO testada)
`src/cocvr/doorprobe.cpp`, só log, `[DoorProbe] Enable=0` por padrão. Independe de `[Arms]` e `[ArmProbe]`, mas precisa da cabeça controlando a câmera (VR ligado).
- Hooks que só observam: `0x53d700` (alvo escolhido pelo jogo), `0x53dae0` (ação do "usar"), `0x50d420` (rotação da porta: conta chamadas e as que o jogo desfez).
- Por quadro (15 varreduras/s): pontos de ação a até `RangeCm` do olho, estado/tranca das portas, mão entrando/saindo do alcance `ReachCm`.
- **Grip de qualquer mão = `MARCA`**: distância da mão aos 4 pontos mais próximos e aos marcadores da porta.
**Verificado offline** com memória simulada (porta de girar, bloqueio, ponteiro inválido, nó destruído): linhas corretas, sem falha. Não prova os offsets no jogo real.
**Limite**: não responde se `0x50d420` aceita ser chamada fora da animação nem se dá para terminar o movimento a partir do meio; isso exige gravar na porta (teste ativo no início da 7e).
**Roteiro do teste** (`[DoorProbe] Enable=1`): (1) encostar o controle na maçaneta e apertar o grip, dos dois lados da porta, em 3 ou 4 portas; (2) abrir e fechar com o A; (3) abrir ficando no caminho da porta; (4) porta trancada: grip na maçaneta e A; (5) grip em gaveta, item e botão.
**Log**: `Interacao: hook ... -> MH_OK` (3×), `MARCA`, `no->marcA/B`, `mao -> marcador`, `ESTADO`, `PAROU`, `BLOQUEADA`.

## 2026-12-12 — Fase 7b: 2º teste no headset e correções (correções NÃO testadas)
**Usuário**: a "espingarda" (arma 6 para ele; pelo log, o rifle Springfield, ID de arma 7) gruda na mão esquerda; a arma 8 (lightninggun) fica deslocada; ombros mais para trás; cotovelo dobra demais. Dedos e tamanho de 75%: sem reclamação.
**Causas (log)**: o nó do rifle (ID 53, cano 89/90) é **filho da mão esquerda (ID 8)**, a 152 u do punho; é a única arma assim (tommygun = ID 49, lightninggun = ID 252, ambas na direita). Na lightninggun o cano passa 32 u para o lado da palma (a mão segura uma alça por cima): usar os nós dos dedos como "cima" a girava ≈ 90°.
**Correções**: "cima" da arma = cima do tronco na pose animada, no espaço da mão (na coltsemi e na espingarda dá o mesmo que os dedos); rifle recolocado na mão direita com a relação mão direita → arma da animação; os dois medidos ao vivo até a animação parar por 0,3 s e depois fixos. `ShoulderBack` 6 → 14; novo `ArmLengthPct=88` (encurta braço/antebraço sem mudar grossura nem mão). `armtest` cobre rifle na esquerda e "cima" (passou).
**Teste**: armas 6, 7 e 8; pistola e espingarda continuam certas?; recarga/ferrolho do rifle (a mão esquerda livre não acompanha); cotovelos e ombros.
**Log**: `arma no ID 53 (da mao esquerda, levada para a direita)`, `arma no ID 252 | na mao: cano(...) cima(...)`.

## 2026-12-12 — Sonda de interação: 1ª execução
Hooks OK, sem exceções. O usuário marcou uma porta com as duas mãos, fechada e aberta, e usou o A três vezes; duas aberturas e uma ação na porta já aberta.
**O ponto de ação fica na maçaneta?** Não: fica à frente dela, a 31,5 u do plano da porta (há um de cada lado, um por marcador). Altura e largura batem com a mão.

| Toque | mão → ponto | mão → linha entre os marcadores | mão → plano da porta |
|---|---|---|---|
| esquerda, fechada | 15,5 | 6,4 | 17,4 |
| direita, fechada | 13,3 | 2,5 | 18,5 |
| direita, aberta | 15,3 | 13,9 | 25,0 |
| esquerda, aberta | 10,0 | 3,3 | 22,0 |

Com 15 cm até o ponto, dois dos quatro toques ficariam de fora; até a linha, os quatro entram. Amostra de uma porta só.
**Estados**: 0 fechada, 1 aberta, 2 abrindo, 3 fechando. Três portas se moveram sem "usar" registrado [hipótese: script ou NPC]. Nenhum bloqueio registrado.
**Defeitos da sonda, corrigidos depois** (verificados só offline): não achava a porta dona do ponto (filtro de alinhamento errado), então não houve linhas de estado, tranca e parada; só começava a varrer depois do 1º "usar"; usava a posição em cache, velha na porta aberta.
**Falta medir** (versão corrigida, instalada em 2026-12-12): outras portas e o outro lado, porta bloqueada, porta trancada, gaveta, item e botão.

## 2026-12-12 — Fase 7b: 3º teste no headset; posição da lightninggun e modo de ajuste (NÃO testado)
**Usuário**: quase tudo certo (rifle, ombros e cotovelo sem reclamação); a arma 8 continua deslocada, agora para cima. **Log**: "cima" medido = −Y da mão (palma para cima): na animação a mão segura a arma por baixo e o corpo dela passa 32 u acima da palma (≈ 24 cm na escala 75%), centrado de lado. A malha da arma está num `.xbd` de fase, não extraída.
**Implementado**: ajuste de posição por arma em `[ArmsGrip] W<ID>=frente,direita,cima`; `W252=0,0,-15` é chute inicial. Modo de ajuste no headset: F7 liga, grip esquerdo agarra e move a arma (só posição), soltar grava no ini. `armtest` cobre o deslocamento nas duas situações (passou); o agarrar/gravar não tem teste automático.

## 2026-12-12 — Sonda de interação: 2ª execução (versão corrigida)
Sonda sem exceções; agora acha a porta dona de cada ponto e acompanha o estado. 12 marcas em 5 portas: 3 de girar (2 trancadas, 1 livre, aberta e fechada) e 2 falsas. Todas com as duas mãos.
**Alcance** (porta de girar, somando a 1ª execução: 4 portas, 12 toques): mão → ponto 10,0 a 22,7 (5 de 12 cabem em 15 cm); **mão → linha entre os marcadores 2,5 a 13,9 (12 de 12)**. Porta falsa (só um marcador, 4 toques): mão → ponto 11,3 a 16,3 (2 de 4 em 15 cm). Com 20 cm e a regra da linha, os 16 toques entram.
**Trancada**: `*(porta+0x24)+8` = 1 nas 2 de girar e nas 2 falsas; o "usar" chega nelas, mas estado e giro não mudam.
**Ciclo da porta livre**: fechar 1 → 3 → 0 e abrir 0 → 2 → 1, 90° em 1,0 s, 60 rotações, nenhuma bloqueada. O marcador acompanha o giro.
**Alvo do jogo**: o "usar" pode escolher o ponto do outro lado da porta (aconteceu nas 2 trancadas); na 7d, identificar a porta, não o lado.
**Outros pontos** (`CoCDOBActionNode`, vtable `0x6907d8`): raio de 1 a 3,5 m; os que vi de perto ficam a 147-194 u de altura no térreo. [hipótese] servem para examinar a cena, não para tocar; ficariam só com o botão A.
**Não medido**: porta bloqueada, gaveta, item para pegar e botão (nenhuma marca neles).
**Decisões do usuário**: alcance de 20 cm, com a regra da linha entre os marcadores nas portas de girar; terminar a 7b antes de começar a 7d.

## 2026-12-12 — Fase 7b: 4º teste no headset, posição das armas aprovada
**Usuário**: "ficou perfeito". O ajuste com F7 + grip esquerdo funcionou e gravou no ini; valor final da lightninggun `W252=-6.1,0.6,-18.4`, agora padrão no código e no ini. Passou pelas 8 armas, sem exceções do IK.
**Falta na 7b**: `Hand=L` (a decidir se ainda é desejado). Mãos seguindo a animação na recarga/troca: adiado pelo usuário, registrado em `09-roadmap.md` (pendências).

## 2026-12-12 — Fase 7b: modo canhoto `Hand=L` (testado no headset, funciona)
Pedido do usuário: teste rápido para medir a dificuldade.
**Como funciona**: o IK continua resolvendo o modelo destro, com os controles trocados e refletidos no plano do corpo; no fim, o tronco (ID 2) é refletido com **escala negativa** (`MirrorTorso`). Braços, dedos e arma vão juntos, e o jogo também vê o mundo refletido, então o tiro deve sair do cano visível. `SolveTorso` desfaz a reflexão antes de o IK ler matrizes.
**Desenho**: `H_DIP` troca o culling só nas malhas com determinante negativo (ganchos em `0x4729c0`, skinning, e `0x471750`, rígidas). Se um gancho falhar, fica destro.
**Entrada**: os destinos de `LTrig` e `RTrig` trocam; recarregar continua no X. No ajuste F7, quem move a arma é o grip direito.
**Verificado offline** (`armtest`, 20 mil poses): arma no controle esquerdo, cano na direção do `aim` (erro < 0,001 u / 0,05°), inclusive o rifle; `Hand=R` igual a antes. Não prova malha, luz, culling nem tiro.
**Teste no headset**: (1) malha do avesso nas mãos ou na arma?; (2) luz ou relevo estranho?; (3) braço ou arma some em algum ângulo?; (4) tiro acerta e o clarão sai do cano?; (5) rifle e lightninggun; (6) dedos da mão direita; (7) sombra.
**Log**: `Hand=L ... LIGADO`, `desenhos (refletidos/total) ...` a cada 2 s. Como ler:

| Sintoma | Leitura |
|---|---|
| Tudo certo | Dificuldade baixa; falta acabamento |
| Do avesso e `falha ao ler` > 0 | Device não deixa ler o estado: trocar o culling pelo cache da engine |
| Do avesso e `trocado` > 0 | A malha mistura ossos refletidos e não refletidos |
| Arma do avesso e `rigidos` = 0/N | Ela usa outro caminho de desenho (ver `fora dos ganchos`; candidatos `0x471ff0`, `0x472750`) |
| Some ao olhar para um lado | Volume de culling calculado sem a reflexão |
| Luz ou relevo invertidos | Shader: dificuldade alta; considerar a alternativa (arma presa ao osso 8) |

**1º teste no headset**: "tudo pareceu correto, menos as texturas; as armas pareciam lisas". **Log** (~2 min, 7 armas): mãos (4 malhas com skinning) e armas (rígidas, 1 a 5 malhas por arma comum) refletidas, culling sem falha de leitura.
**Análise (shaders desmontados)**: as armas não têm relevo; luz por vértice (`Movable_VertexLight_PN`) e reflexo (`Movable_Gloss_PN`) não dependem do sinal da matriz, logo o código **não explica** as armas lisas. Nas mãos, `Skinning_*` calcula a binormal como `n × t`: com a reflexão um eixo do relevo fica invertido (defeito real, sutil, não corrigido).
**Comparação ao vivo** (só com `Hand=L` no ini): F6 alterna refletido/normal sem reiniciar (os gatilhos não mudam); F9 grava `cocvr_olhoN_*.bmp`. O log conta as malhas da arma nos dois modos (`na escala dos bracos`).
**2º teste no headset (comparação F6/F9)**: as armas saem lisas **também no modo normal** (fotos 22 e 23, rifle; 24, espingarda; espelhadas: 1 a 21), e o número de desenhos por arma é igual nos dois modos (tommygun 960, espingarda 1200 a cada 2 s). **O espelhamento não é a causa.** [hipótese] As armas vêm do F11 no capítulo 1, que não tem armas, e as texturas delas não estão carregadas nessa fase; conferir numa fase que tenha a arma. Nenhuma arma foi fotografada nos dois modos.
**Conclusão sobre a dificuldade**: baixa; o espelhamento com escala negativa funciona. Falta: relevo das mãos (um eixo invertido) e conferir as armas com textura. Os dois itens foram **adiados pelo usuário** (2026-12-12) e estão nas pendências de `09-roadmap.md`.
**Voltar**: `Hand=R` no ini do jogo (ou `cocvr.asi.antes-canhoto` e `cocvr.ini.antes-canhoto`, na mesma pasta).

## 2026-12-12 — Fase 7d: interação pela mão implementada e instalada com o `Hand=L` (NÃO testada no jogo)
`src/cocvr/handuse.cpp`, `[HandUse]` no ini (ligada por padrão). Feita em paralelo ao `Hand=L`, usando `arms::GunHand()` e `arms::Adjusting()`.
**Caminho**: o grip da mão livre com alvo a até 20 cm guarda o alvo e injeta um toque da ação 4 (`input::PulseUse`). No `0x53dae0` seguinte (até 500 ms), o resultado de `0x53d700` é trocado pelo alvo guardado. O original roda antes, porque refaz as listas por setor.
**Regras do jogo mantidas**: a faixa do nó é recalculada com a distância do jogador (virtual `+0x04`, como em `0x53cd90`) e `0x53c450` decide ligado/intervalo. Só o cone do olhar fica de fora. Alvo recusado = nada acontece; nunca cai no alvo do olhar.
**Porta**: alcance pela linha entre os marcadores; usa o ponto do lado do jogador.
**Vibração**: nova ação OpenXR por mão (`vr::Haptic`): curta ao entrar no alcance, longa em porta trancada.
**Estrutura**: os hooks de `0x53d700` e `0x53dae0` passaram da sonda para `handuse.cpp`, que a avisa; a leitura de nós e portas foi para `gamenodes.h`.
**Verificado offline** (`tools/handtest`, 25 verificações com memória simulada; `armtest` também passou): lado da porta, recusas, trancada, mão da arma, menu, painel, pedido velho, nó removido. Não prova o comportamento no jogo.
**Limites**: pontos de examinar (dono `0x6907d8`) ficam no A (`ExamineNodes=1` libera); pontos de NPC não são reconhecidos, então a decisão "NPC só pelo olhar" ainda não é garantida [hipótese: o grip a 20 cm do ponto dele o aciona]. O filtro por setor do jogo não é aplicado: um alvo atrás de parede fina pode ser pego; a linha `Mao: usar` mostra os campos para avaliar.
**Roteiro do teste**: (1) porta livre: abrir e fechar com o grip, dos dois lados, e uma vez olhando para outro lado; (2) trancada: som/mensagem e vibração longa; (3) grip no ar: nada; (4) botão A como antes; (5) item, gaveta e botão; (6) com arma na mão: só a mão livre; (7) grip encostado num NPC e num ponto de dono `0x693300` (tipo desconhecido), para identificar o dono no log.
**Log**: `Mao: hook ... -> MH_OK` (2×), `Mao: grip ... ->`, `Mao: usar no ... faixa= pronto= tipo=`, `pedido expirou`, `VR: vibracao ... -> 0`.

## 2026-12-12 — Fase 7d: teste no headset, aprovada como funcional
**Usuário**: "deu certo"; dá a fase como funcional. Não testou (ou não notou) trancadas, gavetas e NPCs.
**Log** (com `Hand=L`, 3 portas de girar, as duas mãos): 7 grips em porta, 7 "usar" aceitos, 15 a 32 ms depois do grip; nenhum pedido expirado, nenhuma exceção. 5 moveram portas livres (abrir e fechar) e 2 foram numa porta trancada, que não se mexeu e pediu a vibração longa (`-> 0`). 2 grips a ≈ 64 cm: nada disparou. O setor do jogador foi sempre o da lista do alvo: nenhum caso de alvo atrás de parede.
**Falta confirmar**: som/mensagem e vibração longa da porta trancada (percepção do usuário), item, gaveta, botão, NPC e só a mão livre com arma empunhada.

## 2026-12-12 — Fase 7e: a porta segue a mão, 1ª versão (instalada com `HoldDoors=1`; teste na entrada seguinte)
Autorizada pelo usuário. `src/cocvr/doorhold.cpp`, `[HandUse] HoldDoors=0` por padrão.
**Desenho** (troca o plano de chamar `0x50d420` por fora da animação): o grip dispara o "usar" normal, que põe a porta em 2 (abrindo) ou 3 (fechando) com som, script e ruído. O `Update` da porta chama o passo `0x50d510` a cada quadro; com a mão segurando, as duas pontas da interpolação viram o ângulo da mão e o passo devolve "não terminou". Relógio, rotação e colisão continuam sendo os do jogo, dentro da animação dele.
**Ângulo**: direção raiz → mão no plano horizontal, acumulada desde que agarrou, limitada entre fechada e aberta e a ≈ 6° por quadro. O sentido do giro é medido na hora (porta posta fechada e a meio caminho, lê o marcador, desfaz), como o ensaio `0x50d690` do jogo.
**Soltar**: lado mais próximo. Mesmo sentido = recomeça a animação do ponto atual; sentido contrário = `0x50c9b0`/`0x50cb50` com (0, 0). Se o jogo recusar (NPC no caminho), segue no sentido original. Toque rápido (< 350 ms sem mexer) abre ou fecha inteira.
**Bloqueada**: o jogo desfaz o giro e põe estado 9/10; o mod devolve 2/3, a porta para e a mão continua presa até se afastar 25 cm do ponto. Empurrar contra o obstáculo só tenta de novo a cada 300 ms, porque cada bloqueio dispara avisos do jogo (`0x4fdec0`, `0x6189b0`).
**Verificado offline**: `tools/holdtest` (26 verificações, nos dois sentidos de giro), `handtest`, `armtest`. O passo falso imita o código lido; não prova o jogo.
**Limites**: a mão visível ainda não gruda na maçaneta (precisa de mudança em `arms.cpp`); voltar no meio dispara também o som e o script do outro sentido; o fim do movimento leva sempre o tempo inteiro da porta (1 s); voltar chama abrir/fechar de dentro do `Update` da porta (se houver exceção ou travamento logo após um `solta`, adiar para `doorhold::Update`); o jogo talvez desligue a colisão da porta com o jogador quando é ele quem a move (`0x50c8e0`) [hipótese].
**Roteiro**: (1) puxar e empurrar devagar, segurando; (2) espiar e soltar perto de fechada; (3) soltar depois da metade; (4) toque rápido; (5) ficar no caminho da porta; (6) andar segurando; (7) trancada; (8) abrir o menu segurando; (9) botão A.
**Log**: `Porta segue a mao: LIGADA`, `Porta: ... segurada/solta em N% (motivo) -> abre/fecha`, `bloqueada em`.

## 2026-12-12 — Fase 7e: 1º teste no headset (não aprovada) e correção (instalada, NÃO testada)
**Usuário**: ao segurar o grip, "está executando a animação que me afasta da porta"; às vezes "a porta parece ir sozinha".
**Log** (`build/backup/cocvr_7e_teste1.log`): todas as portas seguradas foram soltas por "mao longe", entre 0,2 e 0,8 s depois, nunca pelo grip; nenhum bloqueio, nenhuma exceção. Numa delas a câmera andou ≈ 130 u em 1 s.
**Causa**: o "usar" do jogador puxa o corpo para um ponto fixo enquanto a porta está em 2 ou 3, e trava o analógico (`docs/01`, "Porta movida pelo jogador"). Segurar prolonga isso. O corpo levava a mão junto: a porta girava por causa do puxão e, passados os 25 cm, soltava e terminava sozinha.
**Correção** (`doorhold.cpp`, `FreePlayer`): ao segurar, `+0x149` = 0 e `0x4fec70` se a trava já estava ligada (`+0x157` = 0); idem ao voltar no meio. O corpo físico da porta fica ligado, então ela deve parar no jogador em vez de atravessá-lo [hipótese]. O toque rápido devolve `+0x149` = 1, o `+0x150` original e a trava (`0x4febd0`), e mantém a animação da 7d; só conta como toque se o grip foi solto.
**Risco a observar**: jogador encostado na porta pode bloqueá-la já no início (`bloqueada em 0%`).
**Log novo**: `Porta: mao a N do ponto segurado: raio, altura, ao longo do giro`.
**Verificado offline**: `holdtest` (29 verificações, nos dois sentidos), `handtest`, `armtest`.

## 2026-12-12 — Fase 7e: 2º teste (funciona, preterida) e portas ao andar (instalado, NÃO testado)
**Usuário**: "deu certo, mas não gostei"; pediu grip perto da maçaneta ou andar sobre a porta.
**Log** (`build/backup/cocvr_7e_teste2.log`): 14 vezes segurada, até 1,7 s; 8 soltas pelo grip e 6 por "mao longe", quase todas com a mão ≈ 27 u mais perto da dobradiça (puxão em linha reta, que o arco da porta não acompanha). Nenhum bloqueio, nenhuma exceção: a porta parando no jogador não foi observada.
**Decisão**: `HoldDoors=0` (código mantido, desligado). Novo `WalkDoors` em `handuse.cpp`.
**WalkDoors**: pede o mesmo "usar" do grip quando o analógico passa de 60 % e ≥ 70 % do passo vai contra o painel, por 100 ms, a até `WalkCm` (60) do plano da porta. Só porta de girar, fechada (estado 0) e destrancada; porta falsa não, porque pode trocar de fase. Nunca fecha. Um pedido por empurrão: se o jogo recusar, só repete depois de soltar o analógico. Som e ruído para NPCs são os do jogo.
**Limite**: se a porta abre para o lado do jogador, a animação do jogo o puxa para o lado e trava o analógico por menos de 1 s, como no botão A.
**Roteiro**: (1) andar contra a porta, dos dois lados; (2) passar ao lado num corredor: não abre; (3) devagar: não abre; (4) trancada: nada, só pelo grip; (5) grip na maçaneta, rápido e segurando: abre inteira.
**Log**: `Andar: contra a porta ... a N do painel`, seguido de `Mao: usar no ...`; `Andar: porta ... nao (motivo)` quando está perto e não abre.
**Verificado offline**: `handtest` (20 verificações novas de andar), `holdtest`, `armtest`.

## 2026-12-12 — Pontos de examinar pelo grip (instalado, NÃO testado); portas ao andar funcionando no log
**Pedido**: interagir pelo toque com objetos do cenário, como a nota do púlpito no início.
**Achado** (`build/backup/cocvr_walk_teste1.log`): o ponto em (964,7 2117,3 157,6), dono `0x6907d8`, recebeu o grip 3 vezes, a 17,8-18,7 u, sem efeito (`ExamineNodes=0`), e o botão A 3 s depois, com efeito. Isso corrige a hipótese de que esses pontos não são para tocar. Pela posição e pelo relato, é a nota do púlpito. Ao lado há um ponto desligado de dono `0x69200c` [hipótese: pegar a nota depois de examinar].
**Mudança**: `ExamineNodes=1` por padrão, com alcance próprio `ExamineCm=30`. Porta ou item ao alcance tem prioridade sobre examinar.
**WalkDoors no mesmo log**: 6 de 6 pedidos por andar abriram a porta, a 36-50 u do painel; nenhuma exceção. Falta a opinião do usuário.
**Roteiro**: (1) grip na nota; (2) grip de novo, se ela puder ser pega; (3) outros objetos que respondem ao A (quadros, livros); (4) vibração curta perto deles; (5) portas como antes.
**Verificado offline**: `handtest` (3 verificações novas), `holdtest`, `armtest`.

## 2026-12-12 — Fase 7b: espingarda atirava para o olhar e clarão torto (corrigido, testado no headset, aprovado)
**Usuário**: na espingarda (arma 5 para ele, nó 48), direção do tiro e partícula de fogo erradas.
**Tiro (causa, estática)**: `0x4e9d60` calcula a direção do cano como as outras armas, mas espalha os chumbos em volta da direção do pedido (`+0x10`), que o jogador preenche com o olhar (`0x53e030`). No jogo plano as duas coincidem. Vale para `Hand=R` e `Hand=L`. A sonda não pegou porque registra a direção do cano, não a dos chumbos.
**Clarão (causa, estática)**: `0x4e75b0` usa `0x5645f0`, que converte a matriz do nó em quaternion supondo escala 1 e sem reflexão. Erro calculado no `armtest` (cano de teste): média de 81° com `Hand=L` e 17° com `Hand=R` em escala 0,75. Afeta **todas** as armas de fogo; por que só a espingarda foi notada é [hipótese] do tamanho do clarão.
**Correção** (`arms.cpp`): gancho em `0x4e9d60` troca a direção do pedido pela do cano durante a chamada; gancho em `0x5645f0` devolve a rotação normalizada e sem reflexão. Os dois só agem na arma empunhada pelo jogador; NPCs intactos.
**Verificado offline** (`armtest`): clarão e chumbos a menos de 0,05° do cano nos dois modos; pedido de NPC inalterado.
**Teste**: (1) mirar a espingarda longe do olhar: os furos caem onde o cano aponta?; (2) o clarão sai pela boca e para a frente?; (3) clarão das outras armas. **Log**: 2 linhas `hook ... -> MH_OK` novas (`WeaponBallisticsShotgun::Fire`, `HfeNode::GetWorldRotation`) e `espingarda, chumbos pelo cano ... diferenca N graus`.
**Resultado no headset** (02:00, `Hand=L`; log em `build/backup/cocvr_espingarda_teste.log`): usuário: "agora está perfeito". Ganchos `MH_OK`; 2 tiros de espingarda, com cano a 42,4° e 41,6° do olhar.
**Lightning gun sem efeito visual** (pergunta do usuário; 1 tiro no log): a arma tem efeitos, mas quem os carrega é um objeto da fase (`docs/01`, "Tiro e clarão"). Só `10_AIR_FILLED_TUNNELS_PT1/PT2` contêm o texto `lightninggun`. [Hipótese] a fase do teste não tem o objeto; o log não diz qual fase era. Falta testar a arma nos túneis.

## 2026-12-12 — Portas ao andar e pontos de examinar pelo grip: testados no headset, aprovados
**Usuário**: "funcionou tudo, já testei" (`WalkDoors` e `ExamineNodes`).
**Log** (`build/backup/cocvr_examinar_teste1.log`, `Hand=L`): 3 grips da mão esquerda em pontos de examinar (dono `0x6907d8`), a 22,6-29,3 u da mão, todos aceitos 15-16 ms depois (`tipo=-1`, setor do jogador = setor da lista); nenhuma exceção. Portas ao andar já tinham aberto 6 de 6 em `cocvr_walk_teste1.log`.
**Estado**: `WalkDoors=1`, `ExamineNodes=1`, `ExamineCm=30`, `HoldDoors=0` ficam como padrão. Continuam sem conferência: gaveta, botão, NPC e só a mão livre com arma empunhada.

## 2026-12-12 — Grill da lanterna e do escurecimento (fase 8 planejada, sem código)
Levantamento estático por agente (strings, scripts, shaders): o "torch" do jogo é a lanterna elétrica dos policiais (`NPC_TORCH`, fases 03/04), malha não localizada; a engine tem `CoCDOBLightCone` (objeto por fase) e o shader `Projector1`; mundo em lightmap, móveis com 1 luz direcional; a luz influencia a furtividade (`IlluminationModifier`). Fatos em `docs/01` ("Luz, lanterna e escuridão"); decisões em `docs/04` (rodada 6); fase 8 (8a/8b/8c) no `09-roadmap.md`. Próximo passo, quando autorizado: sonda 8a (profundidade legível via 9On12) e curva de escurecimento.

## 2026-12-12 — Cursor dos menus apontado pelo controle (instalado, NÃO testado no headset)
Autorizada pelo usuário. Antes: o analógico direito injetava deslocamento de mouse.
**RE** (REA, bytes conferidos no exe; detalhes em `docs/01`): o jogo guarda o cursor em pixels no dispositivo de mouse (`+0x240/+0x244`) e o limita ao viewport em `0x4016d0(int* x, int* y)`, chamado só por `0x4b30f0`, que depois grava o par no dispositivo e em `0x6c889c/a0` (`0x417cd0`) antes de rodar `0x417e90`. Gancho em `0x4016d0`: depois do original, troca `*x,*y` (e `0x6c8004/8`) pelo ponto do raio.
**Desenho**: `panelray.h` (geometria pura, cilindro e quad) + `vr::PanelPoint(mão, &u, &v, &pw, &ph)`. A thread XR publica o painel realmente desenhado no frame (cilindro: centro, raio, ângulo, proporção; quad idem) e o raio usa a pose `aim` da mão da arma (`Hand=L` = esquerda), caindo para a outra se aquela não acerta o painel. u,v × tamanho da imagem do painel (= backbuffer) = pixel do jogo, preso ao viewport. Suavização exponencial `PointSmooth` (60 %). Com raio válido, o analógico direito deixa de mover o cursor; sem raio (controle perdido, apontando para fora/vertical) ele volta a valer. Gatilho = clique, como antes. Só em modo menu (`!Gameplay()`).
**Ini**: `[Controls] PointCursor=1` (0 = comportamento antigo), `PointSmooth=60`. O ini instalado não tem as chaves (valem os padrões).
**Verificado offline**: `tools/pointtest` (13 verificações: cilindro centro, deslocamento da mão, sentido e simetria do giro, inclinação, ângulo exato, borda, raio vertical, painel recentrado, quad, sem painel); `armtest`, `handtest`, `holdtest` seguem passando. **Não prova**: que o cursor desenhado acompanha `0x6c8004/8`, o alinhamento no headset, a mão que clica.
**Roteiro**: (1) abrir pausa/inventário: o cursor vai para onde o controle aponta?; (2) mover o controle: sobe/desce e esquerda/direita no sentido certo, sem espelhar?; (3) clicar um item com o gatilho; (4) bordas do painel e da tela; (5) tremor da mão (ajustar `PointSmooth`); (6) com `Hand=L`; (7) analógico direito não mexe o cursor enquanto aponta; (8) menu principal e loading.
**Log**: `Controles: hook limite do cursor @0x4016d0 ... -> MH_OK`; `Cursor: raio do controle u= v= -> pixel x,y (imagem WxH, viewport ...)` (ao começar a apontar e a cada ≈10 s). Voltar: `build/backup/cocvr_cursor_antes.*` ou `PointCursor=0`.

## 2026-12-12 — Fase 8a implementada e instalada (NÃO testada no headset)
- **Escurecimento**: `gamma_ps.hlsl` ganhou a curva depois da rampa de gamma: `cor *= pow(saturate(lum / corte), expoente - 1)` (luminância, preserva matiz; acima do corte a imagem fica intacta). Só nos olhos (`CaptureEye`); o painel curvo não passa por ele. `[Light] Darken/DarkStrength(100)/DarkKnee(60)/DarkKey(123=F12)`; F12 liga/desliga (lido uma vez por frame em `OnPresent`, log "Luz: escurecimento ..."). Depende de `EyeGamma=1`.
- **Sonda da profundidade** (`lightprobe.cpp`, `[Light] DepthProbe=1`, só log, roda uma vez no primeiro `CaptureEye`): loga o depth e o backbuffer do jogo (formato, multisample), `CheckDeviceFormat` de INTZ/DF24/DF16/RAWZ/D24S8/D16/D32F_LOCKABLE e um teste funcional (desenha uma rampa de Z 0,25→0,75 num INTZ, amostra num pixel shader e lê de volta; veredito "LEGÍVEL" ou não). `H_CreateDevice` passou a logar `AutoDepthStencil`/formato/multisample. Procure `Luz/sonda` no log.
- Falta o teste do usuário: ver a curva (ajustar força/corte no ini) e ler o veredito da sonda. Se a rampa não for legível, investigar o `Projector1`; se for, 8b ainda precisa fazer o jogo criar o depth como INTZ (o depth do jogo em si não é legível).

## 2026-12-12 — Cursor pelo controle: testado no headset, aprovado
**Usuário**: "testei no headset, o cursor funcionou". **Log** (`build/backup/cocvr_cursor_teste1.log`): gancho `MH_OK`; pixels coerentes com a imagem 1920x1080 e viewport 0,0 1920x1080; nenhuma exceção. Não registrado: bordas, tremor (`PointSmooth`), `Hand=L`, menu principal.

## 2026-12-12 — Fase 8a testada no headset e aprovada
- **Sonda**: INTZ, DF24, DF16, D24S8, D16 existem como textura de profundidade (RAWZ e D32F_LOCKABLE não). Teste funcional: rampa de Z lida corretamente num INTZ (cinza 75/130/184 contra 70/128/186). **Profundidade legível no D3D9 sobre 9On12.** O depth do jogo é D24S8 1920x1080 com MSAA 4x (`AutoDepthStencil=1`, fmt 75), e MSAA não é legível em shader.
- **MSAA**: `[Light] ForceNoMSAA=1` (em `H_CreateDevice`) cria o device sem MSAA. Abriu sem problemas; serrilhado um pouco maior, aceitável. Fica ligado por padrão. Para a 8b, falta o jogo criar o depth como INTZ.
- **Curva**: primeiro teste (corte 60, força 100) ficou pouco escuro e cinzento com luz acesa (escurecia meios-tons). Novo padrão: corte 40, força 150; sombras mais fundas e o iluminado intacto. F12 compara.
- `DepthProbe` fica 0 no ini do jogo (já respondeu), padrão 1 no código só para reinvestigar se preciso.


## 2026-12-12 — Fase 8b implementada e instalada (NÃO testada no headset)
Autorizada pelo usuário ("vamos iniciar 8b"); 8c continua sem autorização. Backup da versão anterior: `build/backup/cocvr_lanterna_antes.*`.
- **Passo 1, depth INTZ** (`[Light] DepthINTZ=1`, exige `ForceNoMSAA=1`): depois do `CreateDevice`, `vr::CreateGameDepth` cria uma textura INTZ do tamanho do backbuffer e a liga com `SetDepthStencilSurface`; o jogo passa a desenhar nela (o depth automático dele sai de uso). Hook em `Reset` (método real, via device descartável) solta e refaz o INTZ; o log mostra "Reset do device chamado" se o jogo chegar a chamar (os alvos dos olhos do `vr.cpp` nunca tratavam Reset, então é de esperar que não). O clear do 2º olho em `H_DevPresent` ganhou INTZ na lista de formatos com stencil. **Não verificado**: se algo do jogo depende de stencil/profundidade de um jeito que o INTZ muda (sombras, decalques, água); se a profundidade ainda é a da cena do olho quando `CaptureEye` roda (pós-efeitos, HUD, braços).
- **Passo 2, feixe** no passe de gamma (`gamma_ps.hlsl`, ps_2_0, 55 instruções; `gamma_ps.h` regenerado): lê o INTZ no sampler 2, calcula o z linear por `P32 / (d + P22)` (`_33`/`_43` da projeção lida em `cam+0x110`, logado como "Luz: projecao ... near ... far"), reconstrói o ponto pelo raio do canto do quad (tan simétrica do frame) e aplica cone (smoothstep entre `cos` interno e externo) e queda `(1 - dist/alcance)²`. Mistura: `lerp(escurecido, max(cena·ganho·cor + piso, escurecido), feixe)`, céu (d≈1) sem luz. Sem normais: sem sombreado por ângulo de superfície.
- **Passo 3, lógica**: `LampFrame`/`LampEyes` em `cocvr.cpp`. Clique do analógico direito (`[Light] LanternButton=RStick`) alterna; mão = a oposta da arma (`Hand=L` → direita); some com arma de duas maos (qualquer uma fora de IDs 50/51/56/69; `arms::TwoHanded`) e o clique é ignorado, voltando acesa depois. Cliques fora do gameplay são descartados (`LampSync`). Vibração curta ao ligar/desligar. Geometria (mão → espaço do olho, usando a amostra dos olhos do frame, não `g_cur`) em `lightmath.h`, testada offline em `tools/lighttest` (19 verificações; armtest/handtest/holdtest/pointtest seguem passando). Cone: **meio-ângulos** 20°/35° (interpretação do "20°/35°" da decisão; ajustar no ini).
- **Diagnóstico**: F11 (`DepthViewKey`) mostra a profundidade lida em cinza (preto perto, branco ≥ 20 m), nos dois olhos.
- **Roteiro**: (1) só abrir o jogo: imagem igual à de antes? sombras/água/decalques normais? log "Luz: depth do jogo agora e INTZ"; (2) F11: o cinza acompanha a cena (perto escuro, longe claro) nos dois olhos, sem tremer? Se vier tudo preto/branco ou do quadro anterior, a profundidade não sobrevive até o `CaptureEye`; (3) clique do analógico direito sem arma: o feixe sai da mão e acompanha o controle, sem nadar entre os olhos; (4) revólver/faca: acende; espingarda/rifle/tommy: apaga e o clique não faz nada; (5) menus/inventário: nada muda. Ajustes no ini `[Light]`: `ConeInDeg/ConeOutDeg/RangeM/OffsetCm`, `BeamR/G/B`, `BeamGain`, `BeamFloor`. Voltar: `DepthINTZ=0` e `Lantern=0`, ou `build/backup/cocvr_lanterna_antes.*`.

## 2026-12-12 — Fase 8b testada no headset e aprovada
**Usuário**: "testei no headset, funcionou tudo perfeito". Cobre o roteiro inteiro (depth INTZ sem mudança visível, vista F11, feixe seguindo o controle, apagar com arma de duas mãos, menus intactos). Sem log analisado nem ajustes de ini pedidos: valores padrão ficam (cone 20°/35°, 10 m, `BeamGain=200`, `BeamFloor=8`). 8c (modelo na mão) segue sem autorização.

## 2026-12-12 — Fase 8c implementada e instalada (NÃO testada no headset)
Autorizada pelo usuário ("inicie 8c"). Backup da versão anterior: `build/backup/cocvr_8b_antes.asi/.ini`. A 8b continua sem commit (aprovada, ainda no working tree junto com isto).
- **Escolha**: a malha de `NPC_TORCH` nunca foi localizada (RE pesada, resultado incerto), então foi direto a reserva da decisão: **modelo desenhado pelo mod**. Se um dia a malha aparecer, troca-se só `DrawLampModel`.
- **Modelo** (`DrawLampModel` em `vr.cpp`): cilindro de 16 lados, corpo (raio 1,6 cm, de −7,5 cm a +1 cm da palma), degrau e cabeça que se abre até 3 cm de raio, terminando na **lente na origem do feixe** (`OffsetCm`, 6 cm), com tampa clara no centro. Cores por vértice (cinza metálico, mais claro em cima), sem textura, sem iluminação.
- **Onde desenha**: dentro de `GammaPass`, depois do quad de gamma e de soltar o INTZ do sampler 2, no alvo do olho, com `ZENABLE` e `ZWRITE` desligado contra o próprio INTZ do jogo (mesmo tamanho do alvo). Efeitos: braço/cenário escondem a lanterna; o escurecimento (curva) não a atinge, então ela fica visível no escuro. Projeção simétrica do frame com `p22/p32` (a mesma que o shader do feixe usa para ler o z). Só desenha com o feixe aceso (some com arma de duas mãos) e só no caminho com gamma.
- **Geometria**: `lightmath::HandFrame` (eixos x/y da mão no espaço do olho; o eixo da lanterna é o `dir` do feixe), +2 verificações no `lighttest` (todos os testes passam).
- **Ini**: `[Light] LampModel=1` (0 desliga).
- **Roteiro**: (1) acender sem arma: aparece um cilindro na mão livre, com a lente alinhada com o começo do feixe, nos dois olhos sem desalinhar; (2) o braço/mão do jogo cobre o corpo e a cabeça aparece à frente do punho? (3) cenário na frente da lanterna a esconde (encostar a mão numa parede); (4) tamanho/posição: corpo muito longo/curto, cabeça enterrada na mão? (diga o que ajustar); (5) menus e arma de duas mãos: nada aparece. Log: "Luz: modelo da lanterna desenhado". Voltar: `LampModel=0` ou o backup.
- **Não resolvido**: a mão livre fica na pose do jogo (aberta/grip), não fechada em volta do corpo.

## 2026-12-12 — Fase 8c, teste 1: lanterna ficou dentro do braço/mão e sempre atrás do personagem
Hipótese: o braço do jogo não está no depth que lemos (outra passada ou outro near/far), então o teste de profundidade perde sempre. Correção: `[Light] LampDepth=0` (novo padrão) desenha o modelo por cima de tudo; `1` volta ao teste de profundidade. Efeito colateral: a lanterna aparece através de paredes se a mão estiver atrás delas. Não testado.

## 2026-12-12 — Fase 8c: sonda da arma 16 (`torch`) — implementada, NÃO testada
A tabela `CoCWeapons` lista `#16 'torch'`. A tecla F11 da sonda (`[ArmProbe] GiveWeaponsKey`) agora também dá `torch` (`kPlayerWeapons` + "torch") e loga o registro cru (0xac bytes) de `torch`, `fists` e `knife` ("Armas:   registro"). Depois de F11, selecionar a lanterna pelo inventário/rodinha: o despejo "mudou arma/visibilidade" da sonda mostra a árvore de nós e a mão. Se o jogo travar ao equipar, anotar. `DepthViewKey` agora 0 (F11 não abre mais a vista de profundidade).

## 2026-12-12 — Fase 8c: sonda da arma 16 testada — a `torch` NÃO serve ao jogador
`AddWeapon('torch')` devolve DADA, mas o usuário não conseguiu equipar nem viu lanterna alguma. O registro cru (log) explica: comparado com `knife`/`fists`, o da `torch` tem **zeros** onde as armas do jogador têm ponteiro (+0x14: `knife` 0x22b06be4, `fists` 0x22b06c34; `torch` 0), velocidades/alcances (+0x18/+0x1c/+0x20) e dados de combate, e a animação é `noanim`. É um registro de NPC (os policiais), sem modelo nem animação de mão para o jogador. Descartada; a lanterna visível segue por modelo do mod (cilindro) ou modelo externo (OBJ/GLB) fornecido pelo usuário.

## 2026-12-12 — Fase 8c: modelo externo `torch.obj` (instalado, NÃO testado)
Usuário forneceu `torch.obj` (raiz do repositório; 192 vértices, 172 faces, grupos Corpo_Lanterna/Refletor_Interno/Lente_Vidro/Botao, sem normais/UV/materiais; eixo Y de 0 a 1,5, lente em y = 1,42, raio máx. 0,21). `vr.cpp` o carrega de `Engine\scripts\torch.obj` (ao lado do ini) na primeira vez, triangula, dá cor por grupo e sombreamento plano fixo; sem o arquivo volta ao cilindro. Escala: `[Light] LampLenCm=16` (comprimento total); a lente fica na origem do feixe (`OffsetCm`). Desenho continua por cima de tudo (`LampDepth=0`). Log: "Luz: lanterna ... triangulos".

## 2026-12-12 — Fase 8c, teste do `torch.obj`: ordem e cores
Usuário: modelo aparece, tamanho bom, mas estava sempre na frente do braço (devia ficar atrás dele) e as cores deviam ser mais escuras. Ajuste: `LampDepth=1` volta a ser o padrão (a leitura anterior, "dentro do braço", era a palma dentro da malha do braço, não falha do depth); `OffsetCm` 6 → 9 (lente e feixe avançam 3 cm para a cabeça sair do punho); cores ~35% mais escuras. Não testado.

## 2026-12-12 — Fase 8c: dedos segurando a lanterna (instalado, NÃO testado)
Usuário: "deu quase certo, só falta a animação dos dedos". `arms::SetHold(ctl)` (chamado em `LampFrame` com a mão da lanterna enquanto o feixe está aceso e `LampModel=1`) faz `SolveFingers` ignorar grip/gatilho nessa mão e usar a pose do próprio jogo (`kOpen`→`kFist`) fixa: polegar 55%, demais dedos 88% (aberto → punho). Sem ini; ajustar os dois números em `arms.cpp` se o punho ficar apertado/frouxo. Ao apagar a lanterna volta ao grip/gatilho. O grip da mão continua interagindo (só o visual muda). `armtest` passa.

## 2026-12-12 — Atalho de print (instalado, NÃO testado)
`[VR] ShotKey=120` (F9, 0 desliga): grava o olho esquerdo (imagem do headset, com gamma, escurecimento e lanterna) em `Engine\scripts\prints\print_AAAAMMDD_HHMMSS.png` (PNG sem compressão, ~6 MB) e vibra o controle esquerdo de leve; log "Print: gravado". Só em quadros estéreo (gameplay). O F9 antigo, que gravava pares de BMP, foi retirado; o dump automático do 300º quadro continua.

## 2026-12-12 — Fase 8c: prints do teste dos dedos
Prints (`prints/print_20261212_1218*.png`): dedos fechados e braço cobrindo a lanterna (ok); mas a lanterna aparece **acima** do punho, só o topo da cabeça visível. Log: feixe aceso, mão direita, aim inclinado ~36° para cima (dir y 0,59). Ajuste: `[Light] LampUpMm=-30` desloca só o modelo (não o feixe) 3 cm para baixo no eixo "cima" da mão. Não testado.

## 2026-12-12 — Fase 8c: prints do teste com `LampUpMm=-30`
Feixe ok (ilumina onde a mão aponta). Com −30 mm a lanterna sumiu: inteira dentro do punho, coberta pelo braço do jogo (antes, com 0, ficava alta demais). Novo ponto: `LampUpMm=-12` e `LampFwdMm=40` (modelo 4 cm para a frente, só o modelo; o feixe fica na mesma). Não testado.

## 2026-12-12 — Fase 8c: feixe 90° fora da mão; lanterna invisível
Prints 122134/122143: feixe iluminando bem, mas o modelo não aparecia e o usuário viu o feixe ~90° fora da mão. Causa: o furo do punho fechado é o eixo mindinho→indicador (`hup`), mas a mão era orientada com os **dedos** (`hfwd`) na direção apontada, e o modelo/feixe saem ao longo dela → a lanterna ficava atravessada ao punho e escondida pelo braço (depth). Correção em `SolveArm`: com a lanterna (`SetHold`) a mão da lanterna mapeia `hup` → direção apontada (`df`) e `hfwd` → "cima" do controle (`du`); a mão (arma) não muda. Deslocamentos do modelo voltaram a 0 (`LampUpMm`/`LampFwdMm`, ajustáveis). Risco: o pulso pode ficar torcido em algumas posições; se for estranho, ajustar o `tf` (dedos) no `SolveArm`. Não testado.

## 2026-12-12 — Fase 8c: print 122538 — lanterna visível e alinhada, mas a mão girada para o lado
Print: modelo aparece, lente e feixe saem do lado do polegar (certo), dedos voltados para o lado (direita da tela), antebraço vindo de baixo: punho "dobrado" no plano horizontal. Os dedos seguiam o "cima" do controle, que varia com o giro do controle. Novo padrão `[Light] LampHandMode=1`: dedos para o **cima do mundo** (perpendicular ao feixe), independente do giro do controle. Os outros modos (0 cima do controle, 2 baixo do mundo, 3 baixo do controle) existem para testar sem recompilar. Instalado, não testado.

## 2026-12-12 — Fase 8c: print 122813 — a mão estava espelhada; nova inclinação do punho
Usuário segura o controle com polegar para cima e indicador para a frente (furo do punho vertical, dedos para a frente) e quer o punho "levemente inclinado para a frente" para a lanterna mirar para a frente. Diagnóstico: a troca de eixos anterior (`tf = du`, `tu = df`) era uma reflexão, não uma rotação (a terceira linha de `Bw` é recalculada), então o polegar ficava do lado errado e os dedos para o lado. Agora, `SolveArm` aplica uma **rotação** de `[Light] LampHandTilt` graus (padrão 75) em volta do eixo lateral: `tf = df·cos − du·sin`, `tu = du·cos + df·sin`. 0° = mão como o controle (furo vertical); 90° = furo na direção do feixe, dedos para baixo. O modelo/feixe seguem a direção apontada, então ficam a 90−β = 15° do furo. `LampHandMode` removido. Instalado, não testado.

## 2026-12-12 — Fase 8c: print 123102 — grip quase certo; lanterna ainda quase invisível
Grip quase certo, mas deve ser mais sutil → `LampHandTilt` 75 → 50. Lanterna: só uma sombra perto do punho; causa provável: o eixo passa pelo centro da palma, parte do corpo fica dentro da malha da mão e o depth a esconde (e a cabeça aponta para longe da câmera, vista de trás). Correção: `[Light] LampBiasCm=3` aproxima cada vértice do olho ao longo do raio (só o z muda, a posição na tela não), para a parte enterrada aparecer sobre a mão sem atravessar o braço inteiro. Instalado, não testado. Se ainda sumir: aumentar o viés (5–8) ou `LampDepth=0` para ver onde ela está.

## 2026-12-12 — Fase 8c: lanterna desenhada na passada da cena (opção 1) — instalado, NÃO testado
Pedido do usuário ("renderizar a lanterna como objeto dentro do jogo"). Antes ela era desenhada depois da cena e do gamma contra o INTZ (outra "camada", sem garantia de ordem com a mão). Agora: `H_DIP` (já hookado para o espelhamento) chama `arms::OwnDraw()` (malha na escala dos braços, calculado em `MirroredDraw`) e, no **primeiro** desenho dos braços de cada passada de olho com a lanterna acesa, `vr::DrawLampInPass` desenha o `torch.obj` com o mesmo alvo/depth/viewport da mão, `ZWRITE` ligado, e restaura o estado por `StateBlock` (D3DSBT_ALL). Depth de opacos independe da ordem, e se o jogo limpa o depth antes dos braços (truque de "camada da arma"), a lanterna cai na mesma camada. Sem desenho de braços detectado, cai no caminho antigo (pós-cena, log "DEPOIS da cena, fallback"). `[Light] LampInPass=1` (0 = só o caminho antigo); `LampBiasCm` padrão 1. Efeito: o escurecimento do gamma agora também a atinge. Requer `Hand=L` (ganchos de desenho). Log: "lanterna desenhada NA PASSADA da cena". Também: F9 loga onde palma/lente/traseira caem na tela ("Print: lanterna na tela").

## 2026-12-12 — Fase 8c: lanterna na passada aprovada ("ficou bem bom"); feixe cinza chapado
Log: "lanterna desenhada NA PASSADA da cena" (caminho novo ativo). Posição da lanterna: falta alinhar (usuário ainda não disse em que direção). Feixe "extremamente cinza": o piso `BeamFloor=8%` somava luz uniforme em pixels quase pretos, apagando a textura. Mudança no shader (`gamma_ps.hlsl`, ps_2_0, 56 instruções aritméticas): `lit = tint · (o · lift · ganho + piso)` com `lift = pow(max(lum, 0.01), −BeamLift)`: as sombras sobem mais, mantendo matiz e contraste de textura. Novos padrões: `BeamLift=50` (0 = comportamento antigo), `BeamGain=130` (era 200), `BeamFloor=2` (era 8). Instalado, não testado.

## 2026-12-12 — Fase 8c: lanterna afastada da palma
Usuário: "ela precisa se afastar um pouco mais da palma, em direção ao centro do grip". `[Light] LampPalmMm=25` desloca só o modelo ao longo da normal da palma (eixo lateral do controle: −x com a mão direita, +x com a esquerda). Ajuste fino: aumentar/diminuir; negativo aproxima da palma. Instalado, não testado.

## 2026-12-12 — Fase 8c: grip resolvido; feixe ainda cinza (print 124359)
Grip aprovado. Print num porão: a cena ali já é cinza (prateleiras de cor chapada), então o feixe só tinha a tinta quase neutra como fonte de cor. Padrões novos: `BeamG=78`, `BeamB=48` (tinta âmbar: 100/78/48), `BeamGain=170`, `BeamLift=65`. Só ini/defaults, sem mudança de shader. Se ainda parecer cinza: tinta mais forte (`BeamB` 35) ou ganho 220; ou, se o cinza é a própria textura do jogo, nada no feixe resolve (precisaria de um passe de cor próprio). Instalado, não testado.

## 2026-12-12 — Fase 8c: feixe com cor, mas forte demais
Com a tinta âmbar o feixe ganhou cor, mas ficou claro demais. `BeamGain` 170 → 115, `BeamLift` 65 → 40 (tinta mantida). Referência: 130/50 com tinta neutra era "cinza"; 170/65 com âmbar, "claro demais". Instalado, não testado.

## 2026-12-12 — Fase 8c: feixe ainda forte e cinzento → menos ganho + saturação
`BeamGain` 115 → 75, `BeamLift` 40 → 25, `BeamFloor` 1, novo `BeamSat=180` (reforço de saturação da cena dentro do feixe; shader 57 instruções aritméticas). Instalado, não testado. Usuário perguntou se um mod de shader ajudaria (pendente: qual mod).

## 2026-12-12 — Fase 8c: feixe "melhorou bastante", mas vermelho demais
Tinta 100/78/48 (âmbar) + saturação 180 empurravam para o vermelho. Agora 100/93/52 (amarelo) e `BeamSat=140`. Instalado, não testado.

## 2026-12-12 — Fase 8c testada no headset e aprovada
**Usuário**: "aprovado" (modelo na mão, grip, feixe amarelado e mais fraco). Valores finais no ini: `LampHandTilt=50`, `LampPalmMm=25`, `LampInPass=1`, `LampBiasCm=1`, `LampLenCm=16`, `OffsetCm=9`; feixe `BeamR/G/B=100/93/52`, `BeamGain=75`, `BeamLift=25`, `BeamFloor=1`, `BeamSat=140`. Fase 8 concluída.

## 2026-12-12 — Altura dos olhos ajustável (PgUp/PgDn)
Pedido do usuário. `AdjustHeight` em `cocvr.cpp`: PgUp/PgDn somam/subtraem 1 cm à altura dos olhos (e de mãos/braços, que partem do mesmo `eyePos`), limite ±60 cm; segurando, repete a 10 cm/s depois de 300 ms; ao soltar grava `[VR] EyeOffsetCm` no ini. Não zera ao recentrar. Compilado; teste no headset por conta do usuário.

## 2026-12-12 — Fase 8d planejada: luz da lanterna sobre a cor da textura (sem código)
Conversa de planejamento com o usuário (o feixe aprovado é "aceitável, mas pode melhorar bastante"). Incômodos: luz chapada, sem volume, e falta de sombra. Mapa das opções: (A) normal da profundidade, (B) padrão do spot, (C) luz rebatida, (D) sombras em tela, (E) facho no ar, (F) especular, (G) luz pela cor da textura com shader próprio, (H) mapa de sombras. Escolha: **G, variante G1** (repetir os desenhos do cenário com o vs do jogo e um ps nosso que grava a cor da textura; o passe de gamma ilumina essa cor), para preservar as texturas; normal da profundidade; luz somada à imagem escurecida; cone/alcance/cor iguais ao aprovado. Fora: D, E, F (sombras depois, por mapa de sombras); B e C ficam para outra rodada. Fato conferido: o adaptador aceita ps_3_0 (`PixelShaderVersion=0xffff0300` no log da sonda da 8a). Decisões completas em `04-decisoes.md`, rodada 7; etapas 8d-1 (sonda + buffer + F6) e 8d-2 (luz + F8) no roadmap. Nenhuma das duas autorizada ainda.

## 2026-12-12 — Fase 8d-1 implementada e instalada (NÃO testada)
Autorizada ("pode iniciar 8d-1"). Backup: `build/backup/cocvr_8d1_antes.*`.
- `albedo.cpp`: em cada passada de olho, desenho com ps `BackgroundDiffuse*` (nome do `.psh` no bytecode), alvo = backbuffer, depth = INTZ, sem mistura → repetido com o vs do jogo + ps nosso ps_2_0 (`albedo_ps.hlsl`: base ou base×detalhe×2, alfa t0.a·v0.a) numa A8R8G8B8 e num **INTZ próprio** (Z forçado: liga, escreve, `LESSEQUAL`). Estado devolvido por Get/Set. Limpa no 1º desenho da passada e quando o jogo limpa o depth (hook `Clear`).
- Oclusão: pixel com cenário visível = depth do buffer igual ao final do jogo (`AlbedoEpsPpm`); resto = caminho antigo.
- Vista **F5** (F6 = espelhamento dos braços, F8 = recentrar): ps à parte (`albedo_view_ps.hlsl`); textura onde vale, azul escuro no resto.
- Sonda (log `Albedo/sonda`): ~10 s após entrar e a cada F5; grupos vs/ps/estado, texturas, vértices, stencil, limpezas. `Albedo: por passada` a cada 5 s (só CPU; fps pelas linhas `--- 1s`).
- Ini `[Light]`: `Albedo`, `AlbedoShaders=15`, `AlbedoViewKey=116`, `AlbedoProbe`, `AlbedoEpsPpm=1`.
- Não verificado: reflexo da água no backbuffer; depth bit a bit igual; custo na GPU; se o jogo usa F5. Tudo azul → ver `alvo/depth/zw/zf` dos grupos `BackgroundDiffuse*` na sonda antes de mexer no eps. Decalques com viés devem sair azuis.
- Roteiro: (1) 15 s parado: imagem igual, 60 fps? (2) F5: paredes/chão com textura sem luz fixa, personagens/móveis/braços azuis? jogo reage ao F5? (3) virar a cabeça: olhos iguais, sem atraso; (4) contorno de porta/NPC acompanha; (5) F5 desliga. Enviar `cocvr.log`. Voltar: `Albedo=0` ou backup.

## 2026-12-12 — Fase 8d-1 testada no headset e aprovada
Usuário: "funcionou tudo certinho" (roteiro inteiro). Log: `build/backup/cocvr_8d1_teste1.log`.
- Os 4 `BackgroundDiffuse*` reconhecidos pelo nome; buffer 1920x1080 criado. Por passada: ~640 desenhos, ~190 repetidos; CPU das repetições ≈ 0,4 ms/quadro. Gameplay a 59–61 Present/s (quedas só em carregamento).
- Sonda: cenário todo no backbuffer + INTZ, `zf=4` (LESSEQUAL), cull 2, neblina ligada; stencil nunca usado; nenhuma limpeza do depth no meio da passada; ~290 outros desenhos escrevem Z. Cutouts em duas passadas: `atest=1 zw=0` (repetidos, Z forçado) e depois `blend=1 zw=1` (não repetidos). Vs: `Static_Lightmapped` (com detalhe) e `_2tc`.
- 8d-2 continua sem autorização.

## 2026-12-12 — Fase 8d-2 implementada e instalada (NÃO testada)
Autorizada ("pode começar 8d-2"). Backup: `build/backup/cocvr_8d2_antes.*` (asi, ini, log).
- `light.hlsl` → `light_vs.h` (vs_3_0 de passagem) + `light_ps.h` (ps_3_0, 174 instruções: 22 textura, 152 aritméticas). Usado só com a lanterna acesa, `BeamModel=1` e o buffer da 8d-1 gravado na passada; nos outros casos (lanterna apagada, `BeamModel=0`, vista F5/F11, falha ao criar os shaders) o passe continua com `gamma_ps` sem mudança.
- Pixel de cenário visível (mesma regra da vista F5): `escurecido + cor da textura × cone × queda² × N·L × BeamR/G/B × BeamLight`. Normal pela profundidade do **buffer** (só cenário, sem contorno de personagem): vizinhos a `NormalPx` pixels, em cada eixo a diferença menor, virada para o olho. Demais pixels: fórmula do feixe aprovado, copiada. uv por `floor(VPOS) + 0,5` (independe do meio-pixel do quad e da convenção do VPOS no 9On12).
- `albedo::Consume` passa a entregar cor/depth/`has` sempre, não só com a vista F5.
- Ini `[Light]` (acrescentado também ao ini instalado): `BeamModel=1`, `BeamModelKey=115` (**F4**; F8 é o recentrar), `BeamLight=25`, `NormalPx=1`. Log: "Luz: shaders da luz nova criados", "Luz: luz nova (8d-2) no olho", "Luz: BeamModel=".
- Calibração de `BeamLight` (centro do feixe, N·L = 1, mesma queda; escurecimento 150/40; textura ≈ 0,45; canal vermelho): o termo novo não depende da cena, 0,45 × 0,25 = 0,11. Cena `o`=0,30: escurecido 0,195 + 0,11 ≈ 0,31 (feixe antigo 0,314). Cena `o`=0,05: 0,002 + 0,11 ≈ 0,11 (antigo 0,089). Igual nos meios-tons, um pouco mais forte nas sombras. A rampa de gamma não é aplicada à cor da textura; `BeamLight` absorve a diferença.
- Conferido offline (simulação descartável em Python, depth de 24 bits, near/far escolhidos por mim, não os do jogo): parede de frente, chão e parede lateral dão a normal certa (0,0,1), (0,1,0), (−1,0,0). Prova o sinal e a orientação, não a precisão na faixa real do jogo.
- Não verificado: aceitação de vs_3_0/ps_3_0 pelo 9On12; normal serrilhada/facetada em distância; custo na GPU; se o jogo usa F4.
- Roteiro: (1) acender a lanterna: log "luz nova (8d-2) no olho" 2×; 60 fps? (2) parede em ângulo raso e quina: a luz varia com o ângulo, textura nítida? (3) **F4** alterna antigo ↔ novo (log `BeamModel=`); o jogo reage ao F4? (4) personagem/móvel/braço dentro do feixe: continuam com o feixe antigo (sem buraco nem borda estranha)? (5) os dois olhos iguais; (6) F5 continua funcionando; (7) alternar F4 ou acender/apagar não desloca nem faz tremer a imagem fora do feixe; (8) esperado: decalques/cartazes com mistura (fora do buffer) perdem força dentro do feixe, porque a luz usa a cor da parede embaixo. Brilho: `BeamLight` (mais = mais forte). Normal ruim: `NormalPx=2`. Voltar: `BeamModel=0` ou backup.

## 2026-12-12 — Fase 8d-2, teste 1: luz "maravilhosa", fraca; objetos fora do buffer fortes demais
Log `build/backup/cocvr_8d2_teste1.log`: shaders vs_3_0/ps_3_0 aceitos ("luz nova criados", nos dois olhos), F4 alterna, 60 Present/s. Usuário: a iluminação "está maravilhosa", "podia ser mais forte"; os itens que ficam azuis na vista F5 (personagens, móveis, portas, braços: caminho do feixe antigo) ficam muito mais intensos; confirmado que os decalques perdem força no feixe. Causa provável: no cenário a luz é multiplicada por N·L (piso e paredes de lado ≈ 0,3–0,5) e por uma textura mais escura que a suposta; o feixe antigo não tem nenhum dos dois.
- `BeamLight` 25 → 40. Novo `[Light] BeamObj=50`: força do feixe antigo nos pixels fora do buffer, só com `BeamModel=1` (`gamma_ps` e `BeamModel=0` não mudam).
- **F4 relê** `BeamLight`, `BeamObj` e `NormalPx` do ini (log "relido do ini"): editar o ini e apertar F4 duas vezes, sem reiniciar.
- Correção completa (não autorizada, muda a rodada 7 "só o cenário estático"): pôr personagens/móveis no buffer com a mesma luz e normal; exige identificar os shaders deles (a sonda da 8d-1 já lista os ~290 outros desenhos que escrevem Z).
- Instalado, não testado.

## 2026-12-12 — Fase 8d-2 testada no headset e aprovada
Usuário: "ficou perfeito". Log `build/backup/cocvr_8d2_teste2.log`: valores relidos pelo F4 `BeamLight=40`, `BeamObj=50`, `NormalPx=1` (os padrões); 59–61 Present/s no gameplay. Fase 8d concluída. Pendente, não autorizado: pôr personagens/móveis no buffer com a mesma luz; sombras por mapa de sombras (rodada 7).

## 2026-12-12 — Fase 8e planejada: sombras da lanterna e NPCs no buffer (sem código)
Pedido: seguir para as sombras; NPCs claros demais. Escolhas do usuário: projetam sombra cenário + NPCs + móveis (braços e lanterna não); NPCs e móveis entram no buffer de cor; borda suave. Conferido offline com `fxc /dumpbin`: todos os vs de personagem e móvel usam `matFinal` em c0–c3, e o jogo já tem `Skinning_*_Shadow.vso` (só posição); `Skinning_0.pso` tem a cor em s0 e as normais em t1. Na sonda da 8d-1, os ~240 desenhos `vs=ShaderDefines` vêm do nome do include, e `Classify` precisa pegar o `.vsh` certo. Decisões em `04-decisoes.md`, rodada 8; etapas 8e-1/2/3 no roadmap. Nenhuma autorizada.


## 2026-12-12 — Fase 8e-1 implementada e instalada (NÃO testada)
Autorizada ("pode começar 8e-1"). Só log; a imagem não muda. Backup: `build/backup/cocvr_8e1_antes.*` (asi, ini, log).
- Nome real dos shaders: na inicialização, `albedo.cpp` lê os 119 `.vso/.pso` de `Resources\PC\SHADERS` e casa o bytecode do `CreateVertexShader/PixelShader` pelo hash. Conferido: os arquivos são bytecode puro (`01 01 fe ff` … `ff ff 00 00`). Sem casar: nomes `.vsh/.psh` do bloco de depuração menos o include `ShaderDefines`, com prefixo `dbg:` (o `Skinning_2bones` só cita o include; por isso o hash). Log "Albedo: vs/ps <ptr> = <nome> (<família>)" uma vez por shader.
- Sonda (mesmo gatilho: `AlbedoProbe=1`, ~10 s e a cada F5 ligado) grava agora as **duas passadas do mesmo quadro**. Por passada: famílias de vs (Static, Skinning, Movable, outro, fixo), quantos são dos braços (`arms::OwnDraw`, só no DIP) e quantos ficam no backbuffer+INTZ sem mistura escrevendo Z. Grupos marcados `BRACOS`, `[skin]`/`[rigido]` (`arms::DrawKind`, novo); sem ps, os estágios de textura (`tss`). Até 70 grupos na 1ª passada.
- Matrizes: c0–c3 distintos dos `Static_*` (quantos desenhos cada; o mais comum é a referência, para não pegar o do reflexo da água) × vista·projeção da câmera do jogo (`SetPassCamera`, lida de `cam+0x114`/`+0x110` antes de cada passada), direto e transposto, e o desvio entre os `Static_*`. Nos outros desenhos (até 16 por vs e braços sim/não, 800 no total): W = matFinal × inv(VP) em double, det, |W−I|, ida e volta em float (W·VP vs matFinal); rígidos comparados com o mundo de `0x6f6fd0` (só dentro do gancho `0x471750`); skinning, c9–c11 com o osso 0 da paleta `0x78c0c0`. Resumo por família feito duas vezes, com a VP da câmera e com a do cenário. A ida e volta em float só mede precisão (sai pequena mesmo com VP errada); os testes de verdade são |W−I| e o mundo de `0x6f6fd0`.
- Formatos (log `Sombra/sonda`, uma vez, logo depois de criar o INTZ do jogo): flags do device, caps; Check + criação 512/1024/2048 de NULL, INTZ, DF24, DF16, D24X8, D16, R32F, R16F; uso real NULL+INTZ 1024 (Set + Clear).
- Ordem das passadas conferida no código: olho 1 (direito) primeiro, e cada olho passa pelo gamma (`CaptureEye`) no fim da própria passada; logo o mapa de sombras tem de ser gravado na 1ª passada. Corrigido em `04-decisoes.md`.
- Conferido offline: inversa e W com matriz de teste (vista + perspectiva + mundo girado em escala 0,75): W volta com erro 2e-6 a partir de c0–c3 em float. Não verificado: se o bytecode do jogo é igual ao dos arquivos; se `GetVertexShaderConstantF` funciona no 9On12; custo da sonda (só nos 2 quadros gravados).
- Roteiro: (1) entrar no jogo, 15 s parado: imagem igual, 60 fps; acender a lanterna: luz nova igual à aprovada, F4 ainda alterna (o nome dos ps do cenário agora vem do arquivo; o log tem de ter as 4 linhas `ps … = BackgroundDiffuse* (cenario estatico …)`); (2) olhar para um NPC (de preferência perto, com móveis à vista) com a arma ou a lanterna na mão e apertar **F5** duas vezes (liga/desliga a vista; a sonda roda no F5 ligado); (3) repetir em outro lugar com NPC; (4) enviar `cocvr.log`. Voltar: backup.

## 2026-12-12 — Fase 8e-1 testada no headset: sonda respondeu tudo
Log `build/backup/cocvr_8e1_teste1.log`. Usuário: "feito"; personagem continua mais claro que a cena (esperado: a 8e-1 só registra no log; a correção é a 8e-2). 59–61 Present/s.
- Nomes: os 119 arquivos casaram pelo hash (7 com bytecode repetido, ex.: `Skinning_3bones` = `_4bones`, `SkinningBumpSpec_16` = `SkinningBump_0`).
- **Registradores = linhas.** c0–c3 dos `Static_*` = vista × projeção da câmera do jogo (`cam+0x114` × `cam+0x110`), erro 1e-8; um só matFinal em todos os 385 (mundo = identidade).
- **Skinning da cena: matFinal = VP do olho** (W = I); os ossos (c9+, iguais à paleta `0x78c0c0`) já estão em coordenadas de mundo. Na sombra basta trocar c0–c3 pela VP da lanterna.
- **Movable (rígido): matFinal = mundo × VP**; W confere com `0x6f6fd0` em 48 de 63 (erro ≤ 2e-4). Os 15 restantes, e os 10 `Skinning_*_Shadow`, são a **sombra projetada do próprio jogo** (alvo e depth "outro", `z=0`, `cull=3`, depois `vsProjector1_Clipped` + `psProjector1_*` no backbuffer) e não entram no nosso mapa. Fórmula da 8e-3 confirmada: c0–c3' = matFinal × inv(VP do olho) × VP da lanterna (vale para as duas famílias).
- **Braços**: `Skinning_2bones` + `SkinningBumpSpec_16` marcados por `arms::OwnDraw` (4 desenhos; det da paleta −0,4219 = −0,75³, refletidos). Lanterna é nossa (fora do DIP do jogo).
- Candidatos (backbuffer + INTZ, sem mistura, escrevendo Z) por passada: Static 230, Skinning 26, Movable 113.
- Cor: NPCs com ps `SkinningBumpSpec_16` (s0 cor DXT5 2048², s1 512²) ou `Skinning_0` (s0); móveis **sem ps**: estágio 0 = textura × diffuse (s0 DXT5), estágio 1 passa adiante. s0 = cor da textura nos dois casos.
- Formatos: device com `PUREDEVICE` nas flags, mas os Get* funcionam no 9On12 (0 leituras de c0–c3 falharam). NULL, INTZ, DF24, DF16, D24X8, D16, R32F, R16F: Check e criação 512/1024/2048 aceitos; NULL + INTZ 1024 com Set e Clear aceitos. MaxVertexShaderConst 256.
- Ordem: passada 1 = olho 1, passada 2 = olho 0, cada uma com os mesmos desenhos.
- 8e-2 continua sem autorização.

## 2026-12-12 — Fase 8e-2 implementada e instalada (NÃO testada)
Autorizada ("8e-2, pode fazer"). Backup: `build/backup/cocvr_8e2_antes.*` (asi, ini, log).
- `albedo.cpp`: além do cenário, entram no buffer de cor (mesmo ps de base: s0 com o uv de oT0, conferido nos `.vso`/`.pso` com `fxc /dumpbin`) os **NPCs** (vs `Skinning_*` sem `_Shadow` + ps `Skinning_0`/`SkinningBump_0`/`SkinningBumpSpec_16`, que têm o mesmo código: `tex t0` = cor) e os **móveis** (vs `Movable_*` sem ps, menos `Movable_Gloss*`, cujo oT0 é reflexo; estágio 0 usando a textura na cor). Só no DIP, backbuffer + INTZ do jogo, sem mistura, **sem alpha test**, com Z ligado e escrita, textura em s0. Fora: braços e arma (`arms::OwnDraw`; por isso NPCs/móveis só entram com `Hand=L`, que instala os ganchos de desenho), a lanterna (nossa), a sombra projetada do jogo (alvo "outro"), `_Glow`/`_Damage` (não lidos).
- Malha refletida (culling trocado em `H_DIP`): a repetição troca o culling igual (`AfterDraw` ganhou o parâmetro `mir`).
- Luz (`light.hlsl`) sem mudança: o pixel de NPC/móvel com profundidade igual à do buffer recebe a luz do cenário (cor × cone × queda × N·L, normal pela profundidade do buffer); o feixe antigo (`BeamObj`) fica para braços, arma, água, partículas e desenhos com mistura.
- Ini `[Light] AlbedoObjects=3` (1 NPCs, 2 móveis; 0 = como na 8d), acrescentado também ao ini instalado (o deploy não o sobrescreve). Log por 5 s: "Albedo: por passada: … (cenario N, NPCs N, moveis N)". Esperado pela sonda da 8e-1: ~26 NPC e ~110 móveis a mais por passada.
- **F4** continua alternando antigo (`BeamModel=0`, feixe aprovado em tudo) ↔ novo (luz nova, agora também em NPCs e móveis).
- Não verificado: NPC com alpha test (cabelo?) fica no caminho antigo; o desenho `Skinning_2bones` com textura 256² sem a marca dos braços na sonda (1 por passada) pode ser parte dos braços/arma e receber a luz nova; normal ruidosa em partes finas (dedos, cabelo); uv projetado em móvel (oT0.z = c8.z): recusado se o estágio 0 tiver `D3DTTFF_PROJECTED`; custo na GPU.
- Roteiro: (1) entrar, 15 s parado: 60 fps, log com "NPCs"/"moveis" acima de 0; (2) **F5**: NPCs e móveis agora com textura (antes azuis); braços e arma continuam azuis; NPC azul = profundidade não bateu; (3) F5 desliga; lanterna acesa num NPC e num móvel: brilho parecido com o das paredes, sem faces de trás nem buracos; (4) **F4** alterna com o antigo; (5) olhos iguais; (6) textura borrada ou esticada em algum móvel (uv projetado)? Enviar `cocvr.log`. Normal ruim em NPC: `NormalPx=2`. Voltar: `AlbedoObjects=0` ou backup.

## 2026-12-12 — Fase 8e-2 testada no headset e aprovada
Usuário: "ficou perfeito". Log `build/backup/cocvr_8e2_teste1.log`; build aprovada em `build/backup/cocvr_8e2_aprovado.*`. Ressalva: com a lanterna no personagem, ele "parece low poly". Causa: a normal vem da profundidade, que é plana em cada triângulo (sombreamento chapado por face); no cenário (paredes planas) não aparece. É o caso previsto na rodada 7 ("se ficar facetada: normal de vértice"). Proposta em discussão com o usuário, sem código.

## 2026-12-12 — Fase 8e-3 implementada e instalada (NÃO testada)
Autorizada ("8e-3 primeiro, pode fazer"); a normal de vértice dos NPCs (personagem facetado) fica para depois. Backup: `build/backup/cocvr_8e3_antes.*` (asi, ini, log).
- `shadow.cpp/.h` (novo). Antes da 1ª passada (olho 1), a lanterna do olho 1 vai para o mundo por inv(vista do olho 1); VP da lanterna = LookAtRH + perspectiva RH (abertura = cone externo + 3° de cada lado, near 3 cm, far = alcance × 1,05) e `M = inv(VP do olho 1) × VP da lanterna`, em double.
- Gravação (só na 1ª passada, com a lanterna acesa): em `albedo::AfterDraw`, antes do filtro do buffer de cor, cada desenho de vs `Static_*` e cada NPC/móvel da 8e-2 (sem braços/arma, só com os ganchos de `Hand=L`), no backbuffer + INTZ do jogo, sem mistura, é repetido com o **vs e o ps do próprio jogo** (alpha test e texturas intactos: recortes projetam a forma certa), `c0–c3 = matFinal × M`, alvo `NULL` 1024² + INTZ próprio, sem cor, Z forçado (liga, escreve, `LESSEQUAL`), sem neblina, scissor, clip planes e stencil, `SLOPESCALEDEPTHBIAS`, culling do jogo (trocado se a malha for refletida). Constantes e estado devolvidos depois. Limpo no 1º projetor do quadro e se o jogo limpar o próprio depth no meio da 1ª passada.
- Luz (`light.hlsl`, ps_3_0, 352 de 512 instruções): por pixel, espaço do olho → recorte da lanterna (`inv(vista do olho) × VP da lanterna`, c9–c12), PCF 4×4 comparando **distâncias lineares** ao longo do eixo da lanterna, com viés fixo + proporcional ao texel na distância. Multiplica o fator do feixe antes da divisão buffer/feixe antigo (vale para os dois). `gamma_ps` (F4 = feixe aprovado) **não tem sombra** (ps_2_0 sem espaço).
- Ini `[Light]`: `Shadows=1`, `ShadowKey=114` (**F3**), `ShadowSize=1024`, `ShadowSoftPx=100`, `ShadowBiasMm=30`, `ShadowSlope=150`, `ShadowRasterSlope=100`; F3 ao ligar e F4 releem os quatro últimos. Acrescentados também ao ini instalado.
- Log: "Sombra: mapa INTZ … caps DEPTHBIAS/SLOPESCALEDEPTHBIAS", "lanterna no mundo …", "conferencia … erro relativo" (tem de dar ~1e-6), "olho 1, ponto a 100 u no eixo do feixe -> uv (0.500 0.500)", e a cada ~5 s "por quadro N projetores, CPU x ms".
- Não verificado: se o jogo usa F3; custo na GPU (até ~400 desenhos a mais na 1ª passada); acne ou sombra solta com os vieses de partida; meio texel de deslocamento (convenção D3D9 suposta).
- Roteiro: (1) entrar, acender a lanterna, 15 s parado: 60 fps? (2) apontar para um objeto perto de uma parede (cadeira, NPC, porta entreaberta): sombra atrás dele na parede, nos dois olhos, no mesmo lugar; (3) **F3** alterna com/sem sombra (log "Sombra: LIGADAS/desligadas"); o jogo reage ao F3? (4) paredes e chão de frente e em ângulo raso: listras ou pontilhado (acne)? sombra descolada do pé do objeto? (5) mover a lanterna devagar: a sombra acompanha sem tremer muito; (6) braços e a própria lanterna **não** projetam. Enviar `cocvr.log`. Acne: subir `ShadowBiasMm`/`ShadowSlope` e apertar F4 duas vezes; sombra solta: descer. Borda dura demais: `ShadowSoftPx` 150–200. Fps baixo: `ShadowSize=512`. Voltar: `Shadows=0` ou backup.

## 2026-12-12 — Fase 8e-3, teste 1: sombra só no olho direito (corrigido, NÃO testado)
Usuário: a sombra aparece só no olho direito. Log `build/backup/cocvr_8e3_teste1.log`: conferência da matriz 1,7e-8, eixo do feixe em uv (0,500 0,500), mapa e caps OK, 130–430 projetores por quadro (0,2–0,8 ms de CPU), mas **2 limpezas do depth do jogo por quadro na 1ª passada**. Uma delas vem depois do Present do olho 1 (o Present acontece dentro da passada), ainda com a 1ª passada marcada, e invalidava o mapa antes do olho 0. Correção (`shadow.cpp`): depois que o olho 1 usa o mapa, ele fica congelado até o próximo quadro (sem gravar nem zerar); limpezas antes do 1º projetor são ignoradas. Log novo: "limpezas …: N zeraram o mapa, M ignoradas" (esperado: 0 zeraram). Instalado.

## 2026-12-12 — Fase 8e-3 testada no headset e aprovada
Usuário: "está perfeito" (sombra nos dois olhos). Log `build/backup/cocvr_8e3_teste2.log`; build aprovada em `build/backup/cocvr_8e3_aprovado.*`. Limpezas do depth do jogo na 1ª passada: 0 zeraram o mapa, 2 por quadro ignoradas. 260–470 projetores por quadro, 0,5–0,9 ms de CPU; gameplay a 58–60 Present/s (os trechos a 20/s são menus e cutscenes no painel). Vieses de partida mantidos (`ShadowBiasMm=30`, `ShadowSlope=150`, `ShadowSoftPx=100`, `ShadowRasterSlope=100`). Fase 8e concluída. Pendente, não autorizado: normal de vértice nos NPCs (personagem facetado sob a lanterna).


## 2026-12-12 — Reset automático da altura (instalado, NÃO testado)
Relato: depois de algumas animações a altura do player fica errada. Causa **[hipótese]**: a referência vertical da cabeça (`g_refPos[1]`) não é renovada depois de pausa/cutscene (só o painel se move), e menu/loading a capturam com a postura daquele instante. Agora, a cada volta ao gameplay, só essa altura é reposta (yaw e XZ intactos); `[VR] AutoHeightReset=1` (0 desliga). F8/Menu segurado continuam recentrando tudo; `EyeOffsetCm` não muda. Se a causa for a câmera do próprio jogo (ex.: preso agachado), isto não resolve: comparar as linhas `Altura: camera do jogo ...` antes e depois da animação (registradas quando a diferença câmera−nó muda mais de 5 u, com ou sem painel; o reset só age em animações com painel/menu). O asi instalado também contém a 8e-4. Backup: `build/backup/cocvr_altura_antes.*`.
Teste: jogar até a animação que estragava a altura; conferir a altura e o log (`Altura:`).

## 2026-12-12 — Fase 8e-4 (normal de vértice dos NPCs) implementada e instalada (NÃO testada)
Autorizada ("pode fazer a normal dos NPCs"). Corrige o personagem "low poly" sob a lanterna (normal pela profundidade = uma por triângulo). Backup: `build/backup/cocvr_8e4_antes.*`.
- Fato (`fxc /dumpbin`): `Skinning_{1..4}bone(s)[_morphed].vso` calculam por vértice a direção de uma luz no espaço do relevo: `L = c89·dx + c91·dy + c93·dz + c87`, com `d = posição no mundo − c86`; sai normalizada em `oD0` (×0,5+0,5). `Skinning_0.vso`/`_Common` não têm essa conta. O ps do jogo (`Skinning_0`/`SkinningBumpSpec_16`) faz `N = t1.rgb + t1.a·c3` ("deswizzle"), em `_bx2`, e `N·L`.
- `albedo.cpp`: 2º alvo A8R8G8B8 (MRT) junto do buffer de cor; todos os desenhos repetidos gravam nele (ps novos `mainBase2`/`mainDetail2`: 0). Nos NPCs com esse vs, durante a repetição: `c86 = 0`, `c89/c91/c93 = −I`, `c87 = lanterna no mundo` ⇒ `L = lanterna − posição`; ps `mainNpcBump` (com mapa de relevo em s1) ou `mainNpcFlat` (sem: N = (0,0,1)) grava `(N·L, 0, 0, 1)`. Constantes c86–c94 devolvidas depois. Lanterna no mundo: `shadow::LampWorld` (olho 1, inv(vista)), calculada mesmo com as sombras desligadas.
- `light.hlsl` (363 de 512 instruções): no caminho do buffer, se o 2º alvo marca NPC, usa esse `N·L` em vez da normal pela profundidade. Cone, queda, cor e sombra iguais.
- Ini `[Light] NpcNormal=1`, `NpcNormalKey=113` (**F2** alterna com a normal pela profundidade). Log: "normal dos NPCs: 2o alvo … criado" e, a cada 5 s, "NPCs N [M com a normal do vertice]". Se o MRT falhar no 9On12, o log diz e fica como na 8e-2.
- Não verificado: MRT com vs_1_1 do jogo + ps_2_0 no 9On12; se `Clear` limpa o 2º alvo (não deve importar: todo pixel lido foi gravado na passada); se o jogo usa F2; direção da luz interpolada em triângulos grandes com a lanterna muito perto.
- Roteiro: (1) lanterna num NPC de perto: superfície lisa, com o relevo da roupa/pele, sem facetas; (2) **F2** alterna com o antigo (facetado); o jogo reage ao F2? (3) lado do NPC oposto à lanterna fica escuro, lado de frente claro (se estiver invertido ou estranho, avisar); (4) cenário e móveis iguais a antes; sombras continuam; (5) olhos iguais, 60 fps. Enviar `cocvr.log`. Voltar: `NpcNormal=0` ou backup.

## 2026-12-12 — Fase 8e-4 testada no headset e aprovada
Usuário: "ficou perfeito". Log `build/backup/cocvr_8e4_teste1.log`. MRT (2º alvo) aceito no 9On12 com o vs_1_1 do jogo. Fase 8e concluída por inteiro.

## 2026-12-12 — Andar físico (room-scale) implementado, testado e aprovado no headset
Relato: andando pela sala só a câmera se move; braços acompanham, colisão e detecção de objetos não. Causa: a translação da cabeça (cabeça − referência do recentrar) só deslocava os olhos; o corpo do jogo ficava parado. Decisões na rodada 9 de `04`.
- Hook em `0x5471e0` (velocidade desejada do `PhysicsControlled`, ver `01`): com o analógico parado e `+0x194` ≠ 0, soma `o × 1000/RoomScaleMs` (o = desvio horizontal da cabeça em u, até 300 u/s).
- Só o controlador do topo da pilha do `CoCPlayerMovement` (self do `0x53f4d0`, pilha em `+0x2c`) recebe; outro = contado no log ("outro controlador"), sem injeção. `0x5471e0` conferido: thiscall, 2 args, `ret 8`.
- `ApplyHead` (`RoomScaleFrame`, antes de qualquer uso da referência): nos quadros com injeção (ou logo depois, a física pode atrasar um quadro) e sem analógico, **todo** o deslocamento horizontal da câmera do jogo sai da referência (`vr::ShiftRefXZ`): olho = corpo + (cabeça − ref) continua certo deslizando na parede ou passando do ponto. O desvio que sobrar acima de `RoomScaleMaxCm` é descartado (câmera para na parede). Painel/cutscene: nada.
- Ini `[VR] RoomScale=1`, `RoomScaleMs=80`, `RoomScaleMaxCm=15` (acrescentados ao ini instalado). Backup: `build/backup/cocvr_roomscale_antes.*`.
- Unidade de `vel` não confirmada (não há multiplicação por dt entre `0x5471e0` e `0x4411a0`). O log compara, com o analógico, "vel do jogo" com a velocidade medida da câmera (u/s): iguais = u/s; vel ≈ velocidade/60 = por quadro (aí o corpo dispara/oscila e `RoomScaleMs` grande, ex. 2000, contorna até corrigir).
- Limites: com o analógico andando nada é injetado e inclinar mais de 15 cm é descartado. Passos físicos podem acionar o estado "andando" do jogo (`+0x110 > 0,04` em `0x541660`): balanço da câmera, passos e ruído para NPCs [hipótese]; se balançar, `BobFilterMs`. Inclinar (Q/E) durante o andar físico entra no desconto.
- Roteiro: (1) andar 1–2 m pela sala: a visão acompanha sem tremer nem deslizar; (2) andar fisicamente até uma parede/móvel: a imagem para nela, não atravessa; (3) chegar perto de uma porta/item andando e usar (grip ou A); (4) analógico continua normal; andar físico + analógico juntos; (5) F8 recentrando; (6) cutscene/menu e volta; (7) a visão balança ao andar fisicamente? Enviar `cocvr.log` (linhas `Andar fisico:`). Voltar: `RoomScale=0`.


## 2026-12-13 — Escada de mão: subir/descer pela inclinação da cabeça (testado e aprovado no headset)
Relato: não descia a escada da biblioteca. Contorno confirmado pelo usuário: baixar o olhar com o mouse do PC + analógico para a frente. Causa e endereços em `01`. Hooks em `0x54e080`/`0x53e030`; `[VR] LadderPitchDeg=25` (0 = desliga). Com a cabeça nivelada o olhar vai nivelado (o pitch deixado pelo mouse não conta). Log: `Escada:`. Roteiro: (1) no alto, olhar para baixo + frente = desce; (2) olhar para cima + frente = sobe e sai no topo; (3) embaixo, sair da escada olhando reto.

## 2026-12-13 — Fase 8f (lanterna mais forte + facho no ar) instalada, NÃO testada
Pedido: lanterna fraca, curta, feixe pouco visível. Decisões na rodada 10 de `04`. `light.hlsl`: queda `pow(att, BeamFalloff)`, facho volumétrico (c15). Ini: `RangeM=18`, `BeamLight=50`, `BeamFalloff=120`, `BeamVolOn/BeamVol/BeamVolSteps/BeamVolKey` (acrescentados também ao ini instalado). F10 colide com a marca da sonda dos braços só se `ArmProbe` estiver ligada. Backup: `build/backup/cocvr_8f_antes.*`.
Roteiro: (1) lanterna num corredor longo: alcança mais longe, sem estourar o perto; (2) o facho aparece no ar, sutil, mais forte olhando ao longo dele; (3) **F10** compara com/sem; (4) 60 fps mantidos; (5) ajustar `BeamVol`, `BeamFalloff`, `RangeM` e **F4** relê. Voltar: `BeamVolOn=0`, `RangeM=10`, `BeamFalloff=200`, `BeamLight=40`, ou backup.

## 2026-12-13 — Fase 8f: facho com alcance próprio (`BeamVolRangeM=6`, fade na metade final), NÃO testado
Relato: em lugar aberto o facho parecia névoa (o raio ia até o alcance todo). Agora o ray-march para em `BeamVolRangeM` m. Ajustar com F10 (relê). Cone 13°/25°, `BeamLight=38`, `BeamVol=9` aprovados antes.

## 2026-12-13 — Giro scriptado do corpo (cena do corpo pendurado), aprovado no headset
Relato: com o jogador fisicamente virado, a rotação scriptada da cena saía errada (a câmera ia para "alvo + yaw da cabeça"). Sonda `CamDrive` (log, `CamDriveLog=0` por padrão): nessas cenas a câmera do jogo = corpo + D nosso (ext=0), o jogo gira o **corpo** (sem cutscene/painel; `SetProjection` sobe a ~100–118/s e a posição salta). Correção `ScriptedTurn`: com o analógico direito parado >400 ms e o corpo girando >6° (`ScriptedTurnDeg`), a referência de yaw acompanha a cabeça (D=0, `vr::AddRefYaw`) até 500 ms sem giro. Aprovado pelo usuário. Não verificado: conversa com NPC (não houve teste), outros giros do jogo com analógico parado (escada, empurrão).

## 2026-12-13 — Céu só no olho direito: correção provável + diagnóstico (instalado, NÃO testado)
Relato: o skybox só aparece no olho direito (1ª passada). Fatos: a sonda (log de 13/12, 16:50) mostra o desenho `vs=Skydome` nas **duas** passadas, com 415 desenhos em cada: não é o jogo deixando de enviar o céu (naquele local). `GammaPass` já salva e restaura o device (`D3DSBT_ALL`). Diferença conhecida entre os olhos: a 1ª passada pula o `Present`, e `0x457040` zera o cache de texturas/estágios do device depois do Present real. Causa **[hipótese]**.
- `H_DevPresent` (1ª passada) zera os mesmos campos de `self` (`[VR] EyeCacheReset=1`, padrão no código; 0 desliga).
- `skyprobe.cpp` (novo): a cada 90 quadros estéreo, conta por olho os pixels do céu (occlusion query) e lista os estados do device que diferem. Log `Ceu:`.
- Roteiro: (1) lugar aberto com céu, olhar para ele ~10 s, fechando um olho de cada vez: aparece nos dois? (2) F9 olhando o céu (grava o olho esquerdo); (3) lanterna, sombras, NPCs e menus como antes; 60 fps. Enviar `cocvr.log`. Leitura do log se continuar: esq ≈ 0 e dir > 0 = desenho rejeitado (ver vpMin/MaxZ, rs7, rs23, rs52, rs152, depth); pixels parecidos com diferença em tex0/tss0/rs168/rs27/`vsc` além de c0–c3 = desenhado preto ou transparente; pixels parecidos sem diferença relevante = algo apaga o céu depois (a contagem não mede a cor final).
- Se o céu aparecer nos dois: repetir com `EyeCacheReset=0` para confirmar a causa antes do commit.
- Backup antes de instalar: `build/backup/cocvr_ceu_antes.*`.

## 2026-12-13 — GUI de configuração: empacotamento (`cocvr-config.exe`)
`scripts\build-gui.bat` gera `build\gui\cocvr-config.exe` (~49 MB, onefile). Abre e fica vivo com um ini de teste. `deploy.bat` copia o .exe para `Engine\scripts` e continua sem sobrescrever o `cocvr.ini`. Decisão na rodada 11 de `04`. Não testado: máquina sem Python (só esta, com Python).

## 2026-12-13 — Nomes das ações (tela de controles do jogo) + ciclo de armas no Y, instalado, NÃO testado
Pedido: incluir no helper de config e no mod as ações da tela "Key bindings" (`logs/controls.png`) e um ciclo de armas no Y.
- Nomes (GUI `controls.py`, comentário do `cocvr.ini`): 0 frente, 1 trás, 2/3 lateral, 4 ação, 7 esconder/mostrar arma, 9 agachar, 10 pular, 12 mirar, 14 atirar, 16 recarregar, 17 inventário, 18 cura rápida, 19 pular cena, 20/24 furtivo, 21/22 inclinar, 23 olhar lateral. 7 (Esconder/mostrar arma) é por exclusão [hipótese]. A tela não lista ações de trocar arma: 25–32 ficam "Slot de arma N".
- Mod (`input.cpp`): `[Controls] WeaponCycle=Y` (botão; vazio desliga) e `WeaponCycleOwned=1`. Em gameplay o botão não faz o destino normal; a cada toque aperta a próxima ação 25–32 (teclas 1–8, via tabela do jogo) cuja arma está no inventário (`0x42add0`, posse em `inv+(0x501+3·idx)·4`). Fora do gameplay (cenas) o Y segue `b19` = pular cena. Log: `ciclo de armas -> slot N`.
- **[hipótese]** tecla N seleciona a arma de índice N em `CoCWeapons`; se a ordem for outra, `WeaponCycleOwned=0` (passa por todos os slots).
- GUI: nova opção "Botão do ciclo de armas" + "só nas armas que você tem"; `EyeCacheReset` entrou no esquema (faltava). 35 testes ok. `cocvr-config.exe` NÃO regerado (estava aberto): fechar e rodar `scripts\build-gui.bat`. Backup: `build/backup/cocvr_ciclo_antes.*`.
- Roteiro: (1) com 2+ armas, Y em gameplay troca para a próxima, em ciclo; (2) o slot pulado/vazio não trava; (3) Y em cutscene ainda pula; (4) log mostra os slots.

## 2026-12-13 — Ciclo de armas (Y): 1º teste falhou; corrigido por realimentação (instalado, NÃO testado)
Log do teste: a injeção chega (`tecla da acao 29 apertada` em teclado e mouse), mas **tecla ≠ índice da arma**: o usuário tem só a coltsemi (índice 5) e ela está na **tecla 3** (ação 27, mensagem `0x257`). A checagem de posse por índice pulou para o slot 5 (vazio). Agora: `WeaponCycleOwned` removido; Y aperta os slots 1–8 em sequência (0,4 s entre eles) até `ArmsMain+0xa0` mudar ou a arma ser erguida (`+0x95` 0→1); slots vazios não fazem nada. `arms::CurrentWeapon`. Log: `ciclo de armas: arma A -> B`. Com 1 arma só: percorre 8 slots e para ("nenhum slot trocou"). A ordem das teclas/mensagens `0x255..0x25c` por arma segue desconhecida.

## 2026-12-13 — Fase 10: roda de armas (instalada, NÃO testada)
Autorizada ("vamos iniciar a fase 10"). Substitui o ciclo de armas no Y. Decisões na rodada 12 de `04`; fatos do exe em `01` ("Seleção de arma"): teclas 1–8 → armas 1,2,5,3,4,6,7,8 (tecla 3 = coltsemi confere com o medido).
- `wheel.cpp` (novo) + `wheelmath.h` (teste `tools/wheeltest`). Segurar Y ≥ 0,2 s abre no lugar da mão do botão (esquerda), em pé, virada para a cabeça; raio 15 cm, centro (< 4,5 cm) cancela; vibra a cada item. Só aparecem armas do inventário; "Mãos vazias" e "Lanterna" sempre (lanterna cinza com arma de duas mãos). Arma atual e lanterna ligada em amarelo. Desenhada depois do passe de gamma (não escurece nem é iluminada); sem gamma (`EyeGamma=0`) não aparece.
- Toque no Y: ação 19 (pular cena) + última arma (acompanhada pelo mod). Cena/menu: Y vale o destino normal. O jogo não para.
- Lanterna: sem botão (`[Light] LanternButton=` vazio). `[Controls] WeaponWheel=Y` no lugar de `WeaponCycle`. Ini instalado ajustado. Esquema da GUI atualizado; `cocvr-config.exe` NÃO regerado (estava aberto).
- Backup: `build/backup/cocvr_roda_antes*` (o `.asi` anterior é o do ciclo com a correção do toque curto, feita em outra sessão).
- Roteiro (F11 com `[ArmProbe] Enable=1` dá as armas): (1) segurar Y: a roda aparece na mão, nomes legíveis nos dois olhos; (2) cada item equipa o certo; (3) centro não muda nada; (4) mãos vazias guarda, escolher arma mostra; (5) lanterna liga/desliga sem trocar a arma, cinza com espingarda/rifle; (6) toque no Y volta à última arma; (7) toque no Y numa cena pula? Enviar `cocvr.log` (linhas `Roda:`).

## 2026-12-13 — Fase 10: 1º teste no headset
Usuário: "funcionou". Log: abrir, mãos vazias, pistola (coltsemi) e lanterna conferidos; inventário do teste só com a arma 5, logo as outras 7 armas não foram testadas. Relato: foi preciso apertar o Y com muita força; o Y é digital (`y/click`), sem limiar ajustável; usuário decidiu manter assim. `cocvr-config.exe` regerado e instalado. Sem commit.

## 2026-12-13 — Céu só no olho direito: causa achada (cull), correção instalada, NÃO testada
Log `Ceu:` (18:26): esq 0–670 mil pixels (quase 0) | dir ~1 milhão, sempre 5 desenhos em cada: o céu é enviado, mas descartado no olho esq. Diferença de estado no 1º desenho do céu (dir→esq): **`rs22` CULLMODE 1 (NONE) → 3 (CCW)**; tex/tss/sampler/viewport/depth iguais (rs154/155/160/166 = tamanho de ponto; rs24/25 = alpha test equivalente). A cúpula é vista por dentro: CCW a descarta. `EyeCacheReset=1` não resolveu: o cache de render states da engine é outro (`0x404840`: sombra em `+0xe04`, bits sujos em `+0x1130`, flag `+0x114c`), que o Present não zera.
- Correção em `H_DIP`: na 2ª passada, se o vs é Skydome e CULLMODE≠NONE, força NONE só nesse desenho e devolve.
- Roteiro: céu nos dois olhos em lugar aberto; log `Ceu:` esq ≈ dir; sem artefatos em outros desenhos. Backup: `build/backup/cocvr_ceu_cull_antes.asi`.

## 2026-12-13 — Roda: nomes corrigidos e em inglês (instalado, NÃO testado)
Os nomes dos índices 1–4, 6 e 7 vinham errados da fase 7a (a tecla 1 puxava o crowbar com o rótulo "Revólver"). Ordem certa em `01` ("Seleção de arma"). As posições na roda ficam por nome. Textos no jogo em inglês (rodada 12).

## 2026-12-13 — Roda: Tommy <-> carabina não trocavam; silhuetas (instalado, NÃO testado)
Relato: roda funcional, mas com a tommy gun não dá para pegar a carabina e vice-versa. Causa: a "correção" dos nomes (acima) trocou o índice das armas; o número passado a `0x4b49b0` não é o índice `CoCWeapons`. Log: tecla 7 grava `+0xa0`=6, tecla 1 grava 3, tecla 5 grava 2. A roda achava a carabina (6) já equipada ("nada a fazer"). Valia também para revólver/crowbar e espingarda/faca, além de posse, destaque amarelo e toque no Y. A numeração da 7a estava certa (`01` corrigido).
- Silhuetas: `wheelart.h` (GDI, desenho próprio, 4x reduzido) com nome embaixo; caixa 9,2×4,6 cm, raio 18 cm. Prévia offline: `tools/wheeltest/preview.cpp`. Backup: `build/backup/cocvr_silhuetas_antes.asi`.
- Roteiro (F11 com `[ArmProbe] Enable=1` dá as armas): (1) cada item equipa a arma do desenho; (2) tommy <-> carabina, revólver <-> crowbar, espingarda <-> faca trocam; (3) silhuetas e nomes legíveis nos dois olhos, destaque não cobre o vizinho; (4) toque no Y volta à última arma; (5) toque no Y numa cena pula?

## 2026-12-13 — Fase 10 aprovada no headset
Usuário: "parece tudo funcionar agora, está tudo certo". Log: tecla 6 grava 7 (carabina), tommy <-> carabina trocam; céu com pixels iguais nos dois olhos (`Ceu:` esq ≈ dir). Teclas 2 e 4 e o toque no Y em cena não aparecem no log deste teste. Commit.

## 2026-12-13 — Fase 7c: mão de apoio na arma de duas mãos, protótipo com a espingarda (ID 48), compilado, NÃO instalado nem testado no headset
Pedido: "vamos implementar 7c". Decisões do grill no roadmap (7c).
- `arms.cpp`: `TwoHandPrep/TwoHandAttach`. Ponto de encaixe = onde a animação do jogo põe a mão esquerda em relação à direita (`g_w.sup`, no espaço da mão da arma, fixado junto com `g_w.rel`) + ajuste `[ArmsGrip] S<ID>=frente,direita,cima`. Prende a 12 cm do ponto, solta a 20 cm; também solta (e não prende) se ombro→ponto passa do alcance sem esticar (prende a ≤95%, solta a >100%). Mistura de 150 ms (`w`) da posição do controle para o ponto, do aim para a mira de duas mãos, e dos dedos para punho fechado (kFist).
- Mira de duas mãos: direção do cano = mão da arma → controle de apoio, roll do controle da arma; só com `w>0`. Orientação da mão de apoio: continua a do controle (não travada na arma) [simplificação].
- Ordem do IK mudou: mão da arma → `WeaponOff` (inclui o modo F7) → `TwoHandAttach` → mão de apoio → `PlaceWeapon(off, ok)`. As duas mãos são independentes, o resultado do IK anterior não muda (armtest segue passando).
- Presa, o grip da mão de apoio não interage: `arms::SupportHand()` zera o `ok` dela em `handuse::OnFrame` (`cocvr.cpp`). Vibra ao prender e ao soltar.
- Ini `[Arms]`: `TwoHandGrip=1`, `TwoHandAim=1`, `TwoHandKey=112` (F1 alterna a mira de duas mãos), `TwoHandWeapons=48` (só a espingarda no protótipo). **O ini instalado não tem as chaves** (valem os padrões). Log: `Bracos: apoio preso/solto`, a cada 2 s o desvio entre a mira de duas mãos e a só da mão da arma.
- `armtest`: nova seção 7c com `Hand=R` e `Hand=L` (prende perto, mão no ponto, cano até o apoio, punho, histerese 15/30 cm, solta, prende de novo, fora do alcance não prende): 0 casos ruins. Não prova: que o ponto da animação cai na guarda-mão, o visual dos dedos, a sensação.
- **Roteiro** (instalar com `scripts\deploy.bat`; F11 dá armas): (1) pegar a espingarda; aproximar a mão livre do cano: vibra e a mão vai ao ponto; (2) afastar >20 cm: solta; (3) F1 alterna a mira de duas mãos; (4) tiro acerta onde o cano aponta; (5) o braço de apoio não se contorce; (6) grip na mão presa não dispara "usar"; (7) com `Hand=L` e `Hand=R`. Se o ponto cair fora da guarda-mão: ajustar `S48` no ini (e dizer onde errou).

## 2026-12-13 — Fase 7c aprovada no headset (espingarda)
Usuário: "funcionou". Ajuste pedido: mão de apoio um pouco mais à frente → `[ArmsGrip] S48=6,0,0` (ini instalado e do repositório); aprovado. Falta estender a outras armas (`TwoHandWeapons`: 49 tommygun, 252 lightninggun, 53 rifle por último) e ajustar o `S<ID>` de cada uma. Backup: `build/backup/cocvr_7c_antes.*`.

## 2026-12-13 — Fase 8g: lanterna em arma de duas mãos (instalada, NÃO testada no headset; backup `build/backup/cocvr_8g_antes.asi`)
Pedido: "pode implementar 8g". Decisões na rodada 13.
- `arms.cpp`: `CaptureLampMount` (depois de `PlaceWeapon`, antes de `MirrorTorso`): origem = ponto de apoio (`g_w.sup` + ajustes `W`/`S`), direção = cano; não depende de `TwoHandWeapons` (vale para a 252); `LampRay` devolve em LOCAL do OpenXR.
- `cocvr.cpp`/`lightmath.h` (`ForEyeRay`): feixe com offset 0, sem modelo e sem punho de lanterna; sombras seguem o mesmo feixe. `wheel.cpp`: lanterna não fica mais cinza.
- `armtest`: origem x apoio e direção x cano 0,000 (preso e solto, `Hand=R`/`L`). `lighttest` ok.
- **Roteiro** (`scripts\deploy.bat`; F11 dá armas): espingarda, carabina, Tommy gun, lightning gun: (1) ligar pela roda (item não cinza); (2) feixe segue o cano, mão presa e solta; (3) nos dois olhos; (4) `Hand=L` e `R`; (5) trocar para revólver/mãos vazias: lanterna volta à mão livre. (6) ver se o cano e a mão estouram de brilho (o feixe nasce no apoio). A lightning gun não tem cobertura offline (ponto de apoio nunca exercitado, pega por alça): é a mais provável de sair errada.

## 2026-12-13 — Release v0.5.0
Usuário pediu commit e release. O log do jogo (19:41) mostra o feixe no cano com carabina (53) e Tommy (49); espingarda e lightning gun não aparecem. `EyeOffsetCm` do ini do repositório volta a 0 (o 11 era ajuste pessoal). A v0.4.0 só existia como tag local; o conteúdo sai na v0.5.0.

## 2026-12-13 — Fase 7c: outras armas, botão de print, ajustes (aprovado no headset)
- Apoio em espingarda (48), tommygun (49) e rifle (53). **Lightninggun (252) fora**: o ponto de encaixe fica ao lado da palma e a mira de duas mãos girava a arma, fazendo prender e soltar a cada ~50 ms. A mira de duas mãos agora gira a arma pelo menor arco até o ponto de encaixe cair na linha mão da arma → apoio.
- `[ArmsGrip] S48=12,0,0`, `S49=8,0,3` (usuário). `TwoHandPoseWeapons=49`: a mão de apoio da tommygun usa a rotação da animação do jogo (leitura errada do pedido: o usuário falava de outra coisa; ficou instalado).
- Soltava ao mirar para o lado oposto: o braço de apoio cruzava o corpo e passava do alcance (115 soltas "braço não alcança", ombro→ponto 58–60 de 63). Agora só solta por alcance a 2,5× (`kReachRelease`); o ombro acompanha. O log de soltura traz distância e alcance.
- `[VR] ShotButton=RStick`: clique do analógico direito tira o print (além de F9). GUI: novas opções da 7c e do print; `default.ini` embutido regenerado do ini do repositório (`EyeOffsetCm=0`).
- Faltam: rifle é filho da mão esquerda e só foi visto de relance (aprovado pelo usuário); carabina/tommy sem teste de recarga e troca com a mão presa.

## 2026-12-14 — Fase 9b: controles por ação (instalada, NÃO testada no headset)
Autorizada ("vamos implementar 9b"). Decisões no roadmap (9b) e na rodada 14 de `04`. Backup: `build/backup/cocvr_9b_antes*`.
- Mod (`input.cpp`, `holdmath.h`, teste `tools/holdmathtest`): `[Controls] A_Hold B_Hold X_Hold Y_Hold LStick_Hold RStick_Hold`, `HoldMs=1500`. Com `_Hold`, no jogo o toque sai ao soltar (pulso de 120 ms) e o segurar uma vez, com vibração. Pulsos da roda e do toque/segurar na mesma fila. Nos menus o gatilho da mão da arma sempre clica.
- GUI (`actions.py`, `actionpanel.py`): aba Controles por ação; os campos antigos ficam escondidos como modelo (Aplicar, perfis e restaurar iguais). "Botão extra da lanterna" veio para a aba Controles. 45 testes ok; layout conferido por imagem.
- Captura (`src/capture`, `cocvr-capture.exe`): OpenXR + D3D11 sem camadas (headset preto). **[hipótese]** o VDXR entrega os botões a uma sessão assim: não testado; sem headset só foi visto o erro esperado (`xrGetSystem` -35). Se não entregar, a alternativa combinada é capturar dentro do jogo.
- A GUI avisa quando o toque de um botão vira pulso (botão com segurar) e marca "(toque, pulso)".
- Roteiro: (0) VD conectado, jogo fechado: num console em `Engine\scripts`, rodar `cocvr-capture.exe`; com o headset na cabeça devem sair `STATE 5`, `READY` e `X down/up` ao apertar. (1) jogo fechado, VD conectado, GUI → Controles → "Capturar": o botão aparece na linha; segurar 1,5 s = "(segurar)". (2) Dar a um botão um toque e um segurar (ex.: B inventário, B segurar cura): cada um só faz o seu; vibra ao valer o segurar. (3) Passar "Atirar" para outro botão: nos menus o gatilho da arma continua clicando. (4) Roda no Y, print no analógico, sem mudança. (5) Repetir (1) e (2) com `Hand=L`. Enviar `cocvr.log` (linhas `Controles: botao`).


## 2026-12-14 — Release v0.6.0
Publicada a pedido do usuário, sem teste no headset (bateria). A 9b continua por aprovar; o roteiro acima vale. `instalar.bat` passou a copiar o `cocvr-capture.exe`.

## 2026-12-14 — Grill das legendas (fase 11 planejada)
Decisões na rodada 15 de `04`, fase 11 em `09`, endereços em `01` ("Legendas"). Nenhum código alterado; implementação aguarda autorização.

## 2026-12-14 — Fase 11, passo 1: sonda das legendas (instalada, NÃO testada)
`subs.cpp`, só log, `[Subtitles] Probe=1` (só no ini do jogo; fora do ini do repositório). Hooks: `0x4c4960` (7 args, `ret 1Ch`; testa a opção de legendas salvo se o 6º arg != 0), `0x4c44c0` (`ret 10h`), `0x4c4120` (`ret 8`); e leitura de `this+4/8/c/0x994/0x998` por Present.
Roteiro: jogo até alguém falar (legendas ligadas e desligadas, mais uma cutscene); enviar `cocvr.log` (linhas `Legenda`).

1ª execução: três hooks OK; uma fala no gameplay chegou completa (`logs/cocvr-legendas-1.log`, dados em `01`). Não apareceu nada com legendas desligadas nem em cutscene.

Com as legendas desligadas o usuário ouviu uma fala e nada chegou aos hooks: o jogo barra antes, o mod não precisa fazer nada.

## 2026-12-14 — Fase 11, passos 2 e 3: legenda 3D (instalada, NÃO testada no headset)
`subs.cpp` + `subsart.h` + camada quad em `vr.cpp` (espaço LOCAL, por cima da vinheta). Original escondida no gameplay forçando 1 em `0x4c42c0` (0 = cheia, 1 = invisível); o valor real do jogo faz o fade do painel.
Ini `[Subtitles]`: `Enable`, `DistanceCm`, `PitchDeg`, `WidthCm`, `FollowDeg`, `Probe` (só no ini do jogo; entram no repositório junto com os campos da GUI, que o teste `test_core` exige). Imagem conferida fora do jogo.
Roteiro: fala no gameplay (painel novo, original sumida); andar e girar durante a fala; deixar sumir; abrir inventário durante uma fala; uma cutscene (igual a antes).

**Headset (2026-12-14): aprovada** ("funcionou"). Falta: campos `[Subtitles]` na GUI e no ini do repositório.

Campos `[Subtitles]` na GUI (aba Geral/Display; `Probe` em Avançado) e no ini do repositório; `cocvr-config.exe` instalado. Testes da GUI: 46 ok.

## 2026-12-15 — Usar item do inventário com o corpo virado (instalado, NÃO testado)
Relato: às vezes o item (ex.: cristal no pedestal) não é aceito até girar com o analógico e voltar a cabeça para a frente.
Causa (estática + log): o "usar item" (`0x429030` → `0x53db40` → `0x53d700`) aceita o alvo pelo cone do olhar do jogo (`0x53cd90`, olhar = `0x53e030`, frente de `PlayerMovement+0xa0`). Com o inventário aberto o painel liga e `H_RotUpd` devolve `+0xa0` sem o yaw da cabeça (o jogador continua atualizando: câmera a 60/s no log do menu); o pitch é sempre o do mouse. O alvo era procurado para onde o corpo apontava, não para onde a cabeça olhava.
Correção: hook em `0x53db40` (prólogo conferido); dentro dele `0x53e030` devolve a frente da cabeça (yaw e pitch) do último quadro de gameplay (`ApplyHead`). O hook de `0x53e030` passou a ser instalado também sem a escada. `[VR] ItemUseHeadAim=1` (0 desliga; só no ini do jogo, fora da GUI). Log: `Usar item:` (olhar do jogo × cabeça, diferença de yaw) e `Usar item N: alvo`. Backup: `build/backup/cocvr_itemaim_antes.asi`.
Roteiro: (1) virar o corpo fisicamente ~90° sem o analógico, olhar para o pedestal, abrir o inventário e usar o cristal: deve aceitar; (2) o mesmo olhando para longe do alvo: deve recusar como antes; (3) escada continua subindo/descendo pela cabeça. Enviar `cocvr.log` (linhas `Usar item`).
Fila de testes do headset: `docs/11-testes-pendentes.md`.

## 2026-12-15 — Aprovados no headset (relato do usuário)
Fase 9b (controles por ação e captura), restos da 7c (recarga e troca de arma com a mão de apoio presa), restos da 8g (lanterna na espingarda e na lightning gun) e céu nos dois olhos. Sai da fila `11-testes-pendentes.md`; fica só o "usar item" com o corpo virado.

## 2026-12-15 — Grill do corpo a corpo pelo movimento (fase 12 planejada)
Decisões na rodada 16 de `04`, fase 12 em `09`, endereços em `01` ("Corpo a corpo", RE estática por subagente). Nenhum código alterado; a sonda 12a aguarda autorização.

## 2026-12-15 — Fase 12a: sonda do corpo a corpo (instalada, NÃO testada)
`meleeprobe.cpp`, `[MeleeProbe] Enable=1` (padrão 0 no repo; ligada no ini do jogo). Só log. Hooks (prólogos conferidos): `0x552d90` atualização dos eventos do estado (`ecx` = estado + 0x40; `[+0]` vetor de eventos de 0x1c bytes, `[+4]` contagem, `[+8]` início do estado; args tempo e duração; loga ao (re)começar, com bruto do estado na 1ª vez), `0x553c30` evento disparado (`+0` tempo, `+4` tipo, `+8`/`+0xc` args, `+0x14` volta; tipo 11 = som, cue em `+0xc`, via `0x4362e0`), `0x4e6db0` Fire (Req e registro `+0x1c`, contagem de impactos), `0x5ef700` impacto (thiscall(seg, alvo, float* poder), devolve float; seg `+0xc` origem, `+0x30` registro; alvo `+0x3c` posição, `+0xd4` material `+4`), `0x512a50` empurrão (5 args, `ret 0x14`), `0x511cb0` `SetBreakStage(short)`. Ganchos só de log também em `0x4362e0` (tocar som: thiscall(out, int* cue, 4, vol, 44100, 1), `ret 0x18`) e `0x542140` (ruído). **Ruído (estático)**: `0x5421b0()` devolve o singleton do ruído do jogador `0x7ab628`; `0x542140(n)` (thiscall, `ret 4`) sobe o nível `+0x30` para a tabela `+0x38 + n×4` se `+0x24` ligado. O golpe (evento tipo 1 com `+8` = 3) chama `0x542140(0xb)` **depois** do Fire e nada mais; tiro (`+8` = 1, 2, 5–9) chama `0x542160(0xa)`, vibração `0x4bccb0`, tremor `0x553460`; porta movida pelo jogador `0x542140(0xf)`. Logo a chamada direta da 12b tem de refazer o `0x542140(0xb)` [hipótese: 0xb = `ePlayerMeleeAttack`, a sonda confirma o valor 300]. Hooks de Fire, empurrão e quebra devolvem o valor original (`0x499a4b` repassa o eax do Fire); Fire/impacto/empurrão só logam dentro de evento do jogador. `0x553600(1)` devolve 13 (`ranged_melee`) e com o modo `0x539fa0()` = 1 devolve 12 (claws). Backup: `build/backup/cocvr_meleeprobe_antes.*`. Roteiro em `11-testes-pendentes.md`.

## 2026-12-15 — Fase 12a: resultado da sonda (1 sessão, sem inimigo)
Hooks OK, sem crash. Campo `estado+0x14` = ID da animação (bate com `0x551c80`); `+0x10` duração. Eventos de entrada do estado disparam fora do `0x552d90` (estado 0 no log).

| Arma | Estado (anim) | Duração | Eventos |
|---|---|---|---|
| Faca | 64 passivequickstab | 0,667 s | som cue 51 em 0; **golpe (t1) em 0**; ruído t15 em 0,06 (tipo 12 = 100). Sem o ruído 300 depois do Fire (`+8` = 4 cai no fim do switch) |
| Pé de cabra | 59 verticalsmash | 1,167 s | som cue 24 em 0,1; ruído t15 em 0,2 (tipo 12 = 100); **golpe em 0,4**; depois do Fire `0x542140(0xb)` = **tipo 11 = 300** (de `0x553b84`) |
| Pistola | 16 (coronhada do jogo) | 1,0 s | som cue 67 em 0; ruído t15 em 0,2 (100); **t18 em 0,32 → Fire idx 13** (`ranged_melee`: dano 5, alcance 120, poder 1). Apareceu uma vez, logo antes da recarga (gatilho?) |
| Pistola | 14 tiro | 0,4 s | t1 + som cue 2 |
| Revólver | 4 tiro | 0,9 s | t1 + som cue 41; coronhada não apareceu |

Outros: faca 61 parada (laço 3,667 s), 62/63 sacar/guardar (sons 1666/1665); pé de cabra 56 parado, 57/58 sacar/guardar; recarga = estado com t13 (pistola 15, revólver 5).

- **Teste de acerto**: o 1º argumento de `0x5ef700` é uma entrada de um vetor de resultados de colisão (passo 0xd8: `0x1ADE9C`, `0x1ADF74`, `0x1AE04C`), **não** o objeto atingido: não serve de identidade. O segmento atravessa: a faca acertou 3 entradas no mesmo ponto (material 4, a 97 u), poder 1 → 0,9. Distância devolvida = distância até o impacto.
- **Som de impacto**: nenhum `0x4362e0` dentro do Fire; só os sons dos eventos t11 (`0x55379e`). Se há som de impacto, vai por outro caminho.
- **Ruído**: dois caminhos, evento t15 (`0x5538ae`, tipo 12 = 100) e, só no pé de cabra, `0x542140(0xb)` = 300 depois do Fire.
- Nenhum `EMPURRAO` nem `QUEBRA` nesta sessão.
- **NPC** (o usuário matou um; houve coronhada e tiros): impactos com **material 16** e `+0x7c` ≠ -1 (0x156, 0x98; [hipótese] peça/osso), na altura do tronco, poder 1 → 0 (o tiro para). Parede: material 4, `+0x7c` = -1, poder 1 → 0,9 (atravessa).
- Usuário: não ouviu som de impacto; os objetos que tentou golpear eram todos estáticos.
- Decidido depois da sonda: um acerto com dano por golpe (no lugar de um por alvo) e recargas = durações medidas (rodada 16 de `04`).
- Em aberto: objeto solto, tábua, o que dispara a coronhada do jogo.

## 2026-12-15 — Fase 12b: golpe pelo movimento (instalada, NÃO testada)
`melee.cpp`, `[Melee]` (Enable=1, Gesture=1). Na thread do jogo, logo depois da atualização dos braços (`H_Arms` → `melee::OnArmsUpdate`). Arma pelo ID do nó: 69 faca (registro 4), 56 pé de cabra (3), 51/50 pistola/revólver (13). Cabo e ponta em cm no espaço do controle da arma (aim), convertidos para o mundo como `arms.cpp`; velocidade da ponta medida no espaço do OpenXR (girar pelo analógico não conta).
- Golpe começa com a ponta ≥ `<Arma>MinSpeed` (1,8 / 1,8 / 2,5 m/s) e fora da recarga (`<Arma>Cooldown` 0,67 / 1,17 / 1,0 s). Ao começar: som (faca cue 51, pé de cabra 24; arma de fogo só no acerto, cue 67) e ruído `0x542140(12)` (+ `(11)` no pé de cabra).
- Até acertar (e só com velocidade ≥ metade do mínimo): 3 segmentos por atualização (lâmina agora, caminho da ponta, caminho do meio), cada um por `CoCWeapons::Fire` direto: Req do ctor `0x4e7300`, `+4` origem, `+0x10` direção, `+0x20` = `0x8aae58 + 0x1cc × [0x8b09c8]`, `+0x24` = 0, `+0x26` = 0; alcance = registro `+0x1c` (passo 0xac a partir de `[0x4e72d0()+4]`) trocado pelo comprimento só durante a chamada. Impactos contados no hook de `0x5ef700` (o mesmo da sonda: as duas não ligam juntas). 1º impacto: fim do dano do golpe, vibração `HitHaptic`/`HitHapticMs`.
- Gatilho: `input.cpp` descarta a ação 14 com faca/pé de cabra (`melee::BlockFire`). `Gesture=0` devolve.
- Calibração: `CalibKey` (45 = Insert); com ela ligada, o controle livre encostado na ponta + grip grava `<Arma>Tip`, + gatilho grava `<Arma>Base` no ini. Padrões são palpite. O `INICIO` no log traz o cosseno da lâmina com os eixos do nó da arma (`arms::WeaponAxes`).
- Backup: `build/backup/cocvr_melee_antes.*`. `[MeleeProbe] Enable=0` no ini do jogo.
- Risco aberto: tábua/barricada que só quebre pelo caminho da animação; com faca/pé de cabra o gatilho não chama mais `0x553900`. Reserva: `Gesture=0`.
- **1º teste (2026-12-15): nada funcionou.** Log: nenhum `INICIO` nem calibração, com faca (69) e pé de cabra (56) na mão. Causa: o gesto parava com `wheel::Owns()`, que continua verdadeiro depois do 1º uso da roda (é o dono do último aperto, não "roda aberta"); o gatilho já estava bloqueado. Corrigido com `wheel::Busy()` (botão apertado agora). Log novo `Golpe: gesto ATIVO/<motivo>` quando o estado muda.
- **2º teste: funcionou**; relato: dispara fácil demais. Log (40 golpes, 24 acertos, todos material 4): inícios a 1,8–3 m/s em movimentos comuns; golpes de verdade com pico de 9–26 m/s. Padrões subidos para **4,0 m/s** (faca, pé de cabra) e **5,0 m/s** (coronhada), exigindo **2 leituras seguidas** acima do limite. Sem calibração (padrões em uso); o `INICIO` mostra a lâmina alinhada a um eixo do nó da arma (pé de cabra Z 1,00; faca Y −0,97; arma de fogo X 0,95). Campos de `[Melee]` na GUI (aba Braços/Armas; tecla em Teclas); `default.ini` = `cocvr.ini`.

## 2026-12-15 — CoC Standalone, Q1: jogo no Quest 2 pelo Winlator (2D, sem o mod)
Decisões na rodada 17 de `04`. Winlator oficial 11.3 (`com.winlator`, arm64-v8a, **debuggable**: `adb shell run-as com.winlator` acessa o contêiner). Instalação limpa do GOG (`C:\GOG Games\Call of Cthulhu - DCotE FRESH`, 1,75 GB) copiada para `/sdcard/Download/CoC` (drive `D:`).
- Contêiner: 1280x720, gráficos `vortek,gladio`, DXVK 1.10.3, Box64 PERFORMANCE, `wmdecoder=1`, `directshow=0`. Arquivo: `files/rootfs/home/xuser-1/.container` (backup `.container.bak` antes de pôr `DXVK_HUD=fps,frametimes,gpuload`).
- **Crash nos vídeos de abertura**: todos os vídeos são WMV (`Development\pcvideo`, 18 arquivos: logos, aviso legal, créditos, extras; as cenas da história são na engine). Renomear a pasta para `pcvideo_off` faz o jogo pular os vídeos e rodar.
- Saves do Wine: `drive_c/users/xuser/Documents/Bethesda/Call of Cthulhu/`. O app não lê `/sdcard` pelo `run-as`; copiar via `/data/local/tmp` (chmod 644) + `run-as cp`.
- **Medido pelo usuário (save "A Visit to the Old Town", 720p): ~60 fps de média, ~60% de uso** (confirmado: GPU load do HUD do DXVK; 60 não é trava). Relato: "roda perfeitamente".
- **Gargalo**: 640x480 → até **80 fps, GPU ~50%**. 3x menos pixels deram só +33% de fps, e a GPU não satura em nenhum dos dois: **limite misto, com a CPU emulada (Box64) por volta de ~12,5 ms/quadro** nessa cena. Estimativa grosseira de GPU: ~4,4 ms fixos + ~6 ms por megapixel.
- Estimativa para VR (estéreo, ~1024x1120 por olho): GPU ~23 ms, CPU 19–25 ms (depende de quanto da CPU é a passada da cena, que dobra) → **~36–45 fps, alvo 36 com reprojeção**; 72 fora de alcance.
- Fato do HD Patch (README): o jogo é instável acima de 60 fps (crashes, scripts, escadas/estantes); o patch trava em 60. Nenhum dos fixes (HD Patch, Widescreen Fix) melhora o desempenho.
- Winlator, Vortek e Gladio são código aberto (LGPL-2.1: `brunodev85/winlator-app`, `/vortek`, `/gladio`). Vortek = Vulkan da Wine serializado para um renderizador nativo no processo do app Android.

## 2026-12-15 — CoC Standalone, Q2: ponte OpenXR mínima (aprovada no headset)
Decisões na rodada 17 de `04` (escopo B: imagem real da janela, sem alterar o Vortek).
- **Ferramentas**: JDK 17 portátil em `%LOCALAPPDATA%\jdk\jdk-17.0.21.1+2` (o winget travou esperando UAC); Android SDK em `%LOCALAPPDATA%\Android\Sdk` (cmdline-tools, platform 35, build-tools 35, NDK `24.0.8215888`, CMake 3.22.1). Build: `gradlew assembleDebug` em `C:\Users\User1\Dev\winlator-vr` com `JAVA_HOME` no JDK 17 (~2 min limpo, ~40 s incremental).
- **Fork**: clone raso do `winlator-app` (`dce5d3f`) em `C:\Users\User1\Dev\winlator-vr`. Build sem alterações compilou de primeira.
- **Troca no Quest**: backup completo de `/data/data/com.winlator` (`tar` via `run-as`, 5589 entradas conferidas) e o APK oficial em `C:\Users\User1\Dev\winlator-backup`. Oficial desinstalado, build debug instalado, dados restaurados (contêiner e saves ok). O tar tem um `./nul` de 1 GB lixo (o Git Bash trocou `/dev/null` por `nul` num teste); apagado do Quest, inofensivo no tar. Para voltar: `adb uninstall com.winlator`, instalar o APK oficial, restaurar o tar com `run-as`.
- Fato: o Vortek copia a imagem apresentada para um `AHardwareBuffer` por janela do X (`xwindow_swapchain.c`, `vkCmdCopyImage` → `windowImage`), o mesmo que o `GLRenderer` desenha. É desse buffer que a ponte lê.
- Fato: `XServerDisplayActivity.onPause` suspende o Wine (processos em estado `T`); com o headset fora do rosto o jogo não anda.
- **Lado Android** (`winlator-vr`): `XrDisplayActivity` (subclasse vazia, manifesto com `com.oculus.intent.category.VR` + `IMMERSIVE_HMD`, `metavr:uses-metavr-sdk` 69, permissões/`queries` do OpenXR); loader Khronos `1.1.63` por prefab. `XrBridge.java` varre as janelas a cada 250 ms e passa o maior `GPUImage` visível para `libxrbridge.so` (`cpp/xrbridge/`): thread OpenXR com EGL/GLES3 próprio, swapchain `GL_RGBA8`, metade esquerda da janela no olho esquerdo e direita no direito (sem janela: verde escuro / roxo escuro); servidor TCP `127.0.0.1:47777` devolve `Q2Pose` (140 bytes). Logcat `CocXR` a cada 1 s. Configurações: caixa "VR mode (OpenXR)" (padrão ligada); programas e atalhos abrem na activity imersiva (nova tarefa + `finishAndRemoveTask` do painel, padrão de app híbrido).
- **Lado Windows** (`tools/q2bridge`, MSVC x86, CRT estático): `cocxr_bridge.dll` (`CocXr_Connect`/`CocXr_GetPose`) e `q2test.exe` (D3D9 em tela cheia: esquerda vermelha, direita azul, quadrado branco que segue a cabeça; `q2test.log` ao lado). Copiados para `D:\q2` (`/sdcard/Download/CoC/q2`).
- **Teste sem o usuário** (proximidade simulada com `prox_close`, depois `automation_disable`): runtime `Oculus 210.184.0`, Adreno 650, olhos **1440x1584**, 3 imagens; sessão IDLE → READY → FOCUSED, **72 fps**, pose válida. Em ~3 s o foco foi para o `vrshell` (provável aviso do guardian sem ninguém no headset), a activity pausou e o Wine ficou suspenso antes do exe abrir. Falta o teste no headset.
- **1º teste no headset**: verde/roxo (cores de reserva) e sem quadrado; o exe não abria. Causa: a reinstalação zerou a permissão de armazenamento (`READ/WRITE_EXTERNAL_STORAGE` negadas), e o Wine não lia o `D:`. Corrigido com `adb shell pm grant com.winlator android.permission.READ_EXTERNAL_STORAGE` (e `WRITE`). **Após reinstalar do zero, conceder de novo.**
- **2º teste**: o usuário viu as cores do exe ("agora sim"). Log: `flags 3` (pose válida + janela em uso), sessão FOCUSED (estado 5), 72 fps no XR; o exe leu **~515 poses/s sem falha** pela DLL (D3D9 sem vsync no DXVK: ~515 fps), guinada/arfagem acompanhando a cabeça.
- **Aprovada pelo usuário**: esquerdo vermelho, direito azul, quadrado segue a cabeça, sem travar. Critério da Q2 cumprido. Próximo degrau: Q3 (estéreo + cabeça com o mod, sobre DXVK), só com autorização.
- Para a Q3: (1) **orientação da imagem não verificada** (cores sólidas não pegam inversão vertical/espelho): começar com um marcador assimétrico (bloco no canto superior esquerdo de cada metade). (2) **Sem trava de fps** nesse caminho (DXVK/Vortek ignorou `PresentationInterval ONE`, ~515 fps): o jogo é instável acima de 60, então travar por `maxFrameRate` do DXVK ou `framerate` do Vortek. (3) A opção "VR mode" vem ligada: para jogar em 2D como na Q1, desmarcar nas Configurações do Winlator.

## 2026-12-15 — CoC Standalone, Q3 passo 1: mod atual no Quest com VR desligado (aprovado)
Decisões na rodada 18 de `04`. Copiados para `D:\CoC\Engine`: `dinput8.dll` (ASI loader), `dxvk.conf` (`d3d9.maxFrameRate = 36`), `scripts\` com CoCHD (`Resolution=1024x768`, `Log=1`), WidescreenFix e o `cocvr.asi` do build atual (`[VR] Enable=0`). Contêiner (backup `.container.q2bak`): `screenSize` 1024x768, `WINEDLLOVERRIDES=dinput8=n,b`, `DXVK_CONFIG_FILE=D:/CoC/Engine/dxvk.conf`. "VR mode" desligado pela preferência `xr_mode=false` em `shared_prefs/com.winlator_preferences.xml` (editada com o app parado).
- `cocvr.log`: **todos os hooks `MH_OK` sob o Box64** (SetProjection, UpdateView, braços, portas, golpe, IAT do `Direct3DCreate9`, CreateDevice, Present); `CreateDevice` 1024x768. O `cocvr.asi` carrega com os imports de `d3d12`/`dxgi` (vkd3d 2.14.1 do contêiner) e `MSVCP140`.
- CoCHD: `game 1024x768`, limitador próprio desligado (vsync); a trava vem do DXVK. Gameplay a **36–37 Present/s**; o usuário viu 35–40 fps estáveis no HUD ("parece bom").

## 2026-12-15 — CoC Standalone, Q3 passos 2–4: modo ponte no mod e no app (instalado, NÃO testado no headset)
Decisões na rodada 18 de `04`. Protocolo em `src/cocvr/q3proto.h` (cópia idêntica no fork, `cpp/xrbridge/q3proto.h`; o `q2proto.h` do fork saiu).
- **Mod**: `[VR] Backend=Bridge` (padrão `OpenXR`). Transporte em `vrbridge.cpp` (winsock: thread pede `Q3State` a cada ~4 ms; o thread do jogo manda `Q3Frame` e vibração pelo mesmo socket). Em `vr.cpp`: `InitBridge` no lugar do OpenXR/D3D12; `BridgeState` publica cabeça/olhos/FOV/controles (mãos sem pose) e faz o recentrar/painel do `XrLoop` (`PlaceQuad` virou `PlaceQuadAt(pose)`); `BridgePresent` espreme os dois olhos lado a lado no backbuffer (`StretchRect` linear) ou manda o quadro como painel, e grava a faixa (`ColorFill`, 6 linhas de baixo, 48 células de 4 px: marcador `0xB2`, seq, verificação). Na ponte, `g_exProbe = 0` (sem as sondas/hooks do 9On12); legenda 3D desligada.
- **App** (`xrbridge.cpp`): ações dos Touch (mesmos caminhos do PC) e vibração; servidor `S`/`F`/`H`; a cada quadro XR lê a faixa (shader para um FBO 48x1 + `glReadPixels`) e usa o `Q3Frame` do mesmo seq: estéreo = camada de projeção com a pose de cada olho do quadro e FOV simétrico (`atan(tanH/V)`); painel = camada quad no LOCAL; sem faixa = modo da Q2. Swapchain agora **sRGB** com linearização no shader (antes RGBA8, que o compositor trata como linear); faixa pintada de preto.
- **Quest**: `cocvr.ini` com `Enable=1`, `Backend=Bridge`; desligados para a Q3: `ArmProbe`, `Arms`, `HandUse`, `DoorProbe`, `DepthINTZ`, `Lantern`, `Melee`, `Subtitles`. CoCHD `GameGamma=0` (o mod aplica a rampa por olho; menus ficam sem rampa). `xr_mode=true`. Atalho `CoC VR.desktop` no Desktop do contêiner (`Exec` com 4 barras invertidas por separador: o Winlator desfaz o escape duas vezes) abrindo `D:\CoC\Engine\CoCMainWin32.exe`.
- Fora de propósito na Q3: vinheta de conforto, braços, cursor apontado, legenda 3D; o HUD do DXVK aparece só no olho esquerdo.
- Conferir no 1º teste: `logcat -s CocXR` (`fps` ~72, `faixa lida` ~36/s, `modo ESTEREO`, sem "LIDA NA PRIMEIRA") e `cocvr.log` (`Ponte: conectada`, `ESTEREO`, IPD/fov, Present/s).

## 2026-12-15 — CoC Standalone, Q3 aprovada no headset
- 1ª tentativa abriu pelo play do **contêiner** (tela 2D, `XServerDisplayActivity`): o mod ficou em "sem conexao". Só o atalho (aba Shortcuts) e o gerenciador de arquivos abrem a `XrDisplayActivity`.
- Pelo atalho **CoC VR**: `cocvr.log` com `Ponte: conectada`, IPD 62,9 mm, fov E(-49 45 48 -50) D(-45 49 48 -50), `tan H=1.150 V=1.192`; gameplay estéreo a **~36 Present/s** (quedas pontuais a 29–31). Logcat: XR a **72 fps**, **faixa lida 72/s** (todo quadro do headset), nenhum seq sem dados e nenhuma inversão; modo 1 (estéreo) no gameplay, 2 (painel) na pausa. `flags 7` (cabeça, janela, controles com foco). Custo do Present da ponte ~0,6 ms.
- **Usuário: "funcionou bem"; "a qualidade um pouco miserável, mas é jogável".** Critério da Q3 cumprido. Qualidade: cada olho tem 512x768 efetivos (1024x768 espremido pela metade na horizontal); a janela extra 2W×H (rodada 18) é o caminho se for melhorar.

## 2026-12-15 — CoC Standalone, Q4: controles (instalada, NÃO testada no headset)
Decisões na rodada 19 de `04`. Fase 12b commitada antes (`06f0f39`) para não misturar.
- **Protocolo** (`q3proto.h`, cópia idêntica no fork): magic `Q4PS`/`Q4FR`; `Q3State.hand[2][7]` (posição do grip + orientação do aim, LOCAL, no `predictedDisplayTime`) com flags bit3/bit4; `Q3Frame.vignette`. App e mod antigos se recusam ("magic errado").
- **App** (`xrbridge.cpp`): ações de pose `grip`/`aim` por mão + `xrCreateActionSpace`; `LocateHands` depois do `xrSyncActions`. Vinheta: swapchain 512x512 desenhada uma vez por shader (mesma curva do PC), quad no espaço VIEW a 1 m, escala `1 + (1 - v) * 2,2`, suavizada a 6/s, só sobre quadro estéreo. Logcat a cada 1 s traz as mãos e a vinheta.
- **Mod**: `BridgeState` publica a pose das mãos (log `Ponte: pose do controle ... VALIDA`); `BridgePresent` grava `g_panelSnap` do painel plano (cursor apontado) e manda o alvo da vinheta. `arms::LeftHanded()` com os braços desligados devolve o `[Arms] Hand` do ini (gatilhos trocados, clique dos menus, mão do cursor). Roda de armas liberada.
- **Quest**: `cocvr.asi` novo (backup `scripts/cocvr.asi.q3bak`), APK por `adb install -r` (permissões de armazenamento mantidas). Ini sem mudança (`Hand=L`, `Vignette=74`, `VignetteOnMove=1`, `WeaponWheel=Y`).
- Conferir no 1º teste: logcat `CocXR` com `pose do controle ... VALIDA` e mãos mudando no log de 1 s; `cocvr.log` com `Hand=L vale so para os controles`, `(Hand=L: gatilhos trocados)`, `Ponte: pose do controle`, `Cursor: raio do controle` na pausa/menu.

## 2026-12-15 — CoC Standalone, Q4 aprovada no headset (com `Hand=L`)
- **Usuário: completou o capítulo 1; "funcionou perfeitamente"**, exceto um lag ocasional, "tipo um warp na imagem". Testado com `Hand=L`; a passada com `Hand=R` não foi feita (esse caminho é o da Q3, sem troca de gatilhos).
- `cocvr.log` (última sessão, ~6 min, cópia em `logs/q4/`): `Hand=L vale so para os controles`, `(Hand=L: gatilhos trocados)`, poses dos dois controles válidas, cursor pelo raio na pausa, roda abrindo/fechando. Headset estável a **~72 quadros/s** (718/10 s) o tempo todo.
- **Causa provável do warp: o jogo cai abaixo de 36.** Present/s: trechos longos a 36–37, mas também minutos a **16–28** (ex.: 18 22 18 20 26 … 15 19 19 20). Com o quadro do jogo parado por 3–4 quadros do headset, o compositor só reprojeta a rotação: o movimento pelo analógico vira degrau e, ao virar a cabeça, aparece a borda da imagem. É desempenho (CPU emulada, Q1 estimou 36–45 fps), não defeito da Q4. Fica para uma rodada de desempenho.

## 2026-12-15 — CoC Standalone, rodada 20 P1/P2: sonda de desempenho e clocks (instalada, NÃO testada)
Decisões na rodada 20 de `04`. Commits da Q4 enviados ao GitHub (mod `f84ca33`, fork `3fe6c7f`).
- Fato: o logcat `VrApi` do compositor dá por segundo `CPU4/GPU=<nível>/<nível>,<MHz>`, `GPU%`, `CPU%`, `Temp`; `/sys/class/kgsl/kgsl-3d0/gpu_busy_percentage` é legível pelo adb. Na Home: níveis 5/3, 1478/490 MHz.
- **Mod**: `[VR] PerfLog=1` (padrão 0; ligado no Quest) → linha `Perf:` por segundo: quadro médio/máximo, 1ª e 2ª passada da cena (sem o que ocorre dentro delas), captura dos olhos, `vr::OnPresent`, Present real, resto (lógica do jogo + espera). Fora da GUI, como o `Backend`.
- **App**: habilita `XR_EXT_performance_settings` se existir (log `disponivel`/`AUSENTE`); `adb shell setprop debug.cocxr.perf N` (1 baixo, 2 alto, 3 máximo; lido a cada 1 s) pede o nível de CPU e GPU. Sem a propriedade, não pede nada (base).
- Roteiro: no lugar pesado, script `perf_cycle.ps1` (scratchpad) grava logcat e troca o nível a cada 45 s (0 → 1 → 2 → 3); comparar `Perf:`/`--- 1s:` com o `VrApi` de cada trecho.
- **1ª sessão (só base)**: a conexão adb caiu ~1 min depois do início (`waiting for device`); nenhum `setprop` chegou e o logcat se perdeu. Mas o `Perf:` respondeu: **o custo está nas duas passadas da cena, iguais entre si**. Médias por faixa de fps (s de estéreo): 33–37 fps → cena 9,6 + 10,0 ms, Present 5,3 (espera da trava), resto 3,1; 28–33 → 13,5 + 14,2; 22–28 → 17,1 + 17,9, resto 5,0; < 22 → 22,4 + 23,5, resto 6,5, Present ~1. Captura 0,3–0,4 ms e mod 0,7–0,9 ms: o mod não pesa. Present ~1 ms nos trechos lentos = sem fila na GPU → limite de CPU dentro da passada (jogo + DXVK emulados). Logcat do 1º minuto: `CPU4/GPU=5/4, 1862/525 MHz`, `CPU%=0,85–0,89`.
- **Ajuste para a 2ª sessão**: o ciclo de clock passou para o app (sem adb): **clicar os dois analógicos juntos** inicia; base 45 s, depois níveis 1, 2, 3 a cada 45 s, vibração curta a cada troca e longa no fim. O nível vai ao mod nos bits 5–7 do `flags` (`clock app N` na linha `Perf:`). `Perf:` ganhou desenhos e `BeginScene` por quadro em cada passada.
- **2ª sessão (ciclo no app)**: o jogo parou às 16:06:29 (headset tirado para responder → Wine suspenso); o usuário confundiu a vibração curta de troca com a do fim. Medido, mesmo lugar: base 25,6 fps (cena 16,8 + 17,8 ms, ~770 desenhos por passada); nível 1 (`SUSTAINED_LOW`, `xrPerfSettings` devolveu 0) 25,8 fps, igual. Nível 2 só 12 s e com outra vista (278 desenhos → 36 fps, cena 7,3 + 7,7): não comparável, mas confirma que **o custo da passada acompanha o número de desenhos (~22 µs por desenho emulado)**. `VrApi`: o sistema já sobe sozinho a CPU ao nível 5 / 1862 MHz (com quedas a 1382) e a GPU ao 4 / 525 MHz; `GPU%` 0,6–0,7, `CPU%` ~0,86 → margem de clock pequena; a alavanca maior é desenhar menos.
- Ciclo simplificado: base 45 s → máximo (nível 3) por 60 s, vibração discreta na troca e **três pulsos fortes** no fim.
- **3ª sessão (base → máximo, completa)**: base 27,4 fps, 649 desenhos/passada, **0,023 ms por desenho**; máximo (`BOOST`) 28,8 fps com 772 desenhos, **0,019 ms por desenho (~17% menos)**. `VrApi` no máximo: CPU nível 8 a **2419 MHz** (antes teto 1862), GPU 4/525 MHz, `GPU%` ~0,80, temperatura máx. 38,7 °C. **Clock máximo vira o padrão do app** (`debug.cocxr.perf` vazio = 3; `0` = não pede; `c` = ciclo de teste pelo clique dos dois analógicos).
- Fatos para os próximos passos: o jogo **não tem menu de gráficos** (P3 cai). O Winlator escolhe DXVK 1.10.3 com o Vortek porque a API Vulkan dele é < 1.3 (`DefaultVersion.DXVK`); o 2.4.1 do pacote exige 1.3 → fora. O contêiner tem `DXVK_HUD=fps,frametimes,gpuload` ligado desde a Q1 (custo pequeno de CPU; sai). O frustum da câmera tem só 4 planos (`cam+0x50`, docs/01): reduzir o far da projeção **não** corta objetos; cortar por distância exige achar o teste de visibilidade do jogo.

## 2026-12-15 — CoC Standalone, Qp-A: resolução cheia por olho (instalada, NÃO testada no headset)
Decisão na rodada 20 de `04` (Qp-A). **Só o modo ponte; o caminho do PC não muda.**
- **Mod** (`vr.cpp`): `[VR] BridgeWide=1` (padrão 1) → no 1º Present da ponte, janela própria `cocvr_olhos` 2048x768 (`WS_POPUP`, `WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW`, atrás da janela do jogo, sem tirar o foco) com **swapchain extra** do D3D9 (`CreateAdditionalSwapChain`, `IMMEDIATE`: a trava de 36 continua no Present do jogo). Estéreo: cada olho 1024x768 copiado sem espremer; painel: o quadro do jogo esticado na largura (o app usa o `quadSize`, aspecto igual). A faixa vai para a janela nova, depois o `Present` dela. Falha ao criar → caminho da Q3; 30 `Present` seguidos com erro → desliga e volta à Q3. `BridgeWide=0` = Q3.
- **App**: sem mudança. O `XrBridge` já mostra a **maior** janela visível do Wine, que passa a ser a nova (o painel do app nasce 2048x768).
- **Quest**: `cocvr.asi` novo (backup `scripts/cocvr.asi.p2bak`), `BridgeWide=1` no ini (backup `cocvr.ini.p2bak`). A pedido do usuário (o granulado incomodava no headset): `FilmGrain=0` no `CoCHD.ini` do Quest (backup `CoCHD.ini.p2bak`); o PC segue com `FilmGrain=1`.
- Conferir no 1º teste: `cocvr.log` com `Ponte: janela dos olhos 2048x768 (cliente 2048x768 ...)` (cliente menor = Wine limitou a janela à tela 1024x768 → trocar o `screenSize` do contêiner), `destino 2048x768` nas linhas `Ponte: quadro`, sem `janela dos olhos DESLIGADA`; logcat `CocXR` com `janela escolhida: 2048x768` e `faixa lida` ~72/s; jogo com controles respondendo (foco). Custo: comparar `mod` e `Present` da linha `Perf:` com a 3ª sessão da P2, no mesmo lugar.

## 2026-12-15 — CoC Standalone, Qp-B: corte por distância (instalada, NÃO testada no headset)
Decisões na rodada 20 de `04` (Qp-B); endereços em `docs/01`, "Visibilidade dos objetos do mundo". **Só o ini manda** (vale no PC e no Quest; padrão desligado).
- **Achado**: os objetos do mundo passam pela coleta `0x477a70` (único chamador `0x477fa0`), que testa a esfera de cada um contra o frustum (`0x59c8c0`, único chamador) e já tem um corte por tamanho na tela (`atan(r/d)` em graus / FOV < 0,0017). Não se sabe se personagens passam por aqui [hipótese: não]; o log por tipo conta os tipos mas não os nomeia, então inimigos/NPCs distantes têm de ser olhados no headset.
- **Mod** (`cull.cpp`, `[Cull]`): gancho na entrada de `0x477a70` (posição da câmera) e o `call` de `0x477b6a` desviado para um teste que chama o original e corta quando `distância − raio > DistCm` (superfície da esfera além da distância; objeto grande perto fica). `MinAngleCdeg` > 0 corta também pelo tamanho na tela. `Enable=0` no início = nada instalado; com 1, o ini é conferido a cada 2 s e relido se mudou (dá para trocar `Enable`/`DistCm` por `adb` no meio do jogo). Log a cada 5 s: objetos no frustum, cortados e contagem por tipo (`t0`–`t7`). A linha `Perf:` ganhou `corte N` (−1 não instalado, 0 desligado, 1 cortando). Fora da GUI.
- **Quest**: `cocvr.asi` novo (backup `cocvr.asi.qpabak`; `p2bak` = antes da Qp-A), `[Cull] Enable=1`, `DistCm=4000` (40 m; `WorldScale=100` → 1 unidade = 1 cm), `MinAngleCdeg=0` (backup do ini `cocvr.ini.qpabak`).
- Conferir no 1º teste (junto com a Qp-A e o `FilmGrain=0`): `cocvr.log` com `Corte: hook da coleta @0x477a70 ok` e as linhas `Corte: por coleta`; `Perf:` com `corte 1`; nenhum objeto sumindo perto; comparar `cena` e `desenhos/quadro` com a 3ª sessão da P2. Roteiro e comando de troca do `Enable` (só o do `[Cull]`; um `sed` simples pegaria o `[VR] Enable`) no `docs/11`, item 3. Ganho esperado sobretudo em área aberta (dentro de casa os setores já cortam o que está longe); o log por tipo ainda não diz qual `tN` é personagem. Separar as três mudanças: Qp-A aparece em `mod`/`Present`, o corte em `cena`/`desenhos`; trocar `Enable` por adb no mesmo lugar dá o antes/depois do corte. Olhar `quadro max` (pico a cada 2 s = custo da conferência do ini).

## 2026-12-15 — CoC Standalone, 1º teste da Qp-A/Qp-B e Qp-A2: imagem pulando ao girar a cabeça (instalada, NÃO testada)
- **Teste do usuário** (Qp-A + Qp-B + `FilmGrain=0`): fps aceitável; imagem melhor sem o granulado. **Continua** a imagem "pulando/piscando", **só ao girar a cabeça** (parado e andando de lado, não). Logs em `logs/qpb`: janela 2048x768 ok, `Perf:` 30–37 fps, `corte 1` (~188 de ~406 objetos cortados por coleta), app 72 fps com `faixa lida` ~72/s, sem falha de faixa, VrApi com GPU 96%. Nitidez e objetos sumindo ainda não comentados. Qp-A/Qp-B seguem sem aprovação.
- **Descartados pelos logs**: troca painel/estéreo (todo `Perf:` estéreo), falha de faixa, quadros perdidos no compositor (Stale ~0). Giro scriptado: só 2 na sessão (17:11:07 e 17:11:20), não explica um pulo a cada giro; o de 17:11:07 dá "corpo girou 20.9" = `D` 20.9, parece o detector disparando uma vez com o yaw da própria cabeça (anotado, não bloqueia). O pulo vem de antes da Qp-A: a explicação da Q4 (fps abaixo de 36) não basta.
- **Hipóteses**: (H3, principal) o Vortek tem **um único AHB por janela** (`xwindow_swapchain.c`): no FIFO copia na GPU e avisa a janela sem esperar o fim; no `IMMEDIATE` (o da Qp-A) nem copia. O app lia a faixa e desenhava os olhos dessa imagem viva a cada quadro do headset, sem sincronia → pose do quadro N com pixels do N+1, ou metade de cada; o timewarp corrige errado e a imagem pula na rotação (translação nunca é corrigida, por isso andar não mostra). (H2) no Quest, a ~30 fps, o `H_RotUpd` pode rodar mais de uma vez por quadro desenhado e o `ApplyHead` cair na base da câmera (`f0`), que já traz um `D` → cabeça aplicada duas vezes.
- **App** (`xrbridge.cpp`, Qp-A2): com `debug.cocxr.sync` vazio/1 (padrão) só aceita quadro novo com a faixa **igual nos quatro cantos** (as duas metades = os dois olhos), copia a janela para uma textura própria (`texelFetch`, mesma orientação), confere a faixa na cópia e só então redesenha os olhos/painel a partir dela; nos quadros do headset sem quadro novo, reenvia as imagens anteriores dos swapchains (também tira da GPU os ~36 redesenhos/s repetidos). `setprop debug.cocxr.sync 0` = comportamento da Q4 (lido a cada 1 s). Linha nova por segundo: `sync N | quadros novos X/s | pela metade: janela Y, copia Z`. Mod antigo (sem faixa nos cantos) → aceita só pelo rodapé (log `sem faixa nos cantos`).
- **Mod**: `WriteStrip` grava a faixa também nos outros três cantos (`dstW` novo; o app pinta de preto as 6 primeiras e as 6 últimas linhas); comentário do `q3proto.h` nas duas cópias. Diagnóstico de H2 na linha `Perf:`: `giro corpo N` (chamadas do `H_RotUpd`), `base corpo/casada/camera` (caminhos do `ApplyHead`) e, na base da câmera, quantos quadros ela sai do corpo sem `D` por mais de 0,5° e o maior desvio. Protocolo (magic) sem mudança; o PC só ganha os contadores no log.
- **Quest**: `cocvr.asi` novo (backup `cocvr.asi.qpbbak` = Qp-B), APK por `adb install -r`. Ini sem mudança. Logcat em `logs/qpa2`.
- Conferir: logcat `CocXR` `sync 1`, `quadros novos` ≈ fps do jogo, contagem `pela metade` (> 0 confirma H3); `Perf:` com `camera fora do corpo` > 0 durante o giro (desvio de graus) confirma H2. Teste A/B no mesmo lugar girando a cabeça: `setprop debug.cocxr.sync 0` / `1`.

## 2026-12-15 — Atalho de teste: os dois analógicos dão todas as armas (instalado, NÃO testado)
- Pedido do usuário, para testar no Quest sem teclado. `[ArmProbe] GiveWeaponsCombo=1`: em gameplay (câmera do jogador), clicar os dois analógicos juntos chama o mesmo `GiveWeapons()` do F11 (`Inventário::AddWeapon` `0x42aad0`, `GiveAmmo` de munição) e vibra os dois controles. Vale com a sonda desligada (`Enable=0`); `GiveAmmo` passou a ser lido antes do teste do `Enable`. Padrão 0 (template do repo e PC); ligado só no ini do Quest (backup `cocvr.ini.qpa2bak`). Cada analógico continua com a sua ação no mesmo clique (o direito tira print).

## 2026-12-15 — Qp-A, Qp-B, Qp-A2 e atalho das armas aprovados no headset
Usuário: tudo funcionando (já testado). Comitado. Qp-A2 (app: quadro inteiro nos quatro cantos + cópia) resolveu o pulo ao girar; o diagnóstico H2 no `Perf:` fica só como contadores.

## 2026-12-15 — CoC Standalone, Q5: braços/IK e armas nos controles (ligada, NÃO testada)
- Os braços (`arms.cpp`, 7b/7c) só dependem de `vr::GetStereo` (pose das mãos, que a ponte entrega desde a Q4) e de hooks D3D9 puros; `Hand=L` usa o espelhamento (`H_Skin`/`H_Rigid`). Por isso a Q5 começa só ligando: `[Arms] Enable=1` no ini do Quest (backup `cocvr.ini.q5bak`), sem código novo. `Hand=L`, `Melee Gesture=1` e o atalho dos dois analógicos (dá as armas) já estão no ini.
- Testar (capítulo 1, `Hand=L`): (1) os braços aparecem presos aos controles nos dois olhos, sem malha do avesso; (2) dar as armas (dois analógicos) e trocar pela roda: cada uma na mão certa; (3) mira e tiro saem do cano; (4) espingarda/carabina: mão de apoio perto do cano prende, F1 não existe no Quest (`TwoHandAim` fica ligado); (5) fps e `Perf:` (`mod` e `cena`) contra a sessão anterior; (6) ver se o IK roda com a imagem a ~36 fps sem tremer: o braço usa a pose da mão do `Q3State`, o app reprojeta só a cabeça. Desligar: `Enable=0`.

**Q5 aprovada no headset (usuário: funcionando ok).** Comitada. Próximas: Qp-C ou Q6 (resto do mod), a escolher.

## 2026-12-15 — CoC Standalone, Q6: resto do mod (instalada, NÃO testada no headset)
- **Só ini** (como a Q5, backup `cocvr.ini.q6bak`): `[HandUse] Enable=1` (portas/itens pela mão, andar contra porta, grip em notas), `[Melee] Enable=1` (golpe pelo controle; `Gesture=1`). A roda já veio na Q4. Dependem só da pose das mãos (ponte) e de hooks do jogo.
- **Legendas 3D (código novo)**: antes a ponte desligava (`g_subOn=0`). Agora `vr::SetSubtitle` no modo ponte desenha a imagem (`subsart::Render`, 1024x512) **só quando o texto muda** e manda ao app a mensagem `'U'` + `Q3Sub` (40 bytes: serial, alpha, bytes, w, h, distância, inclinação, largura, FollowDeg) + RGBA; cada passo do fade (0,1) manda só o cabeçalho (`bytes=0`). App (`SubLayer` em `xrbridge.cpp`): swapchain próprio, imagem virada (GL linha 0 embaixo), fade escalando os 4 canais (pré-multiplicada), quad no espaço LOCAL com a mesma lógica do PC (segue a cabeça; no giro só depois de `FollowDeg`, deslizando); só em quadro estéreo, por cima da vinheta. Magic de estado/quadro sem mudança; **APK e `cocvr.asi` juntos** (mod antigo + app novo funciona; app antigo fecha a ponte na `'U'`).
- **Quest**: `cocvr.asi` novo (backup `cocvr.asi.q5bak`), APK por `adb install -r`.
- Testar (capítulo 1, `Hand=L`): (1) fala de NPC: legenda aparece parada no mundo, legível, a original some; fade suave; cutscene e menu iguais; log `Ponte: legenda 3D enviada` e logcat `legenda 3D pronta`; imagem de cabeça para baixo/espelhada = bug de orientação; (2) porta: mão perto + grip abre; andar contra porta abre; nota/quadro com grip; (3) golpe: faca/pé de cabra pelo gesto, coronhada com pistola, vibração no acerto; nada dispara mexendo devagar; (4) fps (`Perf:` `mod`/`cena`) contra a Q5. Desligar cada um: `Enable=0`.

**Q6 aprovada no headset (usuário: testado e aprovado).** Comitada.

## 2026-12-15 — Instalação sem PC: ícone que prepara e abre o jogo (instalada, só o caminho "já tem rootfs" testado)
- **Fork** (`winlator-vr`, não comitado): `CocSetupActivity` (launcher, UI simples com progresso), `RootFSInstaller.installBlocking`, assets `coc/` (mod do Quest, `Hand=R`), strings/manifest. Mesmo APK de debug, instalado por `adb install -r`.
- Testado no Quest (dados antigos mantidos): criou o contêiner 2 "CoC VR", abriu em VR (`CocXR XR pronto`), mod carregou, `cocvr.ini` existente (Hand=L) preservado. **Não testado**: instalação limpa (rootfs do zero, prompt de permissão de armazenamento, `cocvr.ini` novo com Hand=R), jogo ausente/versão errada (mensagens).
- Para testar limpo: desinstalar o app (backup em `winlator-backup`), instalar o APK, copiar o jogo para `Download/CoC`, abrir o ícone.
