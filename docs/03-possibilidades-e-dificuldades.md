# Possibilidades e dificuldades

Texto migrado do AGENTS.md original em 2026-12-11. Marcação de confiança: sem marca = observado; **[web]** = fonte externa não testada; **[hipótese]** = a confirmar.

## Possibilidades

### Nível de ambição

| Nível | O que é | Esforço relativo |
|---|---|---|
| A | VorpX (pago, perfil da comunidade; há relato de funcionar) **[web]** | Nenhum código |
| B | Tela virtual no headset + cabeça controla a câmera | Baixo |
| C | **Estéreo 3D real + 6DoF**, controle como gamepad | Médio/alto |
| D | C + motion controls: mira com a mão, braços via IK | Muito alto |

Cada nível aproveita o anterior (B → C → D). Não foi encontrado nenhum mod VR nativo existente para este jogo **[web]**.

### Como gerar o estéreo

| Técnica | Prós | Contras |
|---|---|---|
| Renderizar a cena 2x pela engine | Qualidade correta; temos os fontes de câmera mapeados | Exige achar a função de render; occlusion queries podem usar resultado do outro olho (bug visto no mod de Outlast) **[web]** |
| Duplicar draw calls no proxy D3D9 | Menos RE da engine (usado no mod de Tomb Raider Legend) **[web]** | Precisa identificar a matriz nas constantes dos shaders; efeitos de tela quebram |
| Alternate-eye (um olho por frame) | Simples | Com teto de 60 FPS dá 30 por olho: **descartar** |
| Reprojeção por profundidade | Genérico | Artefatos, 3D falso |

### Como levar a imagem ao headset

| Rota | Referência **[web]** |
|---|---|
| D3D9On12 + OpenXR 32-bit no próprio processo | scct-versus-vr |
| DXVK (fork) + Vulkan + OpenXR/OpenVR 32-bit | Tomb-Raider-Legend-VR-Port |
| Processo host 64-bit (D3D11 + OpenXR) com memória/texturas compartilhadas | fear-vr (contorna a falta de runtime 32-bit) |

Nenhum desses projetos declara teste com GPU AMD + Quest 2.

### Runtime OpenXR 32-bit **[web]**

- SteamVR ≥ 2.17 registra runtime 32-bit (via Steam Link no Quest 2, grátis).
- Meta Quest Link traz `oculus_openxr_32.json` (fontes antigas; confirmar na versão atual).
- Virtual Desktop/VDXR: suporta 32-bit, mas pouco testado.

Conferir após instalar: `HKLM\SOFTWARE\WOW6432Node\Khronos\OpenXR\1` → `ActiveRuntime`.

## Dificuldades esperadas

1. Entregar frames D3D9 (AMD) ao OpenXR sem cópia pela CPU — maior risco técnico; prototipar cedo.
2. Achar e re-entrar na função de render da cena sem avançar a lógica do jogo.
3. HUD, menus e vídeos 2D: precisam virar um painel no espaço.
4. Efeitos de insanidade, blur, veneno e pós-processamento em espaço de tela.
5. Enjoo: head bob, camera shake e cutscenes que tomam a câmera (este jogo faz muito isso).
6. Culling: o frustum precisa cobrir o FOV do headset e acompanhar a cabeça, senão objetos somem nas bordas.
7. Mira e interação presas à direção da câmera; separar cabeça de corpo.
8. Escala do mundo desconhecida (near = 8 e `JumpHeight` = 140 sugerem ~centímetros **[hipótese]**).
9. Todo teste de conforto/estéreo exige uma pessoa com o headset; não dá para automatizar.

