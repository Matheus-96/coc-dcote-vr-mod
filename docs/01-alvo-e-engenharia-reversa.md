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

## Visibilidade dos objetos do mundo (Qp-B; análise estática, 2026-12-15)
| Endereço | Convenção | O quê |
|---|---|---|
| `0x59c8a0` | thiscall(ECX = destino, cam) | copia `cam+0xb0` (0x18 dwords: planos do mundo de `0x434c30`) para o destino; chamado com ECX = `0x8a90a8` por `0x477fa0` e `0x45d290` |
| `0x8a90a8` | global | planos do frustum em espaço de mundo usados pela coleta |
| `0x477fa0` | thiscall, `ret 0x10` | render do mundo: copia os planos, chama a coleta e desenha as listas |
| `0x477a70` | thiscall(`setores`, `cam`, `listas`), `ret 0xc`; único chamador `0x477fa0` | **coleta**: percorre os objetos (`*this`, passo `0x34`, habilitado pelo bitset `this[0x1c]`), pula setor não visível (`+0x2c`, 10 bits, contra o bitset `setores`), esfera pelo virtual `+4` do objeto (`x y z r`), teste do frustum, depois o **corte por tamanho do próprio jogo**: `atan(r/d)·57,3 / 0x4352e0() < 0,0017` (`[0x631ccc]`) descarta. Tipo = `(obj[0x2f] >> 2) & 7` escolhe a lista (`0x474390` ou `0x474410` com a distância) |
| `0x59c8c0` | thiscall(ECX = `0x8a90a8`; `centro*`, `raio`, `cache*`), `ret 0xc`, resultado em AL; único chamador `0x477a70` (chamada em `0x477b6a`) | esfera contra 4 planos; `cache` = objeto + 4, byte com o plano que falhou da última vez (começa por ele) |

O `cocvr` (`cull.cpp`) engancha a entrada de `0x477a70` (guarda `cam+4`) e troca o `call` de `0x477b6a` por um teste que chama o original e corta pela distância.

## Entrada (fase 5; análise estática, 2026-12-11)
Dois `IDirectInput8` próprios, um por device: teclado `HfDX8DeviceKeyboard` (`0x5684e0`; `SetCooperativeLevel` 6 = NONEXCLUSIVE|BACKGROUND) e mouse `HfDX8DeviceMouse` (`0x40c910`; 5 = EXCLUSIVE|FOREGROUND). Sem joystick no PC. Leitura: os dois devices só por `GetDeviceState` (mesma função do dinput8), 60/s, inclusive nos menus; `GetDeviceData` nunca é chamado (medido).

| Endereço | O quê |
|---|---|
| `0x642298` | Tabela padrão de teclas (29 × 17 bytes), copiada para `0x79f0f0` na inicialização (`0x624890`) |
| `0x79f0f0` | Tabela viva. Entrada: `+0` id (int), `+4` device (1 = teclado / 0 = mouse), `+5` código (DIK, ou mouse: 6 = botão esq., 7 = dir.; confirmado no headset), `+9` flags (0x1000 apertou, 0x3000 segurando, 0x4000 soltou), `+0xd` mensagem (short) |
| `0x4c3b50` | Troca as teclas de duas ações (menu de controles) |
| `0x4c3f50` | Busca por id → device + código |
| `0x6c7ffc` (byte) | Cursor do jogo visível; gravado por `0x4016b0` a partir de `0x417e90`. **Fica com o último valor fora dos menus** (não serve sozinho) |
| `0x417e90` | Gerenciador de mouse dos menus (`Win32_MouseManager.cpp`; hit-test dos itens em `0x417cf0`), 60/s no menu principal. Prólogo `a1 90 88 6c 00 83 ec 08 83 f8 01 56 73 04 33 f6` |
| `0x40e490` | thiscall(menu): verdadeiro se a tela de menu atual **não** é `"BLANK"`; é a condição que liga o cursor em `0x417e90`. No jogo pisca por 1–2 frames com avisos/telas 2D |
| `0x4b6cf0` | `DAT_0079ccb4 != 0`; com ele ligado `0x417e90` não mostra o cursor |
| `0x404f40` | cdecl(wrapper do device): desenha o cursor se `0x6c7ffc`; antes disso, se `0x6c7ff8 != 0`, desenha essa imagem única e zera o ponteiro. Chamado só por `Dev_Present` (`0x457054`), **depois** da captura estéreo dos olhos |
| `0x6c7ff8` (dword) | Imagem única pendente consumida por `0x404f40` |
| `0x4b30f0` | Atualização por quadro do jogo (chama o mouse dos menus por último, em `0x4b322b`). Ordem do cursor, confirmada nos bytes: `0x40c9d0` lê a posição do dispositivo de mouse (`+0x240/+0x244`) → soma o mouse → `0x4016d0` limita → `0x40c9f0` grava no dispositivo → `0x417cd0` → `0x417e90` |
| `0x4016d0` | cdecl(`int* x`, `int* y`): limita ao viewport (`0x401470`, device `0x6c7ff0`+`0x890..`: x, y, largura, altura) e grava em `0x6c8004/0x6c8008` (posição que o cursor desenhado usa [hipótese]). Único chamador `0x4b30f0`. **Gancho do cursor pelo controle**: trocar `*x,*y` depois do original leva o ponto aos passos seguintes |
| `0x417cd0` | cdecl(x, y): grava a posição do cursor em pixels em `0x6c889c/0x6c88a0` (único chamador `0x4b30f0`) |
| `0x417de0` | Se a posição ou os botões (`0x6c88ac/ad`) mudaram, normaliza para `0x6c88b4/0x6c88b8` = x/largura, y/altura (via `0x401730`) e liga `0x6c88b0` |
| `0x6ba3e4…` | Nomes `GIMSG_*` em registros de 72 bytes (flags, id, nome[64]); ids de `0x190` (FORWARDS) a `0x1b6` e `0x253` (LOOKSTRAFE) |

Padrões (id: tecla → mensagem): 0 W → FORWARDS; 1 X → BACKWARDS; 2 A / 3 D → STRAFE; 4 S → ACTION (usar); 7 Z → `0x25d`; 9 C → TOGGLECROUCH; 10 Espaço → JUMP; 12/13 mouse 7 aperta/solta → AIMWEAPON/`0x19c`; 14/15 mouse 6 segura/solta → FIREWEAPON/FIRERELEASE; 16 R → RELOAD; 17 I → `0x24a`; 18 H → `0x249`; 19 Backspace → `0x236`; 20 Shift apertou → `0x20e`; 21/22 Q/E → LEANLEFT/RIGHT; 23 F → LOOKSTRAFE; 24 Shift segurando → `0x254`; 25–32 teclas 1–8 → `0x255…0x25c`. Mensagens acima de `0x1b6` sem nome: função **[hipótese]** até ver a tela de controles. Esc não está na tabela (fixo).

## Braços do jogador, nós de cena e tiro (fase 7; análise estática, 2026-12-11)
Só análise estática (REA/Ghidra). Nada medido em execução; o que falta medir está na fase 7a do `09-roadmap.md`. `[hipótese]` marca o que não foi confirmado no código.

**Fonte de câmera do jogador** (o objeto em `cam+0x120`; o do jogador é `*(0x7ab000+4)`, singleton `0x7ab000` via `0x53a680`): `+0x00` forward, `+0x0c` posição, `+0x30` matriz de mundo, composta em `0x435e60` = base `+0x74` × camadas `+0xb4…+0x274` (animação/balanço de câmera, flags `+0x70` bits 0x20/0x400).

**HfeNode** (nó do grafo de cena: ossos, raiz dos braços, marcadores da arma). Registro empacotado de `0x6d` bytes em `root+4+idx*0x6d` (máx. `0x23f0`; raiz corrente `DAT_008a6768`; registro singleton `0x7ae810`, getter `0x564060`, busca por ID `0x562db0`).

| Offset | Campo |
|---|---|
| `+0x00` | u16 flags: `0x1000` local sujo; `0x4` **escondido**; `0x8` escondido por herança (pai com `0x4`/`0x8`); `0x10` ignora o escondido do pai; `0x2` herda o mundo do pai sem multiplicar (conferido em `0x564c80`, 2026-12-12) |
| `+0x02` / `+0x04` / `+0x06` | u16 pai (`0xFFFF` = nenhum) / primeiro filho / próximo irmão |
| `+0x08` | u16 ID |
| `+0x0a` / `+0x1a` / `+0x26` | quaternion local (x,y,z,w) / translação local / escala |
| `+0x2a` | matriz de mundo 4x4 row-major (translação em `+0x5a`) = local × mundo do pai |

| Função (thiscall, ECX = HfeNode*) | O que faz |
|---|---|
| `0x564110(float pos[3])` | grava translação local, marca sujo |
| `0x564170(float quat[4])` | grava quaternion local, marca sujo |
| `0x564c80(char force)` | recalcula o mundo e propaga aos filhos (`0x564250`). Prólogo `83 ec 40 53 8b d9 66 8b 03 66 0f b6 4c 24 48 25` |
| `0x5647d0(char on)` | 1 = esconde (liga o bit `0x4`), 0 = mostra |
| `0x5641f0()` | devolve o pai |

Matemática: `0x536dd0(out,a,b)` multiplica (cdecl); `0x536cb0` matriz → quaternion; `0x537200` quaternion de eixo+ângulo.

**Classes dos braços**

| Endereço | O quê |
|---|---|
| `0x542700` | ctor `CoCPlayerArms` (8 bytes: `+0` ArmIK, `+4` ArmsMain) |
| `0x542850` | `CoCPlayerArms::Update` (thiscall, sem args): `ArmIK::Update` (`0x53c0d0`) e tail-jmp para `ArmsMain::Update` (`0x544da0`). Chamado por `CoCPlayer::Update` (`0x53a9d0`) quando `(*(0x4b1b80())+0x630) != 0`. Prólogo `56 8b f1 8b 0e e8 76 98 ff ff 8b 4e 04 5e e9 3d`. **Melhor ponto de gancho** para gravar os ossos depois da animação |
| `0x544bb0` | ctor `CoCPlayerArmsMain` (0x618 bytes, vtable `0x695b38`; base ctor `0x54a430`, vtable `0x696058`). Campos: `+0x0c` máquina de estados, `+0x10` HfeNode* raiz dos braços, `+0x95` bool [hipótese: ativo/visível], `+0xa0/+0xa4` arma atual/anterior, `+0xa8 +0xe8 +0x128 +0x168 +0x1a8` 5 matrizes de deslocamento [hipótese: balanço/tremor/recuo], `+0x394` flag "posicionar raiz" |
| `0x544820` | Posiciona a raiz dos braços (thiscall). Posição = câmera `+0xc` + offsets na base da câmera (`0x543410`, balanço `0x549890`/`0x545010`); rotação = A8·E8·128·**Mcam(+0x30)**·168·1A8, suavizada opcionalmente (`0x543760`, global `0x7ab6b0`). Variante sem suavização `0x544730`. Prólogo `81 ec a0 00 00 00 56 8b f1 80 be 94 03 00 00 00` |
| `0x544e20(char)` | Argumento 1 = **esconde** a raiz dos braços, 0 = reposiciona e mostra (bit `0x4`); chamado por `0x524a10(char)` |
| `0x550940` | Getter do animador dos braços (singleton `0x7ac160`: `+4` mixer, `+0x1e8` nó raiz = nó ID 1 do registro `0x7ae810`). Animações em `Development\ArmAnims\<Arma>\*.anm` (inclui **`NoWeapon`**); os `.anm` indexam ossos por número |
| `0x53bec0` | ctor `CoCPlayerArmIK` (0x11c bytes, vtable `0x6953d8`). Só para as animações de **alcançar objeto** (`CoCActionNodeReach`: `IkPushButton`, `IkTwistKnob`, `IkPickup`, `IkGrabWheel`, `IkPressBig`, `IkSlideBolt`, `IkCling`). Um braço, dois ossos pela lei dos cossenos (`0x53b9d0`), alcance limitado a [0,25·(L1+L2), L1+L2]; nós da cadeia em `+0x18/+0x20/+0x28` [hipótese: ombro/cotovelo/mão] |

**Desenho**: skinning na GPU (`Skinning_{1..4}bones*`, `HfeTriShapeMovableSkinned`). `0x4729c0` monta a paleta (bindOffset × `*ppMatrices[osso]`, 4x3, constantes do vertex shader a partir de `c9`, até 25 ossos) e desenha. `ppMatrices` apontaria para `node+0x2a` [hipótese forte]. Serve só para diagnóstico, não para escrever.

**Tiro** (`CoCWeaponBallistics`): `+0x28` nó `BarrelStart`, `+0x30` nó `BarrelTarget`. `0x4ea870` (thiscall, arg char): direção = normalize(Target − Start), desvio opcional `0x4ea310`. `0x4ea5d0`: origem = posição de BarrelStart, depois projetada num plano do jogador (`0x441d30`). **A direção vem da arma, não da câmera.** Que o tiro do jogador passe por aqui é [hipótese]; também não se sabe se a arma é filha do osso da mão.

Esqueleto Biped (`Bip01 … Clavicle/UpperArm/Forearm/Hand/Finger*`, marcadores `*WEAPONR/*WEAPONL`) visto nos `.xbd` de personagens (`Resources\Xbox`); o modelo dos braços de gameplay e a lista de ossos dele **não** foram isolados.

## Interação e portas (fases 7d/7e, 2026-12-12)
Análise estática (REA/Ghidra), com os pontos marcados como medidos confirmados pela sonda. `[hipótese]` = inferido, não confirmado. Roteiro de implementação: `10-interacao-portas.md`.

**Seleção do alvo do "usar"** (`CoCActionNodeManager`): `+0x04` listas por setor (cada uma `0x108` bytes: até 64 ponteiros e a contagem em `+0x100`), `+0x08` quantidade de listas.

| Endereço | O quê |
|---|---|
| `0x53d590` | Registra um nó de ação (thiscall, arg = nó) |
| `0x53d600` | Atualiza os nós e os move de lista quando mudam de setor |
| `0x53d700` | **Escolhe o alvo**: thiscall(`float pos[3]`, setor, char modo item, id do item, último arg só repassado a `0x53d090`); devolve o nó de maior pontuação ou 0. Chamado por `0x53dae0`, `0x53db40`, `0x53db60` |
| `0x53cd90` | Pontua um nó: rejeita se o cosseno entre a direção do olhar e a direção até o nó for menor que o limite (`nó+0xc8`, ou 0,3 conforme `*(0x4b1b80())+0x78`); soma proximidade (zera em 1000 u) e distância ao centro da tela |
| `0x53dae0` | Executa: escolhe, obtém um objeto pelo virtual `+0x24` do nó e chama o virtual `+0x18` dele [hipótese: a ação]; depois aplica o intervalo de `0x53ca10`. Chamado por `CoCPlayer::Update` (`0x53a9d0`) |
| `0x53db60` | Só consulta, com a posição do jogador; chamado por `0x4e1880` [hipótese: ícone do HUD] |
| `0x53db40` | Modo item (thiscall: pos, setor, id do item; repassa a `0x53d700` com modo 1); chamado por `0x429030` (thiscall, 1 arg, `ret 4`; id do item em `this+0x15c`) [hipótese: usar item do inventário]. O cone usa o olhar de `0x53e030` (frente de `PlayerMovement+0xa0`) |

**`CoCActionNode`**: `+0x04` ligado; `+0x30/+0x34/+0x38` limites de distância e `+0x3c` faixa atual (só 1 e 2 são acionáveis), calculada em `0x53c780`; `+0xa8` itens aceitos (até 4, contagem em `+0xb8`); `+0xc0/+0xc4` setores extras [hipótese]; `+0xc8` cosseno mínimo; `+0xcc` bloqueado até este instante. Virtual `+0x10` = posição no mundo, `+0x30` = setor.

**Portas**: classes `CoCDOBDoorSwing`, `DoorSwingBreakNormal`, `DoorSwingBreakMorph`, `DoorAnimated`, `DoorFake`, `DoorBolt`. `VM_FUNCTION_SETDOOROPENPLAYER` (`0x5f5e00`) chama o virtual `+0x50` (abrir) ou `+0x54` (fechar) [hipótese quanto ao nome].

| `CoCDOBDoorSwing` | O quê |
|---|---|
| `+0x84` | HfeNode raiz da porta |
| `+0x8c` / `+0x90` | HfeNodes marcadores, usados para calcular lado e largura da porta (da base `CoCDOBDoor`). Medido em 4 portas de girar: um de cada lado, a 31,5 u do plano dela, na altura e na largura da maçaneta; a linha entre os dois passa pela maçaneta |
| `+0xac` / `+0xb0` | nós de ação da própria porta, registrados em `0x4ffd40` (da base) [hipótese: um por lado] |
| `*(+0x24)+8` (byte) | trancada (medido: com 1, "usar" não muda estado nem giro; `0x4ffa20` recusa abrir). `DoorFake` também traz 1 e tem só o marcador A |
| `+0xa4` / `+0xa8` | estado atual / anterior (`0x4ffa20` copia um no outro). 0 = fechada, 1 = aberta, 2 = abrindo, 3 = fechando (medidos), 9 e 10 = invertida por bloqueio; os demais, a medir |
| `+0x164` | ponteiro para o tempo de abertura (float em `+8`); `+0x1c8` = instante inicial [hipótese] |
| `+0x188` / `+0x198` | quaternions de destino aberta (usado por `0x50c9b0`, abrir) / fechada (usado por `0x50cb50`, fechar) |
| `+0x1a8` / `+0x1b8` | quaternions de início e fim do movimento atual |
| `0x50c9b0` / `0x50cb50` | abrir / fechar (virtuais `+0x50` / `+0x54`; 2 args): definem início, fim e instante do movimento |
| `0x50d420` | thiscall(`quat*`, char sentido): aplica a rotação, testa com `0x50cc20` [hipótese: colisão] e, se bloqueada, desfaz e pede o estado oposto. **Candidata para a 7e** |
| `0x50d510` | Passo da animação: interpola pelo tempo e chama `0x50d420` |
| `0x50d690` | Ensaia o percurso inteiro em passos de 1/64 e restaura a rotação; devolve 1 se algo bloqueia |

Vtables: `0x6908b0` DoorSwing, `0x6910f8` SwingBreakNormal, `0x691210` SwingBreakMorph, `0x693d48` SwingBreak, `0x68ebb0` Door (base), `0x691048` DoorFake, `0x691700` DoorAnimated; nós de ação `0x69546c` (base, posição em `+0x88`) e `0x695bf0`.

**Medido em execução (2026-12-12)**: o ponto de ação `0x695bf0` da porta coincide com o marcador do lado dele e gira com ela. O cache `+0x88` só é refeito quando o jogo consulta o nó; a posição sempre certa é `*(nó+0xd0)+0x5a`. Gerenciador = objeto fixo `0x7ab2f0` (getter `0x53da20`). `0x53d700` só rodou ao apertar "usar" (nenhuma consulta contínua). Portas (`CoCDOBDoor*`) ficam em endereços **não múltiplos de 4**. Distâncias da porta: 90/250/170.

XML embutido: `UseReachArm` = 0, `DisableActionNodeDuration` = 0,3, `DefaultAdjustableRange` = 160, `ePlayerMovesDoor` = 600 e `ePlayerMovesDoorIntoNpc` = 300 (ruído para NPCs [hipótese]).

**Detalhes do "usar" (estático, 2026-12-12, lidos no código para a 7d)**:
- `0x53c780` (faixa; args distância, ligado): < `+0x30` → 1 (`+0x40` = 20), < `+0x34` → 2 (`+0x40` = 10), < `+0x38` → 3, senão 0; soma `+0x44` em `+0x40`. Virtual `+0x04` do nó; no nó de porta é `0x545f50` (soma mais 5).
- `0x53c450` (pronto): ligado (`+0x04`) e `+0xcc` vencido; ao vencer grava `+0xcc` = −1.
- `0x53dae0`: escolhe → virtual `+0x24` do nó devolve o objeto → virtual `+0x18` dele → `0x53ca10` grava `+0xcc` = agora + `cfg+0x6c`. `0x53a9d0` só o chama com `0x544ef0()+0x2b` ≠ 0 [hipótese: "usar" apertado]; a posição é x, y de `0x619220` e z de `0x53e180`.
- `0x53d700`, filtro por setor: aceita o nó se a lista dele é a do setor pedido, ou `+0x06` ≠ 0, ou `+0xc0`/`+0xc4` é o setor e `+0xa4` = 0. Setor fora do intervalo devolve 0 antes de `0x53d600`.
- `0x546130` (ação do nó de porta): com `+0xd4` ≠ 2 e faixa 1 ou 2, chama o virtual `+0x14`; com `+0xd4` = 2, faixa 2 leva o jogador até o ponto (`0x53e440`) [hipótese] e faixa 1 chama `0x542870`.
- Abrir (`0x50c9b0` → `0x4ffa20`; args char, ponteiro): copia a rotação atual da raiz para `+0x1a8` e o instante para `+0x1c8`; fechar (`0x50cb50`) também. O char = 0 guarda 1 em `+0x149` e faz o teste do virtual `+0x98`; o ponteiro vai para `+0xe0` (0 = ninguém) [hipótese: NPC que abre]. Com estado 1 ou 2, abrir só toca som; com 7, 9 ou 10, só volta a 2.

**Ciclo da porta (estático, 2026-12-12, lido para a 7e)**:
- `0x50d900` = Update da porta de girar: base `0x4ff320`, depois `0x50c8e0` (liga/desliga a colisão com o jogador) e `0x50d860`. A base chama, no estado 2, o virtual `+0x48` e, no 3, o `+0x4c` (`0x50d920`/`0x50d930` = passo `0x50d510` com 1/0); se devolver 1, vai para 1 ou 0 e dispara os avisos de fim (virtuais `+0x7c`/`+0x84`). Os estados 9 e 10 não têm caso: a porta fica parada até ser usada de novo.
- `0x50d510` (thiscall, char sentido, `ret 4`): `+0xbc` = agora; t = (`+0xbc` − `+0x1c8`) / tempo; interpola `+0x1a8` → `+0x1b8` com `0x5365c0` (pontas iguais = copia a primeira) e chama `0x50d420`.
- `0x4fdee0` (fechar, base): estado 3, ruído e avisos de início. `+0x149` = ação do jogador; com ela, o virtual `+0x98` (`0x50d820`) recusa se houver NPC no caminho (`NpcBlockingDoor.hfs`).
- **Porta movida pelo jogador** (`+0x149` = 1, posto por abrir/fechar com char 0): `0x4fead0` (virtual `+0x70`, a cada quadro nos estados 2 e 3) puxa o jogador para o ponto `+0x74` ou `+0x78` a 2 × a distância por segundo (`+0x150`: 0/1 = qual ponto, 2 = não puxa); `0x4fec30` marca `+0x156`, zera `+0x194` do controlador de movimento (o analógico deixa de mover, `0x5471e0`) e desliga o corpo físico da porta (`+0x157` → `0x4fe0a0`). `0x4febd0(segundos)`, chamada de dentro do abrir/fechar, trava do mesmo jeito com prazo em `+0xc4`, mas **não** marca `+0x156`; o sinal comum é `+0x157` = 0. Basta um quadro com `+0x149` = 0 para `0x4fead0` pôr `+0x150` em 2 e não puxar mais. `0x4fec70` desfaz. Com `+0x149` = 0 (NPC, script) nada disso ocorre.
- `0x564170(nó, quat)` grava a rotação local; `0x564c80(nó, 0)` refaz as matrizes dele e dos filhos.

## Movimento do jogador e andar físico (estático, 2026-12-12)
- `CoCPlayerMovement`: `0x541e30` Update → `0x53f4d0` (rotação) e `0x541660` (posição). A posição vem de uma pilha de controladores (`this+0x2c`, topo em `+0x20`); `0x5413d0` copia deles a posição (`+0x40`), olhos (`+0x64`) etc. Tipos: `PhysicsControlled`, `InputControlled`, `ConstrainToPlane`, `Interpolate(BySpeed)`, `Ladder`.
- `CoCPositionControllerPhysicsControlled`: vtable `0x695ca8`. Virtual `+0x3c` = `0x5471e0(float* vel, float* dir)`: velocidade desejada a partir do analógico × velocidade (`0x53f5c0`) × `+0x190`, `z = 0`; com `+0x194` = 0 devolve zero (porta puxando). Chamada só por `0x546e40` (virtual `+0x08`), que soma o resultado ao corpo físico com `0x4411a0` (`+0x34 += v`, marca `+0xaa`); a integração com colisão fica em `0x4538b0`/`0x455a80` [hipótese: limite de aceleração `+0x3d4`]. Unidade de `vel` (u/s ou u/quadro) **não verificada**: o log "Andar fisico" do teste decide.

## Cutscenes (fase 5b; análise estática, 2026-12-12)
| Endereço | O que é |
|---|---|
| `0x7aadf4` (int) | Contador "cutscene está com a câmera" (> 0 durante cutscene `CoCDOBCutScene` que toma a câmera). Serializado no save (`0x51cfd0`) |
| `0x7aadf8` (ptr) | Câmera ativa salva quando o contador sai de 0 (`0x435060` [hipótese] = obter câmera ativa); devolvida quando volta a 0 |
| `0x51d750` | `CoCDOBCutScene` play (thiscall): se `+0xd0` ≠ 0 ou tipo `+0x9c` = 1, incrementa o contador e chama `0x434fe0(+0xd8)` (câmera da cutscene) |
| `0x51d950` | stop (thiscall, 2 args): decrementa; em 0 chama `0x434fe0(câmera salva)` |
| `0x434fe0` | [hipótese] define a câmera ativa da cena |
| `0x5f7c20` | `VM_FUNCTION_PLAYCUTSCENE` → `0x51d750` |
| `0x5f96a0` | `VM_FUNCTION_PLAYCAMERAANIMATION`: só desempilha os argumentos (stub no PC) |
Vídeos de abertura: `.xmv` listados no XML de configuração (`IntroVideos`); caminho de reprodução não analisado.

**Armas do jogador / inventário** (estático, 2026-12-12): script `VM_FUNCTION_ADDPLAYERWEAPONITEM` = `0x6029b0` → `Inventário::AddWeapon` `0x42aad0` (thiscall, `this` = `0x42add0()` = `0x6e6b48`; args: nome de IA da arma `const char*`, munição `ushort`, flag `char` (0 = marca como possuída e chama `0x42a6b0`); `ret 0xc`). `CoCWeapons` = `0x4e72d0()` = `0x7a4278`: `+4` registros de `0xac` bytes com o nome de IA em `+0x4d`, `+8` quantidade; `0x4e6c40(nome)` = índice (0..0x18; nome inexistente devolve **1**, não −1). Posse em `inv + (0x501 + 3·idx)·4`, munição em `inv + 0x140c + idx·0xc`. Menu de debug do jogo: `<AllowDebugMenu>` no XML de configurações embutido (`0x6425f0`); o script `GiveAllWeapons.hfs` só existe nos pacotes de fases tardias.

**Medido em execução (fase 7a, 2026-12-12)**: `ArmsMain+0xa0` = ID da arma (índice em `CoCWeapons`: 1 coltrevolver, 2 shotgundouble, 3 crowbar, 4 knife, 5 coltsemi, 6 tommygun, 7 springfieldrifle, 8 lightninggun; confirmado no log da roda em 2026-12-13). Braço da arma = **direito**: nós ID 24 clavícula → 25 ombro → 26 cotovelo (braço 56,2 u) → 27 mão (antebraço 39,7 u); armas são subárvores filhas da mão 27 (cano/alvo: revólver ID 83/84, outra ID 87). Outro braço ID 313→316 com dedos 317–331, estacionado fora da vista. Mirar: `ArmsMain+0x94/+0x96` = 1 ao apertar, `+0x95` = 1 com a arma erguida, estado `ArmsMain+0x4` 2 → 3; sem mudança de FOV. Só a matriz `ArmsMain+0x128` varia (tremor, 1–4°). Tiro: `0x4ea5d0` recua a origem ≈ 55 u ao longo do cano (mesma linha). Base de câmera confiável para medir: `HfeCamera` +0x04/+0x10 logo após o `UpdateView` original (não `*(0x7ab004)` +0/+0xc).

**Seleção de arma** (estático, 2026-12-13, fase 10): tratador de mensagens `0x4b54c0` (ids `0x190…0x25d`; tabela de bytes `0x4b6298`, destinos `0x4b6168`). `0x255…0x25c` (teclas 1–8) chamam `0x4b49b0(n)` com n = **1, 2, 5, 3, 4, 6, 7, 8** → `0x5440d0` (thiscall em `ArmsMain`): se `Inventário::Tem` `0x42a4b0(idx)` (thiscall em `0x42add0()`), grava `+0xa0 = idx` e chama `0x5430b0`. Uma tecla por arma, sem grupos. **O n acima não é o índice `CoCWeapons`**: as teclas 1–8 gravam `+0xa0` = 3, 4, 5, 1, 2, 7, 6, 8 (teclas 1, 3, 5, 6, 7, 8 medidas no log; 2→4 e 4→1 pela numeração da 7a **[hipótese]**). **Ordem das teclas 1–8** (informada pelo usuário; 1, 2, 3 e 8 conferidas no log pelo nó da arma): crowbar, knife, pistol, revolver, shotgun, carbine, tommy gun, lightning gun. IDs de nó: 56 crowbar, 69 knife, 51 pistol, 50 revolver, 48 shotgun, 53 carbine, 49 tommy gun, 252 lightning gun. `0x25d` (ação 7) marca `0x544ef0()+0x36`, que `0x5443f0` usa para guardar/mostrar a arma. `ArmsMain+0xa4` (arma anterior) só é gravado no ciclo do jogo (`0x5442a0`), não em `0x5440d0`.

**Releitura dos despejos da 7a (2026-12-12, início da 7b)**: a arma em uso é a filha da mão 27 com flags `0x11` (as outras ficam `0x15`): ID 56 pé de cabra, 69 faca, 51 coltsemi, 48 espingarda; 50 revólver [hipótese]; **252 lightninggun**, 49 tommygun (cano 103/102) (confirmados no 2º teste da 7b), não mão de apoio; **53 rifle Springfield (cano 89/90) é filho da mão ESQUERDA (ID 8)**. A mão 27 **tem dedos** (IDs 28–42; o limite de 220 nós os cortava). Por simetria Biped, o braço esquerdo é **5→6→7→8**, dedos 9–23 (**confirmado** no teste da 7b). A raiz (ID 1) fica escondida mesmo com os braços na tela: a malha com skinning não depende desse bit. Convenção: vetor linha, mundo = local × pai, matriz = R padrão do quaternion (reproduz as distâncias dos 7 despejos; a transposta não). O osso aponta em +X, o cotovelo dobra em Z, o cano aponta em ≈ +X da mão.

## Tiro e clarão (análise estática, 2026-12-12)
| Endereço | O que é |
|---|---|
| `0x553900` | Tiro do jogador: monta o pedido (`+4` posição da câmera, `+0x10` direção do olhar de `0x53e030`, `+0x1c` dados da arma, `+0x24` = usar o cano) e chama `0x4e6db0` |
| `0x4e6db0` | Despacha para a arma: virtual `+0x18` da classe `CoCWeaponBallistics*` |
| `0x4e9740` / `0x4e9d60` | Tiro da Thompson / da espingarda (thiscall, pedido; `ret 4`). Só a espingarda (vtable `0x68c8fc`) espalha os chumbos em volta de `pedido+0x10` |
| `0x4ea2a0` | Construtor base: IDs de início, alvo e boca. Objeto: `+0x1c` nó da boca, `+0x24` clarão, `+0x28` início, `+0x30` alvo, `+0x38` fumaça |
| `0x4ea800` / `0x4e75b0` | Dispara o clarão na boca / atualiza posição e rotação dele (frente = Z do nó) |
| `0x5645f0` | Rotação de mundo do nó em quaternion (`0x536970`); só vale com escala 1 e sem reflexão |
| `0x4e9520` / `0x4e93c0` | Tiro da lightning gun / liga o efeito do nível de carga (1 a 4, em `0x6bbea8`); sem efeito registrado, pula essa parte sem erro |
| `0x4e91d0` / `0x7a456c` | Registra o efeito de um nível / tabela dos 4 efeitos |
| `0x525dd0` | `CoCDOBLightningGun`, objeto da fase: acha os efeitos e os registra na tabela |

Marcadores (início, alvo, boca): revólver 83, 84, 93; coltsemi 87, 88, 270; espingarda 85, 86, 94; rifle 89, 90, 100; Thompson 101, 102, 103; lightninggun 371, 372, sem boca. Na espingarda o início (85) fica na culatra, 105 u atrás da boca (94).

## Desenho de malhas refletidas (modo canhoto; análise estática, 2026-12-12)
| Endereço | O que é |
|---|---|
| `0x536d50` | Escala da matriz do nó (chamada por `0x564580`): linha × escala/comprimento da linha, logo aceita escala **negativa** |
| `0x4729c0` | Desenho com skinning (cdecl, 3 args: device da engine, malha, `ppMatrices`). Paleta em `0x78c0c0`, 12 floats por osso, até 25. Chamado por `0x472d20` (cena) e `0x470200` (mapa de sombra) |
| `0x471750` | Desenho de malha rígida (cdecl, 4 args). Chamado por `0x46f890`, `0x470000`, `0x471460`, `0x471810`, `0x471bf0` |
| `0x45ec30` / `0x45ede0` | Define a matriz de mundo (copiada em `0x6f6fd0`, zera `0x6f6eb5`) / volta à identidade (`0x6f6eb5` = 1) |
| `0x467ea0` | `DrawIndexedPrimitive` da engine: envia os estados pendentes antes de desenhar |

## Luz, lanterna e escuridão (levantamento estático, 2026-12-12, para a fase 8)
Só leitura de strings, scripts e shaders; nada testado em execução. Os dados das fases ficam em `Resources\Xbox\*.xbd` (e `*.pc.xbd`); os scripts, em `Scripts\*.bat`. `Resources\PC` só tem `SHADERS`.

| Tema | Fato |
|---|---|
| "torch" do jogo | **Lanterna elétrica** (inglês britânico), dos policiais: "POLICE - take out torch / turn off torch" (`04_jail_break.bat`), `AutoSelectTorch` (fases 03/04). No exe: `Animator_TorchOn/Off/UpdateTorch`, `CoCStateShowTorch/HideTorch`, `VM_ShowTorch`, `VM_UsingTorch`. Entidade `NPC_TORCH` em `03_STREETS_TWO_PT1..3.xbd` e `04_JAIL_BREAK.xbd`. Na tabela `CoCWeapons` fica entre os IDs 9–23 (NPCs/objetos). **Malha e textura não localizadas** |
| Facho bloqueado por material | XML de materiais embutido no exe: `<OccludesTorchBeam>` [hipótese: raycast do facho do NPC] |
| Outros cones de luz | `CoCDOBLightCone` (objeto declarado por fase): lanterna do barco `*DOB(LIGHTCONE){TORCH}` (08), holofote `SPOTBEAM` (`SearchLight.hfs`), faróis `CARLIGHT_0x_ST03_*` (05), `ASYLUM_FBI_LAMP_BEAM`. Fachos estáticos `CoCDOBLightBeam` (`*_LIGHTBEAM`). Tochas de fogo (`TORCH_FLAMES_*`, `REEF_TORCH_*`, `Torches_*.hfs`) são partículas, outra coisa |
| Jogador com luz | `GIMSG_PLAYERHOLDLANTERN` existe só na lista de mensagens; nenhum script usa. [hipótese] sobra de desenvolvimento |
| Shaders | Todos SM1.1 (84 vs_1_1, 20 ps_1_1). Mundo com lightmap (`Static_Lightmapped*`, `BackgroundDiffuseLmap*`, `LightmapsRamp` por fase); móveis `Movable_VertexLight_*` com **1 luz direcional** + ambiente; personagens `Skinning_*` com 1 luz. Volumétricos `LightShaft*`, coronas `Glow*` |
| Registradores do cenário (fxc `/dumpbin`, 2026-12-12) | `Static_Lightmapped.vso` (vs_1_1): c0–c3 `matFinal` (mundo×vista×projeção, row_major), c4 `uvScale01`, c5 `uvScale2`, c6 `xyzUnpack`, c7 `fogSettings`, c84 `alphaOverride`, c90 `overbright`; entradas posição, cor, 3 texcoords; saídas oT0 = uv base, oT1 = uv detalhe, oT2 = uv lightmap, oD0 = cor do vértice × overbright, oFog. `_2tc` igual sem detalhe (oT1 = 0); `_1tc` só posição. `BackgroundDiffuseLmap.pso` (ps_1_1): s0 `lmTexBase` × s2 `lmTexLmap` × v0 × 2, alfa t0.a·v0.a; `...LmapDetail`: base × v0, × s1 `lmTexDetail` × 2, × lightmap × 2; `BackgroundDiffuse`: base × v0; `...Detail`: base × detalhe × v0 × 2. Os `.pso/.vso` são bytecode com bloco de depuração (caminho do `.psh/.vsh`) e CTAB |
| Matrizes em execução (sonda 8e-1, 2026-12-12) | c0–c3 em **linhas**. `Static_*`: matFinal = vista (`cam+0x114`) × projeção (`cam+0x110`). `Skinning_*` da cena: matFinal = VP, ossos em c9+ já em mundo (= paleta `0x78c0c0`). `Movable_*`: matFinal = mundo (`0x6f6fd0`) × VP. Móveis sem ps: estágio 0 = textura × diffuse. Device com `PUREDEVICE`, mas Get* funcionam no 9On12 |
| Sombra do próprio jogo | `Skinning_*_Shadow` e `Movable_NoLight_PN_1tc` num alvo próprio (`z=0`, `cull=3`), aplicada depois por `vsProjector1_Clipped` + `psProjector1_*` com mistura (sonda 8e-1) |
| Textura projetada | `Projector1.vso`, `vsProjector1_Clipped.vso` (`matProjector0/1`), `psProjector1_xLm/xDiff/xDiff_Neg.pso`; texturas `light_falloff.tga` e `shadow_spot.tga`; string `Projector1` referenciada em `0x4c8756`. [hipótese] passada de luz/sombra projetada; não confirmado se `CoCDOBLightCone` usa |
| Brilho | Opção "Brightness" no menu; rampas `IoTables\GammaRampDark/Normal/Light.iot`; flashes de script `GAMMAFLASHBLACK/WHITE`; o patch HD aplica a rampa (`GameGamma=1`) e o mod a reaplica por olho (`gamma_ps.hlsl`, hook `0x4be240`) |
| Neblina | `HfeFogManager`, por vértice; `SETROOMFOGDATA`, `BEGIN/ENDFOGOVERRIDE`; objetos `NOFOG_*` a ignoram |
| Furtividade | `VISION RANGE MODIFIERS` → `<IlluminationModifier>0.5</IlluminationModifier>`; `PlayerMain` `LightingPropForAmbient 0.3`: a luz sobre o jogador muda o alcance de visão dos NPCs. Um passe de imagem do mod não entra nesse cálculo |

## Escada de mão (análise estática, 2026-12-13)
`CoCPositionControllerLadder` (vtable `0x6969a0`): velocidade = `0x54e080` (virtual `+0x3c`, mesma assinatura de `0x5471e0`). Direção = `0x53e030` (olhar pelo quaternion `PlayerMovement+0xa0`); só há movimento vertical com |z| > 0,7 (`0x6968e0`), vel = olhar × (frente − trás) × velocidade × 0,65. Abaixo disso `0x54df20` zera `vel.z`.

## Legendas (`CoCSubtitles.cpp`; análise estática, 2026-12-14)
| Endereço | O que é |
|---|---|
| `0x4c4960` | único chamador direto de `0x4c44c0` (não analisado) |
| `0x4c44c0` | mostrar legenda (this em ECX): texto, nome de quem fala, duração (float, s [hipótese]), prioridade (int; só troca se maior que `this+0x994`) |
| `0x4c4120` | grava texto e nome (nulo = `Unknown Character`; texto < 1024); texto nulo limpa |
| `0x4c4010` | construtor de `CoCSubtitles` |
| `0x4c42c0` | transparência da legenda (this em ECX; float: 0 = cheia, 1 = invisível); chamada ao exibir, no fade (`0x4c4820`, atualização) e na preparação (`0x4c4590`) |

Medido (2026-12-14, uma fala no gameplay): nome de exibição (`Jack Walters`), texto puro, duração em segundos; `this+4` = início, `+0xc` = duração; após a duração `+0x994` volta a 0 e `+0xc` a -1 (sem chamar `0x4c4120`); `+0x998` (painel do jogo) vai a 0 ~1,5 s depois. Falta: legendas desligadas, cutscene e onde suprimir o desenho original.

## Céu (`HfeSceneObjectBackdrop` + `CoCDOBSkyDome`; disassembly, 2026-12-13)
| Endereço | O que é |
|---|---|
| `0x45d290` | render do backdrop (vtable `0x631574`): reposiciona a cúpula, ajusta estados, filtra (`0x4625c0` → `0x4624a0`) e desenha |
| `0x45d170` / `0x45d220` | início (vtable `0x631530`) / fim (`0x631568`) do trecho do backdrop; chamam `0x45d060` (início com MinZ `0x3f7ff2e5`, MaxZ 1,0 [hipótese: viewport]) |
| `0x4ec5d0` | cúpula segue a câmera (posição tirada da view) |
| `0x457040` | depois do `Present` real zera o cache do device: `+0x270` (0x180 dwords = -1), `+0x8ac` (8), `+0xddc` (6), `+0xdf4` (4), `+0x148c` (16) = 0 |

## Corpo a corpo (análise estática, 2026-12-15, para a fase 12)
Golpe do jogador = segmento de raio 0, 120 u, da **câmera na direção do olhar** (não dos nós da arma), testado **uma vez** num evento da animação. Tempos/estados vêm de arquivo externo de estados dos braços (`0x542ea0` → `0x550cb0` → `0x552930` → `0x5532a0`), não do exe. Sem recarga no exe; a cadência é a animação [hipótese].

| Endereço | O que é |
|---|---|
| `0x4e4640` | Registros `CoCWeapons`, campo `+0x14` = balística: knife → `CoCWeapons+0x24` (Knife, ctor `0x4e8ee0`, vtable `0x68c750`); crowbar → `+0x2c` (RangedMelee, ctor `0x4e8c00`, vtable `0x68c66c`, mesma instância de axe, nightstick, ranged_melee) |
| `0x4e8f00` / `0x4e8c20` | Fire (virtual `+0x18`) de Knife / RangedMelee, idênticas |
| `0x4e9020` / `0x4e90c0` | Virtuais `+0x28`/`+0x2c` sobrescritos: direção = olhar (`0x540ec0()` → `0x53e030`); origem = câmera `+0x40`. Armas de fogo usam `0x4ea870`/`0x4ea5d0` |
| `0x4e6db0` | `CoCWeapons::Fire(idx, Req*)`, thiscall, `this = 0x4e72d0()`, `ret 8`. Req: ctor `0x4e7300`; `+4` posição, `+0x10` direção, `+0x20` atacante (`0x8aae58[*0x8b09c8]`, máscara `0xfd`/`0xff`), `+0x24` = 1 usa os virtuais (câmera, alcance = registro `+0x20`), 0 usa `+4`/`+0x10` (alcance = `+0x1c`: faca 110, crowbar 10000). Não precisa de animação; pula ruído, vibração e som |
| `0x553900` | Golpe/tiro do jogador (evento; faz ruído, vibração e som depois do Fire) |
| `0x553c30` / `0x553db0` | Executa / atualiza evento de estado dos braços (uma vez por volta, quando o tempo passa de `evento+0`). Tipo 1 → `0x553900(0)` arma atual; tipo 18 → `0x553900(1)` arma 13 `ranged_melee` [hipótese: coronhada] |
| `0x553600` | Escolhe índice da arma (12 claws, 13 ranged_melee) |
| `0x5ef8c0` / `0x43cfa0` / `0x43f820` | Segmento origem + dir × alcance; consulta de colisão (raio forçado a 0); acerta vários alvos enquanto houver "poder" (`req+0x28` = registro `+0x18`, padrão 0,1) |
| `0x5ef700` → `0x512a50` | Resposta ao impacto; objetos físicos (atributo 0x29) recebem impulso = dano × 1000 |
| `0x4e7ec0` | Padrões do registro (`+0x18` 0,1; `+0x1c`/`+0x20` 10000) |
| `estado+0x10` / `+0x14` | Duração / ID da animação do estado dos braços (medido, 12a). Durações: faca 64 = 0,667 s (golpe em 0), pé de cabra 59 = 1,167 s (golpe em 0,4), coronhada da pistola 16 = 1,0 s (t18 em 0,32) |
| `0x542140(n)` em `0x7ab628` | Ruído do jogador: nível `+0x30` = máx(nível, tabela `+0x38+n×4`). Medido: 11 = 300 (pé de cabra, depois do Fire), 12 = 100 (evento t15), 13 = 200 (recarga) |
| `0x551c80` | Tabela de animações (switch `0x551ff0`). Faca: passivequickstab 64, verticalswipe 65, stabraised 67, raised 86. Crowbar: verticalsmash 59, horizontalswipe 60 |

Registro: `+0x20` alcance 120 (faca e crowbar); `+0x28` dano (faca 8, crowbar 12). Dano sem velocidade. Personagens: `DamageModifiersMelee` (cabeça 1,0 … pernas 0,5; ×3 fora da memória de visão) [hipótese]. Tábuas/portas quebráveis [hipótese: script]. Sonda: ganchar `0x553c30` (tipo `ecx+4`, tempo `ecx+0`, animação `anim+0x14`) e `0x512a50`/`SetBreakStage` golpeando uma tábua.
