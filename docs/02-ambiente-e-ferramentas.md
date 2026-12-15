# Ambiente, ferramentas e problemas encontrados

Texto migrado do AGENTS.md original em 2026-12-11. Marcação de confiança: sem marca = observado; **[web]** = fonte externa não testada; **[hipótese]** = a confirmar.

## Ferramentas locais

| Ferramenta | Local / estado |
|---|---|
| Ghidra 12.2 | `C:\Users\User1\Tools\ghidra_12.2_PUBLIC` |
| JDK 25 | `C:\Program Files\Eclipse Adoptium\jdk-25.0.5.10002-hotspot` (o `JAVA_HOME` do sistema continua em Java 8) |
| REA 7.1.0 (MCP) | Registrado no Claude Code, apontando para o cache do npx. Se quebrar: `npx -y rea-agents@7.1.0 setup --client claude-code` com `GHIDRA_INSTALL_DIR` e `JAVA_HOME` definidos |
| Compilador | Visual Studio 2026 Build Tools em `C:\Program Files (x86)\Microsoft Visual Studio\`, com MSVC x86 e CMake (nenhum no `PATH`) |
| Windows SDK | 10.1.26100 |
| Outros | Git, GitHub CLI, Python 3.14, .NET, adb |
| CoC Standalone (Android) | JDK 17 portátil `%LOCALAPPDATA%\jdk\jdk-17.0.21.1+2`; Android SDK `%LOCALAPPDATA%\Android\Sdk` (platform 35, build-tools 35, NDK 24.0.8215888, CMake 3.22.1). Fork do Winlator em `C:\Users\User1\Dev\winlator-vr` (branch `coc-standalone`; remote `origin` = `github.com/Matheus-96/winlator-app`, fork público; `upstream` = `brunodev85/winlator-app`); backups do Winlator oficial em `C:\Users\User1\Dev\winlator-backup` |
| Não instalados | Meta Quest Link, SteamVR (o Steam está), Virtual Desktop; x64dbg/x32dbg e RenderDoc não encontrados |
| Runtime OpenXR | **Nenhum registrado** (nem 64 nem 32-bit) |

Hardware: Ryzen 7 5700G, **Radeon RX 9060 XT** (+ iGPU), 16 GB RAM, Windows 11, monitor 1080p 75 Hz. Sobra desempenho para renderizar um jogo de 2005 duas vezes; o gargalo esperado é CPU single-thread e o teto de 60 FPS.

Memória do Claude sobre o setup: `C:\Users\User1\.claude\projects\C--GOG-Games-Call-of-Cthulhu---DCotE\memory\`.

### Uso do REA

1. `open_binary` com o caminho absoluto do exe.
2. `search_strings` → `xrefs` → `resolve_containing_procedure` → `procedure_pseudo_code`.
3. `close_binary` ao terminar.

## Problemas encontrados

- **Teto de 60 FPS**: acima disso física e scripts quebram (portas travam, crashes) **[web]**. O Quest 2 roda a 72/80/90/120 Hz. Candidato: headset a 120 Hz com jogo a 60 + reprojeção do runtime **[hipótese, testar]**.
- **Exe 32-bit**: o runtime OpenXR precisa ter versão 32-bit, ou é preciso um processo auxiliar 64-bit.
- **Nenhum software de PCVR instalado** ainda.
- Aspect 4:3 fixo no exe (corrigido pelo Widescreen Fix da comunidade **[web]**; em VR vamos substituir a projeção de qualquer forma).
- Conflito de nome: o patch HD usa `Engine\dinput8.dll` (ASI loader); um mod nosso não pode usar o mesmo nome. Preferir plugin `.asi` ou `d3d9.dll` próprio **[web]**.
- Anotações do Ghidra via REA são efêmeras no Windows (checkpoint só em Linux/macOS): **registre nomes e offsets neste arquivo**.
- `inspect_pe_imports` com `detail: complete` despeja saída enorme; use `summary`.
- Git Bash não tem o comando `strings`; usar um script Python.
- PCGamingWiki responde 403 a fetch automatizado.

