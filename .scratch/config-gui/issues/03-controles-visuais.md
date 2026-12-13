# 03: Controles visuais

**What to build:** botão "capturar tecla" (clicar e apertar a tecla) para todas as chaves de atalho que hoje são códigos VK. Na aba Controles, um diagrama do controle Touch com cada botão ligado a um dropdown de ações por nome (Usar, Pular, Recarregar...), além de "Tecla..." e "Mouse esq./dir."; ações não confirmadas aparecem como "Ação N (não confirmada)". Converte de e para `bN`/`kXX`/`mN`.

**Blocked by:** 01

**Status:** ready-for-agent

- [ ] Capturar F9 grava 120 (e vice-versa) em todas as chaves de atalho
- [ ] Os valores `bN`, `kXX`, `mN` e vazio fazem ida e volta sem perda
- [ ] O diagrama mostra todos os botões da seção `[Controls]` (A, B, X, Y, gatilhos, grips, analógicos)
