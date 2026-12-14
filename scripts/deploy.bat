@echo off
rem Copia o plugin para o jogo (Engine\scripts). Mantem o cocvr.ini existente.
setlocal
set GAME=C:\GOG Games\Call of Cthulhu - DCotE\Engine\scripts
cd /d %~dp0..
if not exist "build\src\cocvr\cocvr.asi" (echo Rode scripts\build.bat primeiro & exit /b 1)
copy /Y "build\src\cocvr\cocvr.asi" "%GAME%\cocvr.asi" || exit /b 1
copy /Y "torch.obj" "%GAME%\torch.obj" || exit /b 1
copy /Y "build\src\capture\cocvr-capture.exe" "%GAME%\cocvr-capture.exe" || exit /b 1
if exist "build\gui\cocvr-config.exe" (copy /Y "build\gui\cocvr-config.exe" "%GAME%\cocvr-config.exe" || exit /b 1) else echo AVISO: rode scripts\build-gui.bat para instalar a GUI
if not exist "%GAME%\cocvr.ini" copy "src\cocvr\cocvr.ini" "%GAME%\cocvr.ini"
echo Instalado em %GAME%
