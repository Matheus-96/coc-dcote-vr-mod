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
