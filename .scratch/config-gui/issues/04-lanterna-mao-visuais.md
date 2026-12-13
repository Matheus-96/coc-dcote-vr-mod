# 04: Lanterna e mão visuais

**What to build:** na aba Lanterna, uma vista de cima do cone que reage a `ConeInDeg`, `ConeOutDeg` e `RangeM`, e uma amostra da cor do feixe a partir de `BeamR/G/B`. Seletor grande Destro/Canhoto para `[Arms] Hand`.

**Blocked by:** 01

**Status:** done (ConeView, ColorSwatch, HandSelector em gui/cocvr_config/widgets.py; teste em gui/tests/test_gui.py)

- [x] Mexer nos sliders do cone redesenha a vista na hora
- [x] A amostra de cor segue `BeamR/G/B`
- [x] O seletor grava `Hand=R` ou `Hand=L`
