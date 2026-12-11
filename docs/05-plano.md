# Plano de desenvolvimento

Texto migrado do AGENTS.md original em 2026-12-11. Marcação de confiança: sem marca = observado; **[web]** = fonte externa não testada; **[hipótese]** = a confirmar.

## Plano 

| Fase | Entrega | Prova de que passou |
|---|---|---|
| 0 | Jogo rodando plano no PC com FPS travado em 60; software PCVR instalado | Joga o início; runtime OpenXR 32-bit aparece no registro |
| 1 | DLL injetada com log, hook de `Present` e de `0x4347c0`/`0x434ca0` | Mudar o FOV pelo mod altera a imagem |
| 2 | Imagem do jogo numa tela virtual no Quest 2 | Visível no headset, 60 FPS estável |
| 3 | Rotação (e depois posição) da cabeça controlando a câmera | Olhar em volta sem objetos sumindo |
| 4 | Estéreo real com projeção por olho do OpenXR | Escala e profundidade corretas |
| 5 | HUD/menus em painel, efeitos tratados, opções de conforto | Capítulo 1 completo jogável |
| 6 (opcional) | Motion controls | — |


Plano aprovado em 2026-12-11. A fase 0 começa pelo protótipo `tools/xrprobe` (decisão Q6 em `04-decisoes.md`).
