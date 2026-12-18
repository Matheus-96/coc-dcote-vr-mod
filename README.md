# coc-vr

Mod VR para **Call of Cthulhu: Dark Corners of the Earth** (2005) no **Meta Quest 2**, via PCVR (Virtual Desktop).
Estéreo, cabeça controlando a câmera, braços e armas nos controles Touch, interação pela mão, painel para menus e cutscenes, lanterna com sombras.

Projeto pessoal em desenvolvimento, sem vínculo com os detentores do jogo. O repositório não inclui o jogo.

[![ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/R0A12CH5NW)

## O que você precisa

### Hardware
- Meta Quest 2 com os controles Touch
- PC com Windows 10 (2004 ou mais novo) ou 11 e placa de vídeo com DirectX 12 (testado: RX 9060 XT, Ryzen 7 5700G)
- Rede boa entre PC e Quest (PC no cabo, Quest em Wi-Fi 5 GHz ou 6 GHz)

### O que instalar

| # | O quê | Onde | Para quê |
|---|---|---|---|
| 1 | Jogo, versão **GOG** 1.0(A) | [GOG](https://www.gog.com) | Outras versões não funcionam |
| 2 | **HD Patch 1.3** (`CoCHD_Setup.exe`) | [BockwurstWilly/CoC-DCotE-HD-Patch](https://github.com/BockwurstWilly/CoC-DCotE-HD-Patch/releases/tag/v1.3) | Carrega o mod (ASI loader), widescreen, trava em 60 fps |
| 3 | **Virtual Desktop** no Quest | Loja Meta (pago) | Liga o Quest ao PC |
| 4 | **Virtual Desktop Streamer** no PC | [vrdesktop.net](https://www.vrdesktop.net) | Fornece o OpenXR 32-bit |
| 5 | [Visual C++ Redistributable **x86**](https://aka.ms/vc14/vc_redist.x86.exe) | Microsoft | Runtime do mod |

SteamVR e Meta Quest Link não são necessários. Para compilar você mesmo, veja [Compilar (opcional)](#compilar-opcional).

## Instalação

### 1. Jogo
1. Instale o jogo pela GOG. A pasta padrão usada aqui é `C:\GOG Games\Call of Cthulhu - DCotE`.
2. Instale o HD Patch 1.3.
3. Abra o jogo uma vez sem VR, para criar as configurações, e feche.

### 2. Mod
1. Baixe o `cocvr-vX.Y.Z.zip` mais recente em [Releases](https://github.com/Matheus-96/coc-dcote-vr-mod/releases/latest) e extraia.
2. Dê duplo clique em `instalar.bat`: ele acha o jogo e mantém seu `cocvr.ini`.
   Alternativa: copie a pasta `Engine` do zip por cima da raiz do jogo (sobrescreve o `cocvr.ini`).

### 3. Configurar (opcional)
O mod já vem com VR ligado e pedindo 120 Hz. Para mudar, abra `Engine\scripts\cocvr-config.exe` (ou edite o `cocvr.ini` à mão). Canhotos: `Hand=L` em `[Arms]`.

### 4. Jogar
1. No PC, abra o Virtual Desktop Streamer.
2. No Quest, abra o Virtual Desktop e conecte ao PC. Para 120 Hz, habilite nas configurações do Virtual Desktop.
3. Abra o jogo no PC (atalho **Call of Cthulhu - HD Launcher** ou GOG Galaxy).
4. Deixe a janela do jogo em foco e coloque o headset.

## Controles (padrão, destro)

| Controle | Ação |
|---|---|
| Analógico esquerdo | Andar |
| Analógico direito, horizontal | Girar |
| Analógico direito, cima / baixo | Pular / agachar |
| Gatilho direito | Atirar (menus: clicar) |
| Grip direito | Mirar |
| Grip com a mão perto do alvo | Usar (portas, itens, notas) |
| Gatilho esquerdo | Tecla H do jogo |
| A | Usar (pelo olhar) |
| B | Inventário |
| X | Recarregar |
| Y | Segurar: roda de armas. Toque: última arma e pular cena |
| Mão livre no cano (espingarda, Tommy gun, carabina) | Apoio com as duas mãos |
| Clique do analógico esquerdo | Shift |
| Clique do analógico direito | Captura de tela |
| Menu | Toque: Esc. Segurar: recentralizar |

Com `Hand=L`, os gatilhos trocam de lado. Os botões podem ser remapeados na aba **Controles** do `cocvr-config.exe` (uma linha por ação) ou em `[Controls]` no `cocvr.ini`.

**Segurar (v0.6.0, ainda não testado no headset):** A, B, X, Y e os cliques dos analógicos aceitam uma segunda ação ao segurar 1,5 s (`HoldMs`), com vibração. Nesse botão o toque passa a disparar ao soltar, como pulso curto (correr ou mirar sustentado não funciona nele). Dar ao botão da roda (Y) outro toque ou um segurar desliga a roda.
Nos menus, aponte o controle para o painel e aperte o gatilho.

## Legendas

No gameplay, as falas aparecem num painel 3D solto no mundo (v0.7.0). Ajuste distância, altura, tamanho e folga no giro na aba **Geral/Display** da GUI ou em `[Subtitles]` no `cocvr.ini`; `Enable=0` volta à legenda original.

## Teclado (ajustes ao vivo)

| Tecla | Função |
|---|---|
| F1 | Liga/desliga a mira de duas mãos |
| F2 | Liga/desliga a normal suavizada dos personagens na luz da lanterna (comparar) |
| F3 | Liga/desliga as sombras da lanterna |
| F4 | Alterna a luz nova da lanterna |
| F5 | Vista do buffer de textura (diagnóstico) |
| F6 | Com `Hand=L`: espelha os braços |
| F7 | Ajusta a arma na mão (segure o grip esquerdo, mova e solte) |
| F8 | Recentraliza |
| F10 | Liga/desliga o facho da lanterna no ar |
| F9 | Captura de tela em `Engine\scripts\prints` |
| F11 | Teste: dá as armas e munição |
| F12 | Liga/desliga o escurecimento |
| PgUp / PgDn | Altura dos olhos |

## Problemas

- **Log:** `Engine\scripts\cocvr.log`.
- **Imagem só no monitor:** confira `Enable=1` e se o Quest estava conectado **antes** de abrir o jogo.
- **Nada acontece / sem log:** confira se o HD Patch está instalado (`Engine\dinput8.dll`) e se `cocvr.asi` está em `Engine\scripts`.
- **Exe diferente:** o mod só altera o código do exe GOG 1.0(A). SHA-1 original `84AD74871D8F1BCB3B647271E08963C7B24B48A6`; com o HD Patch, muda apenas o cabeçalho.
- **Acima de 60 fps** o jogo quebra (portas, scripts). Mantenha a trava do HD Patch.
- **Desinstalar:** apague `cocvr.asi`, `torch.obj`, `cocvr.ini`, `cocvr-config.exe` e `cocvr-capture.exe` de `Engine\scripts`.

## Compilar (opcional)

Só para quem quer alterar o código. Precisa de **Visual Studio Build Tools 2026** (carga "Desenvolvimento para desktop com C++": MSVC x86, Windows SDK, CMake), **Git** e, para a GUI, **Python 3** com `pip install PySide6 pyinstaller`. OpenXR SDK e MinHook são baixados na primeira compilação.

```powershell
git clone https://github.com/Matheus-96/coc-dcote-vr-mod.git
cd coc-dcote-vr-mod
.\scripts\build.bat        # mod (cocvr.asi)
.\scripts\build-gui.bat    # GUI (cocvr-config.exe)
.\scripts\deploy.bat       # instala direto no jogo
.\scripts\package.bat      X.Y.Z   # gera dist\cocvr-vX.Y.Z.zip (o que vai na release)
```

Se o jogo ou o Build Tools estiverem em outra pasta, ajuste `GAME` em `scripts\deploy.bat` e `VS` em `scripts\build.bat`.

## Desenvolvimento

`src/` mod, `scripts/` build e deploy, `tools/` testes, `docs/` engenharia reversa, decisões, diário e roadmap.
