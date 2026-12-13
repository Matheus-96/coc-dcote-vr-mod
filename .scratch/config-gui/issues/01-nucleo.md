# 01: Núcleo da GUI de configuração

**What to build:** uma janela (Python + PySide6, PT-BR) com as 9 abas (Geral/Display, Controles, Conforto, Braços/Armas, Interação, Lanterna, Luz/Sombras, Teclas, Avançado). Edita o `cocvr.ini` no lugar, sem tocar em comentários, ordem ou chaves desconhecidas, e grava ao clicar em Aplicar. Um esquema JSON guarda rótulo, tooltip (?) em PT-BR, padrão, faixa, unidade e dependências de cada chave. Campos diferentes do padrão ficam marcados e os dependentes ficam desabilitados com explicação. Acha o ini do jogo sozinho (com botão Procurar), relê ao ganhar foco e avisa se o jogo estiver aberto ao Aplicar. Widgets simples (slider, caixa, dropdown).

**Blocked by:** None (can start immediately)

**Status:** done (PySide6 6.12.1 tem wheel para Python 3.14; rodar: `python -m cocvr_config` em gui/)

- [x] Existe wheel do PySide6 para o Python 3.14 (senão, registrar a alternativa)
- [x] Ida e volta do ini preserva comentários, ordem e chaves desconhecidas (teste)
- [x] Teste falha se alguma chave do `src/cocvr/cocvr.ini` não estiver no esquema
- [x] Valores fora da faixa são limitados
- [x] Tooltip em todos os itens
- [x] Relê o ini ao ganhar foco; aviso com o jogo aberto
