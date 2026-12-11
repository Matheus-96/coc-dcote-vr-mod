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

