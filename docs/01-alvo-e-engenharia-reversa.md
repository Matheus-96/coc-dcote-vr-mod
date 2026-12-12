# Alvo e engenharia reversa

Texto migrado do AGENTS.md original em 2026-12-11. Marcação de confiança: sem marca = observado; **[web]** = fonte externa não testada; **[hipótese]** = a confirmar.

## O alvo

| Item | Valor |
|---|---|
| Pasta | `C:\GOG Games\Call of Cthulhu - DCotE` (~1,9 GB) |
| Executável | `Engine\CoCMainWin32.exe`, 2.961.408 bytes, build 2006-02-17, GOG 1.0(A) |
| SHA-1 | `84AD74871D8F1BCB3B647271E08963C7B24B48A6` (o mesmo suportado pelo patch HD da comunidade) |
| SHA-256 | `f562e71e050565775f3bcf0ddbcec07fdac0deda4491ef98c956437ab61b13fe` |
| Formato | PE32 x86, base fixa `0x400000`, sem ASLR, sem Large Address Aware (limite de 2 GB), imports legíveis (não aparenta estar empacotado) |
| Gráficos | Direct3D 9 (`Direct3DCreate9`, chamado em `0x457df2`) + `d3dx9_28.dll`; matrizes **right-handed** |
| Input | DirectInput8. Sem import de XInput |
| Áudio | FMOD Ex (`Engine\fmodex.dll`) |
| Engine | Proprietária da Headfirst ("Hfe"/"CoC"). Strings de assert preservam nomes dos `.cpp` originais (ex.: `d:\projects\cocdcote\...`) |
| Shaders | Pré-compilados em `Resources\PC\SHADERS\` (`.vso`/`.pso`) |
| Config | Registro `HKCU\Software\Bethesda Softworks\Call Of Cthulhu DCoTE`; XML padrão embutido no exe (`WinWindowed`, `WinWidth`, `WinHeight`, `FpsCounter`…) |
| Saves | `Documentos\Bethesda\Call of Cthulhu` (pasta ainda não existe: o jogo provavelmente nunca foi aberto **[hipótese]**) |

### Outras pastas

- `Engine\` — exe, launcher (`CoCDCoTELauncher.exe`), DLLs, `readme.txt`, `device.txt` (detecção de GPU).
- `Development\` — animações (`.anm`, inclusive `PlayerCamera\*.anm` = balanço de câmera), dados de IA (`.AI1-3`), `pcvideo\*.wmv`.
- `IoTables\` — curvas em binário: `Camera\` (shake), `Player\` (waver de mira, sticks), `Weapons\Recoil.iot`. Candidatas a ajuste de conforto sem tocar em código.
- `Backgrounds\`, `Resources\`, `Fonts\`, `MainMenu\`, `Pc Sound\`.

## Engenharia reversa já feita

### Classe `HfeCamera` (vtable `0x62f2ac`, fonte `.\HfeCamera.cpp`)

| Função | Papel |
|---|---|
| `0x435350` | Construtor. Aloca 3 matrizes 4x4, FOV inicial vindo de `FUN_004b1b80()+0x5d8`, aspect fixo `0x3fa9aca5` (≈1,3256) |
| `0x4347c0` | `thiscall SetProjection(float fovGraus, float aspect)`. Chama `D3DXMatrixPerspectiveFovRH` (near = 8,0; far = campo `+0x164`) e **recalcula os planos de frustum** |
| `0x434ca0` | Atualiza a view: se há nó anexado (`+0x120`), copia posição/orientação dele; chama `D3DXMatrixLookAtRH(pos, pos + forward*1000, up)`. Chamado de `0x434fd3` e `0x435045` |

Chamadores de `0x4347c0`: `0x4352ca`, `0x435519`, `0x435566`, `0x51f341`, `0x51f3c2`, `0x5d7f0e` (ainda não analisados).

| Offset | Campo |
|---|---|
| `+0x04` | posição (vec3) |
| `+0x10` | forward (vec3) |
| `+0x28` | up (vec3) |
| `+0x48` | FOV em graus |
| `+0x4C` | aspect |
| `+0x50`–`+0x8C` | 4 planos de frustum |
| `+0x110` | ponteiro da matriz de projeção |
| `+0x114` | ponteiro da matriz de view |
| `+0x118` | terceira matriz (uso não identificado) |
| `+0x120` | nó de cena anexado |
| `+0x164` | far plane (50000,0 no construtor) |

Esses dois pontos (`0x4347c0` e `0x434ca0`) são o gancho natural para head tracking, offset por olho e projeção assimétrica.

`0x5df3a0` também chama Perspective/Ortho + LookAt, mas com aspect 1,0 e saída em planos: parece ser frustum de luz/sombra, não a câmera do jogador **[hipótese]**.

### Pontos de interesse ainda não analisados (achados por string)

- Render: `HfeDirect3DDevice.cpp`, `HfeDirect3DRenderer.cpp`, `HfeScene.cpp` — achar a função "renderiza a cena" para chamá-la duas vezes.
- FOV: `CoCPlayerFovManager.cpp`, função de script `VM_FUNCTION_SETFOVOVERRIDE`.
- Efeitos de tela (problemáticos em estéreo): `HfePostEffect*.cpp` (HDR, DeepOneVision), `CoCSceneObjectScreenEffect.cpp`, veneno, sangue, chuva, `CoCInsanityEffect*.cpp`.
- HUD/menus: `HfeSceneObjectGui.cpp`, `HfeD3DScreenPolyRenderer.cpp`, `CoCMenu*.cpp`.
- Conforto: `CoCCameraShake*.cpp`, `CoCPlayerCameraAnimation.cpp`, `VM_FUNCTION_ENABLECAMERACHANGESINCUTSCENES`.
- Mãos/armas: `CoCPlayerArms*.cpp`, `CoCPlayerArmIK.cpp` (há IK de braço na engine).


## Confirmado em execução (cocvr.log, 2026-12-11, exe GOG 1.0(A) + patch HD 1.3)

| Fato | Evidência |
|---|---|
| **`0x434ca0` (`UpdateView`) é o gancho da câmera do jogador** | Em gameplay dispara 60x/s; no menu não dispara. (A primeira rodada de log foi feita ainda no menu) |
| Câmeras | 2 instâncias de `HfeCamera` chamam `SetProjection`. A do jogador/cena tem `node` (`+0x120`) ≠ 0, `SetProjection` 60x/s e `UpdateView` 60x/s. A outra só 1x (provavelmente menu/inventário 3D) |
| FOV | **55° vertical**, aspect 1,7778 (com Widescreen Fix), near 8,0, far 50000 |
| Sistema de coordenadas | **Z para cima**, mão direita. `up` = (0,0,1) |
| Matriz de view | **Exatamente `D3DXMatrixLookAtRH(pos, pos+fwd*1000, up)`**, layout D3D (linhas = [x.x y.x z.x 0]…, translação na linha 3). Conferido numericamente contra uma amostra do log |
| Campos | `+0x04` pos, `+0x10` forward, `+0x28` up são atualizados a partir do nó antes do LookAt. `*(cam+0x114)` → matriz de view; `*(cam+0x110)` → projeção |
| Escala | Altura do olho em pé ≈ 180 unidades; sugere **1 unidade ≈ 1 cm** **[hipótese]** |
| Projeção | `[1.081 0 0 0; 0 1.921 0 0; 0 0 -1 -1; 0 0 -8.001 0]` — D3DXMatrixPerspectiveFovRH com far muito grande |

Consequência para o plano: head tracking = pós-processar a view depois do `UpdateView` original (compor a rotação da cabeça sobre `fwd/up` e recalcular a matriz), e substituir a projeção por olho. Os planos de frustum (`+0x50`) vêm da projeção em `SetProjection` e precisam acompanhar o FOV do headset.


## Render de gameplay (fase 2c; detalhes em `08-discovery.md` §5)
| Endereço | Nome (nosso) | O que é |
|---|---|---|
| `0x58eb30` | `RenderFrame` | chama `Scene_Render(dev)` + `0x5dbac0` + `0x5da510` |
| `0x45b1e0` | `HfeScene::Render(dev)` (thiscall) | seta VIEW/PROJ, passada de texturas dinâmicas, laço de objetos (virtual +8) |
| `0x425490` | `Dev_SetTransform(type, m)` (thiscall) | cache de estado; 2=VIEW, 3=PROJ |
| `0x434f70` / `0x434fa0` | `Camera_GetViewMatrix` / `Camera_GetProjMatrix` | `camera+0x114` / (`+0x110` [hipótese]) |
| `0x49b070` | `Characters_UpdateDynTextures` | 0 draws; Begin/EndScene próprios |
| `0x5d4cb7…0x5d4dc3` | `WorldObject_Render` (Ghidra não definiu função) | `BeginScene`, ≈585 draws, `EndScene`, chama Present |
| `0x401410` | `Dev_BeginScene` | wrapper com lock |
| `0x457040` | `Dev_Present` | wrapper com mutex/lost-device |
| `0x4b7450` | `LoadingScreen_Render` | só loading |

## Estéreo (fase 4; disassembly, ver `07-diario.md`)
| Endereço | Convenção | Uso no mod |
|---|---|---|
| `0x45b1e0` `HfeScene::Render` | thiscall(cena, dev engine), `ret 4`; câmera em `cena+0x10` | desenhado 2×, uma por olho |
| `0x457040` `Dev_Present` | thiscall, 4 args, `ret 10h`; device D3D9 em `this+0x68`; zera caches de estado depois do Present | captura por olho; pulado na 1ª passada |
| `0x49b070` `Characters_UpdateDynTextures` | thiscall, 2 args, `ret 8`; retorno ignorado | pulado na 2ª passada |
| `0x4be240` | cdecl(`D3DGAMMARAMP*`): converte bytes→16 bits no próprio buffer; chamado antes das 4 chamadas de `SetGammaRamp` (`0x4be480/510/5f0/920`) | captura a rampa |
| `0x8b2d78` (byte) | água `0x5d8600` alterna 1 = texturas de reflexo / 0 = superfície a cada chamada | restaurado antes do 2º olho |
| `0x434c30` | planos do frustum em espaço de mundo → `cam+0xb0..0xef` (de `cam+0x50..` e da inversa da view) | chamado por olho |
| `cam+0x11c` | setor atual, recalculado no render a partir de `cam+4` | — |
| `0x45dc20` | objeto de cena `Clear` (vtable `+0xAC`) | — |
| `0x5d4da0` / `0x5d4d10` / `0x5d4ca0` | objetos de cena BeginScene / EndScene / Present (vtables `0x6a5c10`/`0x6a5c04`/`0x6a5bf8`) | — |
| `0x5d48a0` → `0x5dcda0` → `0x477fa0` | render do mundo (usa os getters de view/proj; copia planos via `0x59c8a0`) | — |
| `0x5d7e80…0x5d80fc` | câmera espelhada da água: `SetProjection(fov−1,5, 1,3256)` | — |

## Entrada (fase 5; análise estática, 2026-12-11)
Dois `IDirectInput8` próprios, um por device: teclado `HfDX8DeviceKeyboard` (`0x5684e0`; `SetCooperativeLevel` 6 = NONEXCLUSIVE|BACKGROUND) e mouse `HfDX8DeviceMouse` (`0x40c910`; 5 = EXCLUSIVE|FOREGROUND). Sem joystick no PC. Caminho de leitura (state/buffered) a confirmar no log (`Controles: leituras/s`).

| Endereço | O quê |
|---|---|
| `0x642298` | Tabela padrão de teclas (29 × 17 bytes), copiada para `0x79f0f0` na inicialização (`0x624890`) |
| `0x79f0f0` | Tabela viva. Entrada: `+0` id (int), `+4` device (1 = teclado / 0 = mouse), `+5` código (DIK, ou mouse: 6 = botão esq. [hipótese], 7 = dir.), `+9` flags (0x1000 apertou, 0x3000 segurando, 0x4000 soltou), `+0xd` mensagem (short) |
| `0x4c3b50` | Troca as teclas de duas ações (menu de controles) |
| `0x4c3f50` | Busca por id → device + código |
| `0x6c7ffc` (byte) | Cursor do jogo visível; gravado por `0x4016b0` a partir de `0x417e90`. **Fica com o último valor fora dos menus** (não serve sozinho) |
| `0x417e90` | Gerenciador de mouse dos menus (`Win32_MouseManager.cpp`; hit-test dos itens em `0x417cf0`), 60/s no menu principal. Prólogo `a1 90 88 6c 00 83 ec 08 83 f8 01 56 73 04 33 f6` |
| `0x6ba3e4…` | Nomes `GIMSG_*` em registros de 72 bytes (flags, id, nome[64]); ids de `0x190` (FORWARDS) a `0x1b6` e `0x253` (LOOKSTRAFE) |

Padrões (id: tecla → mensagem): 0 W → FORWARDS; 1 X → BACKWARDS; 2 A / 3 D → STRAFE; 4 S → ACTION (usar); 7 Z → `0x25d`; 9 C → TOGGLECROUCH; 10 Espaço → JUMP; 12/13 mouse 7 aperta/solta → AIMWEAPON/`0x19c`; 14/15 mouse 6 segura/solta → FIREWEAPON/FIRERELEASE; 16 R → RELOAD; 17 I → `0x24a`; 18 H → `0x249`; 19 Backspace → `0x236`; 20 Shift apertou → `0x20e`; 21/22 Q/E → LEANLEFT/RIGHT; 23 F → LOOKSTRAFE; 24 Shift segurando → `0x254`; 25–32 teclas 1–8 → `0x255…0x25c`. Mensagens acima de `0x1b6` sem nome: função **[hipótese]** até ver a tela de controles. Esc não está na tabela (fixo).
