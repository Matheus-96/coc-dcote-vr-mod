@echo off
rem Instala o mod VR: copia Engine\scripts para a pasta do jogo. Nao sobrescreve o cocvr.ini existente.
rem Uso: duplo clique (acha o jogo sozinho) ou instalar.bat "C:\caminho\do\jogo"
setlocal
set GAME=%~1
if "%GAME%"=="" for %%K in ("HKLM\SOFTWARE\WOW6432Node\GOG.com\Games\1189711155" "HKLM\SOFTWARE\GOG.com\Games\1189711155") do if "%GAME%"=="" for /f "tokens=2,*" %%A in ('reg query %%K /v path 2^>nul ^| find "path"') do set GAME=%%B
if "%GAME%"=="" set GAME=C:\GOG Games\Call of Cthulhu - DCotE
if not exist "%GAME%\Engine\scripts" (
  echo Jogo nao encontrado em "%GAME%". Rode: instalar.bat "pasta do jogo"
  echo ^(precisa do HD Patch instalado: ele cria Engine\scripts^)
  pause & exit /b 1
)
set SRC=%~dp0Engine\scripts
set DST=%GAME%\Engine\scripts
copy /Y "%SRC%\cocvr.asi" "%DST%\" >nul || goto :erro
copy /Y "%SRC%\torch.obj" "%DST%\" >nul || goto :erro
copy /Y "%SRC%\cocvr-config.exe" "%DST%\" >nul || goto :erro
copy /Y "%SRC%\cocvr-capture.exe" "%DST%\" >nul || goto :erro
if not exist "%DST%\cocvr.ini" (copy "%SRC%\cocvr.ini" "%DST%\" >nul && echo cocvr.ini novo criado) else echo cocvr.ini existente mantido
powershell -NoProfile -Command "$s=(New-Object -ComObject WScript.Shell).CreateShortcut('%GAME%\Configurar CoC VR.lnk'); $s.TargetPath='%DST%\cocvr-config.exe'; $s.WorkingDirectory='%DST%'; $s.Save()" && echo Atalho criado: Configurar CoC VR
echo.
echo Instalado em "%DST%".
echo Para ajustar: atalho "Configurar CoC VR" na pasta do jogo.
pause & exit /b 0
:erro
echo Falha ao copiar. Feche o jogo e tente de novo.
pause & exit /b 1
