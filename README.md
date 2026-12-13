# coc-vr

Mod VR para **Call of Cthulhu: Dark Corners of the Earth** (2005) no **Meta Quest 2**, via PCVR (Virtual Desktop).
Estéreo, cabeça controlando a câmera, braços e armas nos controles Touch, interação pela mão, painel para menus e cutscenes, lanterna com sombras.

Projeto pessoal em desenvolvimento, sem vínculo com os detentores do jogo. O repositório não inclui o jogo.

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
| 5 | **Visual Studio Build Tools 2026**, carga "Desenvolvimento para desktop com C++" (MSVC x86, Windows SDK, CMake) | [visualstudio.microsoft.com](https://visualstudio.microsoft.com/downloads/) | Compilar o mod |
| 6 | **Git** | [git-scm.com](https://git-scm.com) | Baixar o mod e as dependências |

OpenXR SDK e MinHook são baixados sozinhos na primeira compilação (precisa de internet). SteamVR e Meta Quest Link não são necessários.

## Instalação rápida (sem compilar)

1. Faça o passo 1 abaixo (jogo + HD Patch).
2. Instale o [Visual C++ Redistributable **x86**](https://aka.ms/vc14/vc_redist.x86.exe).
3. Baixe o zip em [Releases](https://github.com/Matheus-96/coc-dcote-vr-mod/releases/latest), extraia e dê duplo clique em `instalar.bat` (acha o jogo e mantém seu `cocvr.ini`). Alternativa: copiar a pasta `Engine` do zip por cima da raiz do jogo (sobrescreve o `cocvr.ini`). Para gerar o zip: `scripts\build.bat`, `scripts\build-gui.bat`, `scripts\package.bat` → `dist\coc-vr.zip`.
4. Siga o passo 4.

Os itens 5 e 6 da tabela só são necessários para compilar.

## Passo a passo

### 1. Jogo
1. Instale o jogo pela GOG. A pasta padrão usada aqui é `C:\GOG Games\Call of Cthulhu - DCotE`.
2. Instale o HD Patch 1.3.
3. Abra o jogo uma vez sem VR, para criar as configurações, e feche.

### 2. Compilar e instalar o mod
No terminal (PowerShell):

```powershell
git clone https://github.com/Matheus-96/coc-dcote-vr-mod.git
cd coc-dcote-vr-mod
.\scripts\build.bat
.\scripts\deploy.bat
```

Se o jogo ou o Build Tools estiverem em outra pasta, ajuste antes o caminho em `scripts\deploy.bat` (`GAME`) e `scripts\build.bat` (`VS`).

### 3. Configurar (opcional)
O mod já vem com VR ligado e pedindo 120 Hz. Para mudar, edite `C:\GOG Games\Call of Cthulhu - DCotE\Engine\scripts\cocvr.ini`. Canhotos:

```ini
[Arms]
Hand=L
```

O `deploy.bat` não sobrescreve um `cocvr.ini` já instalado.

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
| Y | Backspace |
| Clique do analógico esquerdo | Shift |
| Clique do analógico direito | Lanterna (não funciona com arma de duas mãos) |
| Menu | Toque: Esc. Segurar: recentralizar |

Com `Hand=L`, os gatilhos trocam de lado. Os botões podem ser remapeados em `[Controls]` no `cocvr.ini`.
Nos menus, aponte o controle para o painel e aperte o gatilho.

## Teclado (ajustes ao vivo)

| Tecla | Função |
|---|---|
| F2 | Liga/desliga a normal suavizada dos personagens na luz da lanterna (comparar) |
| F3 | Liga/desliga as sombras da lanterna |
| F4 | Alterna a luz nova da lanterna |
| F5 | Vista do buffer de textura (diagnóstico) |
| F6 | Com `Hand=L`: espelha os braços |
| F7 | Ajusta a arma na mão (segure o grip esquerdo, mova e solte) |
| F8 | Recentraliza |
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
- **Desinstalar:** apague `cocvr.asi` e `cocvr.ini` de `Engine\scripts`.

## Desenvolvimento

`src/` mod, `scripts/` build e deploy, `tools/` testes, `docs/` engenharia reversa, decisões, diário e roadmap.
