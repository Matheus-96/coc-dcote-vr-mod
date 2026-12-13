# 03: Controles visuais

**What to build:** botão "capturar tecla" (clicar e apertar a tecla) para todas as chaves de atalho que hoje são códigos VK. Na aba Controles, cada botão do controle Touch tem um dropdown de ações por nome (Usar, Pular, Recarregar...), além de "Tecla..." e "Mouse esq./dir."; ações não confirmadas aparecem como "Ação N (não confirmada)". Converte de e para `bN`/`kXX`/`mN`.

**Blocked by:** 01

**Status:** done (gui/cocvr_config/controls.py, widgets.py; testes em gui/tests/test_controls.py)

- [x] Capturar F9 grava 120 (e vice-versa) em todas as chaves de atalho
- [x] Os valores `bN`, `kXX`, `mN` e vazio fazem ida e volta sem perda
- [x] Todos os botões da seção `[Controls]` (A, B, X, Y, gatilhos, grips, analógicos) têm dropdown de ações
- Diagrama visual do controle: descartado (ficou ruim)
