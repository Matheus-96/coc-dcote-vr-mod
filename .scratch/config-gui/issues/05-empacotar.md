# 05: Empacotar, entregar e documentar

**What to build:** script de build da GUI em `scripts/` que gera um .exe único. O deploy copia o .exe junto do `cocvr.asi`. Registrar a decisão em `docs/04-decisoes.md` e uma entrada no diário.

**Blocked by:** 02

**Status:** done (build: `scripts\build-gui.bat`; testado só nesta máquina, que tem Python)

- [ ] O .exe abre numa máquina sem Python e edita o ini do jogo
- [x] O `deploy.bat` instala o .exe sem sobrescrever o `cocvr.ini` existente
- [x] Decisão e diário atualizados
