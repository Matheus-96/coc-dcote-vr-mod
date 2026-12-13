# 02: Restaurar, backups e perfis

**What to build:** botões de restaurar o padrão por campo, por aba e global (com confirmação). Antes de qualquer restauração global, grava `cocvr.ini.bak-AAAAMMDD-HHMMSS` ao lado do ini. Caixa "manter meu ajuste de armas ([ArmsGrip]) e altura dos olhos", marcada por padrão. Menu Backups lista e restaura as cópias. O ini padrão fica embutido na GUI. Perfis nomeados (ex.: Padrão, Conforto máximo) salvos em arquivos separados: salvar, carregar, apagar.

**Blocked by:** 01

**Status:** ready-for-agent

- [ ] Reset global grava o backup antes e deixa o ini igual ao padrão embutido (comentários inclusos)
- [ ] Com a caixa marcada, `[ArmsGrip]` e `EyeOffsetCm` sobrevivem ao reset
- [ ] Restaurar um backup devolve exatamente o ini salvo
- [ ] Perfil salvo e carregado reproduz os mesmos valores
