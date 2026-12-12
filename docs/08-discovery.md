# Discovery — o que foi descoberto até agora

Consolidação das descobertas técnicas (estado em 2026-12-11, até a fase 5). Confiança: sem marca = observado em execução/RE; **[web]** = fonte externa não testada; **[hipótese]** = a confirmar. Detalhes cronológicos em `07-diario.md`; endereços de RE em `01-alvo-e-engenharia-reversa.md`.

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

## 5. Mapa de render (fase 2c — análise concluída, 2026-12-11)
**Nota**: a primeira captura era da tela de loading (`FUN_004b7450`, string `CoCStateGameLoadingScreen.cpp`), descartada. Abaixo, o que vale para **gameplay**, medido com traço de eventos após 600 frames estáveis (3 frames idênticos).

### Sequência por frame (observada)
`SP(cam,55) UV(cam)` → `BeginScene/EndScene [0 draws]` → `BeginScene/EndScene [≈585 draws]` → `Present`. (Um 3º `BeginScene` aparece dentro do `Present` e é interno do d3d9on12: ignorar.) `SetProjection` + `UpdateView` rodam **antes** de qualquer BeginScene, uma vez por frame, mesma câmera `0x04470E64`.

### Cadeia de chamadas (offsets = endereço − 0x400000 já somado; endereços absolutos)
`FUN_0058eb30` (render de um frame; `if (this[4]==0)`: obtém device `FUN_00401290`, chama `FUN_0045b1e0(dev)`, depois `FUN_005dbac0`, `FUN_005da510`) → **`FUN_0045b1e0(dev)`** = render de `HfeScene` (`.\HfeScene.cpp`), `thiscall` com `this`=cena:
1. `FUN_00425490(2, FUN_00434f70())` e `FUN_00425490(3, FUN_00434fa0())` com a câmera da cena (`this+0x10`): **SetTransform(VIEW=2, PROJECTION=3)** a partir de `camera+0x114` (matriz view) e do ponteiro de projeção (`FUN_00434fa0`, `camera+0x110` **[hipótese]**).
2. `FUN_0049b070(dev, this+0xc)` — passada 1 (**0 draws**): monta/atualiza texturas dinâmicas de personagens animados (`CoCAnimatedCharacter.h`, partes danificadas, até 8 slots; Begin/EndScene próprios sobre render-target) — **não é a cena**.
3. Laço sobre os objetos da cena (`FUN_00478bc0`, `HfeScene.cpp`): para cada objeto visível (`FUN_0045db20`), chama o método virtual `vtable+8(dev, this+0xc)`. **Correção (fase 4)**: `BeginScene`, `EndScene` e `Present` são três objetos **separados** da lista (`0x5d4da0`, `0x5d4d10`, `0x5d4ca0` → `FUN_00457040`); o mundo é outro objeto (`0x5d48a0`), assim como `Clear` (`0x45dc20`), água (`0x5d8600`) e pós-efeitos (`0x45c040`). O "objeto do mundo que chama Present" era a leitura errada da pilha.

### Peças de infraestrutura confirmadas
- `FUN_00425490(int type, float* m4x4)` = **`SetTransform` do wrapper de device da engine** (`HfeDirect3DDevice.inl`): copia 64 bytes para o cache de estado (`this+0x8cc+type*0x40`, tipos 0..9, bit 0x100 = segundo banco) e marca sujo. O device só é atualizado depois, ao desenhar. **É o ponto ideal de interceptação** para trocar VIEW/PROJECTION por olho.
- `FUN_00401410` = wrapper de `BeginScene` (lock `FUN_00456230/50` + `vtable+0xA4`); `FUN_00457040` = wrapper de `Present` (mutex, `D3DERR_DEVICELOST`, zera caches de estado).
- `FUN_004b6370` (ret `0x4b63ea`) é despacho de mensagens/eventos no meio da pilha (não é render); `FUN_00568250`, `FUN_004b54c0` idem.

### Implicações para o estéreo (fase 4)
- **Ponto de reentrada**: `FUN_0045b1e0(dev)` (this = cena). Dá para chamá-la duas vezes por frame, uma por olho, entre SetProjection/UpdateView e o Present, trocando VIEW/PROJ via hook de `FUN_00425490` (ou escrevendo em `camera+0x110/0x114`). Hook de `FUN_0045b1e0` com chamada dupla evita duplicar draw calls.
- **Cuidados**: (a) o objeto do mundo chama `Present` por dentro → o 2º render do mesmo frame **não pode** chamar o Present de novo (precisa neutralizar `FUN_00457040` na 1ª passada ou fazer o Present só no fim); (b) a passada 1 (texturas dinâmicas de personagens) deve rodar uma vez só; (c) ≈585 draws × 2 → custo de CPU do jogo duplica na parte de desenho (medir); (d) os planos do frustum (culling) são por câmera: o culling por olho precisa de frustum que cubra ambos (ou usar o da cabeça com margem).
- **Alternativa se (a) for inviável**: proxy D3D9 que duplica draw calls por olho (rota B das decisões).

## 7. Controles Touch (fase 5, concluída e testada em 2026-12-11)
- **Entrada do jogo**: só DirectInput8, um `IDirectInput8` por device: teclado (`NONEXCLUSIVE|BACKGROUND`) e mouse (`EXCLUSIVE|FOREGROUND`: a janela do jogo precisa ter foco). Os dois leem por `GetDeviceState` (mesma função), 60/s, inclusive nos menus. Sem joystick no PC.
- **Ações**: tabela de teclas viva em `0x79f0f0` (29 × 17 bytes; padrões em `0x642298`); `bN` no ini resolve a ação N para a tecla/botão atual. Padrão do jogo: W/X/A/D andar, **S usar**, C agachar, Espaço pular, R recarregar, Q/E inclinar, mouse esq. atirar / dir. mirar. Ver `01`, seção "Entrada".
- **Arquitetura** (`src/cocvr/input.cpp`): IAT `DirectInput8Create` → `CreateDevice` → hook de `GetDeviceState`/`GetDeviceData`; soma ao que o device real devolveu (teclado/mouse físicos continuam). Ações OpenXR (`oculus/touch_controller`) lidas pela thread XR a cada frame do headset, com contador de toques (toque curto não se perde entre leituras). Sem foco (painel do VD) = tudo solto.
- **Giro**: deslocamento de mouse; **≈22,7 contagens/grau** (medido, autocalibrado pelo yaw do corpo em `0x53f4d0`). Em trechos de abertura o jogo não deixa girar (0° por 400 contagens).
- **Detectar menu é difícil**: pausa/inventário rodam com a câmera do jogador atualizando (`UpdateView` não para). O cursor (`0x6c7ffc`) é gravado por `0x417e90`, que roda 60/s **também no jogo**, e liga quando a tela de menu ≠ "BLANK" (`0x40e490`), o que pisca 1–2 frames com avisos. Solução: modo do analógico direito só troca após 0,15 s estável, e cada botão trava o destino do aperto até soltar.
- **Cursor no headset**: o jogo o desenha em `0x404f40` dentro de `Dev_Present`, depois da captura estéreo; com menu ativo o mod chama `0x404f40` antes de capturar.
- **Conforto medido**: balanço vertical ao andar 0,4–2,2 u rms (≈1–2 cm); tremores/insanidade sem queixa. Vinheta (quad preso à cabeça, `XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT`) e `BobFilterMs` ficam opcionais.
- **Chaves do ini**: `[VR] BobFilterMs`; `[Controls] Enable, A, B, X, Y, LTrig, RTrig, LGrip, RGrip, LStick, RStick, RStickUp, RStickDown, Deadzone, TurnMode, TurnSpeed, SnapDeg, TurnCountsPerDeg, TurnAutoCalib, CursorSpeed, Vignette, VignetteOnMove` (comentadas no `cocvr.ini`).

## 6. Riscos e incógnitas abertas
- Técnica de estéreo (re-render da cena vs. duplicar draw calls): decidir após a análise da seção 5. Cuidar de oclusão (queries), HUD/efeitos, sombras/mapas dependentes da câmera, culling por frustum.
- Estado D3D12 do recurso desembrulhado; fences sem espera de CPU (ring) para reduzir custo.
- Escala do mundo (1 u ≈ 1 cm?), conforto (bob/shake, insanidade), cutscenes que movem a câmera, menus/inventário/diário em painel curvo (`XR_KHR_composition_layer_cylinder`), vídeos, tela de loading.
- Segurança de patch: nunca executar `Scripts\*.bat` (pacotes .hfs); não sobrescrever arquivos do jogo sem backup; desinstalar = apagar `Engine\scripts\cocvr.asi`.
