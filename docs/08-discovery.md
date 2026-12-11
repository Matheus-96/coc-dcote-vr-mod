# Discovery — o que foi descoberto até agora

Consolidação das descobertas técnicas (estado em 2026-12-11). Confiança: sem marca = observado em execução/RE; **[web]** = fonte externa não testada; **[hipótese]** = a confirmar. Detalhes cronológicos em `07-diario.md`; endereços de RE em `01-alvo-e-engenharia-reversa.md`.

## 1. Alvo
- `CoCMainWin32.exe`, PE32 x86, base `0x400000`, sem ASLR, D3D9 + d3d9x_28 + DirectInput8 + FMOD Ex. Engine proprietária Headfirst. Mundo **Z-up**, matrizes **right-handed**, ~1 unidade ≈ 1 cm **[hipótese]** (olhos a ≈180).
- Endereços valem só para o código com SHA-1 `84AD7487…` (o patch HD só liga o bit LAA; exe atual SHA-1 `99259875…`).
- Patch HD 1.3 instala Ultimate ASI Loader (`Engine\dinput8.dll`); plugins em `Engine\scripts\*.asi`. Força janela sem borda, limita a 60 fps (o jogo é instável acima), faz hook de `Direct3DCreate9` (IAT) e de `CreateDevice`/`Present`/`Reset` (vtable), aplica gamma/brilho dentro do seu `Present`.

## 2. Câmera (`HfeCamera`, vtable `0x62f2ac`)
- Campos: `+0x04` pos, `+0x10` forward, `+0x28` up, `+0x48` FOV vertical (graus), `+0x4C` aspecto, `+0x50..0x8C` planos do frustum, `+0x110/0x114/0x118` ponteiros para matrizes proj/view/3ª, `+0x120` nó de cena, `+0x164` far (50000).
- Funções: ctor `0x435350`; `SetProjection(fovDeg, aspect)` `0x4347c0` (thiscall; `D3DXMatrixPerspectiveFovRH`, near 8.0); `UpdateView` `0x434ca0` (copia pos/fwd/up do nó; `D3DXMatrixLookAtRH`).
- Medido: `UpdateView` e `SetProjection` disparam **60×/s** em gameplay (0 em menus); câmera do jogador: FOV 55°, aspecto 1,7778; view = `LookAtRH` Z-up (verificado numericamente). Segunda câmera só 1 chamada.
- Plano de cabeça: pós-processar a view depois do `UpdateView` original (compor rotação da cabeça em fwd/up), trocar a projeção por olho e manter os planos do frustum coerentes.

## 3. Entrega de frames (resolvido)
| Rota testada | Resultado |
|---|---|
| Substituir por D3D9Ex | **Crash** (`0x40670e`, escrita via ponteiro nulo; provável `Lock` em vertex buffer DEFAULT não dinâmico em Ex) |
| Textura compartilhada no device D3D9 padrão | `D3DERR_INVALIDCALL 0x8876086c` |
| **D3D9On12** (`Direct3DCreate9On12`) | **Funciona**: 60 fps, câmera/hooks normais, `IDirect3DDevice9On12` OK |

Arquitetura vigente (`src/cocvr/vr.cpp`): nós criamos device + fila D3D12 no adaptador exigido pelo runtime e os passamos ao 9On12 via `D3D9ON12_ARGS`; no `Present`: `StretchRect` backbuffer → textura-estágio → `UnwrapUnderlyingResource` → `CopyResource` para a imagem do swapchain OpenXR (D3D12) → `ReturnUnderlyingResource` com fence. Thread OpenXR própria (`xrWaitFrame/BeginFrame/EndFrame`) re-submete a última imagem numa camada quad.
- Spec do 9On12 não define o estado D3D12 do recurso desembrulhado nem restrições de fila; na prática `COMMON` sem barreira funcionou (sem erro; sem camada de debug para provar).
- Ordem de hooks importa: hookar o `Present` **real** (via device dummy 9On12, vtable[17]) põe nosso código **depois** do gamma do patch HD; hookar o vtable do device do jogo pegava a imagem sem gamma (tela acinzentada).

## 4. OpenXR / headset
- Runtime: Virtual Desktop OpenXR (VDXR 1.1.0), registra-se sozinho com o Streamer + Quest conectado, 32-bit via `virtualdesktop-openxr-32.json`. Extensões úteis: D3D11/D3D12, `XR_FB_display_refresh_rate`, `XR_KHR_composition_layer_cylinder`, `XR_KHR_visibility_mask`, hand tracking, `XR_EXT_local_floor`.
- Quest 2: 2112×2304 por olho, FOV ≈ L−49/R+45/U+48/D−50°, swapchain D3D12 oferece 29 91 28 87 93 88 10 40 20 45 55 (91 = `B8G8R8A8_UNORM_SRGB`, usado).
- **Taxa**: 72 Hz por padrão e `XR_FB_display_refresh_rate` listava só `72`; depois de habilitar 120 Hz no Virtual Desktop/Quest listou `120`, o pedido foi aceito e o período de display ficou **8,35 ms (120 Hz)** estável → razão 1:2 com o jogo a 60 fps.
- Custo da ponte síncrona: **0,7–3,5 ms/frame** (orçamento 16,6 ms).
- Resultado visual (usuário): tela de cinema nítida, sem tremer, fluida; cinza corrigido com o hook real.

## 5. Mapa de render (fase 2c, em andamento)
**Correção (2026-12-11)**: a primeira captura de pilha estava no alvo errado. `FUN_004b7450` contém a string `CoCStateGameLoadingScreen.cpp`: é o **render da tela de carregamento**. A captura pegou os primeiros frames após o primeiro `UpdateView`, que ocorreram no loading (~18 fps). Decompilado:
- `FUN_004b7450(float dt)` (loading): `BeginScene` via `FUN_00401410` → desenha elementos da tela de loading (`FUN_004b7010`, `FUN_004b6500`...) → `FUN_00457040` (Present) → `FUN_004b7d40/7ad0`... Não é a cena do jogo.
- `FUN_00401410` = wrapper de `BeginScene` (`vtable+0xA4` = índice 41) com `FUN_00456230/50` (lock/unlock da engine).
- `FUN_00457040(a,b)` = wrapper de **`Present`** (`vtable+0x44` = índice 17): `WaitForSingleObject(mutex)`, trata `D3DERR_DEVICELOST` (`0x887...`), zera tabelas de estado de render (`in_ECX[0x9c..]=-1`) e libera. O objeto `this` (ECX) é o gerenciador do device (`CoCD3DManager`), com `[0]`=mutex e `[0x1a]`=`IDirect3DDevice9*`.
- `FUN_00553dd0`: laço de espera com callback (`param_1[1]`) e timeout — infraestrutura do loading, não render.
**Consequência**: o mapa de render de **gameplay** ainda não existe. A instrumentação foi trocada: após 600 frames de gameplay (com `UpdateView` ativo), registra 3 frames com a **sequência de eventos** (`UV`, `SP`, `BS`, `ES[draws=N]`, `PRESENT`) e a pilha de `BeginScene`/`EndScene` (hooks no device do jogo, incl. contagem de `DrawIndexedPrimitive`/`DrawPrimitive`). Pendente: rodar e analisar.

## 6. Riscos e incógnitas abertas
- Técnica de estéreo (re-render da cena vs. duplicar draw calls): decidir após a análise da seção 5. Cuidar de oclusão (queries), HUD/efeitos, sombras/mapas dependentes da câmera, culling por frustum.
- Estado D3D12 do recurso desembrulhado; fences sem espera de CPU (ring) para reduzir custo.
- Escala do mundo (1 u ≈ 1 cm?), conforto (bob/shake, insanidade), cutscenes que movem a câmera, menus/inventário/diário em painel curvo (`XR_KHR_composition_layer_cylinder`), vídeos, tela de loading.
- Segurança de patch: nunca executar `Scripts\*.bat` (pacotes .hfs); não sobrescrever arquivos do jogo sem backup; desinstalar = apagar `Engine\scripts\cocvr.asi`.
