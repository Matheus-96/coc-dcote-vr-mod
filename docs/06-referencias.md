# Referências externas

Texto migrado do AGENTS.md original em 2026-12-11. Marcação de confiança: sem marca = observado; **[web]** = fonte externa não testada; **[hipótese]** = a confirmar.

## Referências externas

Jogo / comunidade:
- Patch HD + código dos hooks: https://github.com/BockwurstWilly/CoC-DCotE-HD-Patch (`src/asi/cochd.c`; PolyForm Noncommercial)
- Fork com launcher e opção de FOV: https://github.com/coreydwillis/DCotE-Launcher
- DCoTEPatch (C#, trava 60 FPS, FOV): https://github.com/sucklead/DCoTEPatch
- PCGamingWiki: https://www.pcgamingwiki.com/wiki/Call_of_Cthulhu:_Dark_Corners_of_the_Earth
- VorpX (tópico): https://www.vorpx.com/forums/topic/call-of-cthulhu-dark-corners-of-the-earth-possible-with-vorpx/
- WSGF: https://www.wsgf.org/dr/call-cthulhu-dark-corners-earth

Mods VR D3D9 32-bit para estudar:
- https://github.com/DR-89/fear-vr (MIT; host 64-bit)
- https://github.com/jrush64/outlast-vr-mod (GPL-3.0; proxy d3d9, estéreo lado a lado)
- https://github.com/damian3k/scct-versus-vr (sem licença declarada; D3D9On12; alternate-eye)
- https://github.com/RototRobot/Tomb-Raider-Legend-VR-Port (Apache-2.0; DXVK)

OpenXR 32-bit:
- https://store.steampowered.com/news/app/250820/view/679635225181946198
- https://vr.org/articles/steamvr-2-17-stable-32-bit-openxr-runtime-2026

### Hooks do patch HD úteis como referência **[web]**

IAT: `Direct3DCreate9`, `SHGetValueA` (resolução), `DirectInput8Create`. Vtable: `IDirect3D9::CreateDevice` (16), `IDirect3DDevice9::Reset` (16), `Present` (17). Limitador de 60 FPS dentro do `Present`. Mouse look corrigido por assinatura de bytes. 15 vtables de pós-efeito mapeadas (`0x631FA8`–`0x632350`) — ponto de partida para desligar efeitos em VR.
