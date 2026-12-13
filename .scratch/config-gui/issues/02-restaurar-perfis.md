# 02: Restaurar, backups e perfis

**What to build:** botões de restaurar o padrão por campo, por aba e global (com confirmação). Antes de qualquer restauração global, grava `cocvr.ini.bak-AAAAMMDD-HHMMSS` ao lado do ini. Caixa "manter meu ajuste de armas ([ArmsGrip]) e altura dos olhos", marcada por padrão. Menu Backups lista e restaura as cópias. O ini padrão fica embutido na GUI. Perfis nomeados (ex.: Padrão, Conforto máximo) salvos em arquivos separados: salvar, carregar, apagar.

**Blocked by:** 01

**Status:** done (rodar testes: `python -m pytest` em gui/; ini padrão embutido = `gui/cocvr_config/default.ini`, cópia do cocvr.ini do HEAD; atualizar junto quando o ini do mod mudar)

- [x] Reset global grava o backup antes e deixa o ini igual ao padrão embutido (comentários inclusos)
- [x] Com a caixa marcada, `[ArmsGrip]` e `EyeOffsetCm` sobrevivem ao reset
- [x] Restaurar um backup devolve exatamente o ini salvo
- [x] Perfil salvo e carregado reproduz os mesmos valores
