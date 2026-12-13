@echo off
rem Monta dist\coc-vr\ (e dist\coc-vr.zip) pronto para entregar. Rode build.bat e build-gui.bat antes.
rem A pasta espelha a raiz do jogo: basta copiar o conteudo dela por cima da pasta do jogo.
setlocal
cd /d %~dp0..
set OUT=dist\coc-vr
if not exist "build\src\cocvr\cocvr.asi" (echo Rode scripts\build.bat primeiro & exit /b 1)
if not exist "build\gui\cocvr-config.exe" (echo Rode scripts\build-gui.bat primeiro & exit /b 1)
if exist dist rmdir /s /q dist
mkdir "%OUT%\Engine\scripts" || exit /b 1
copy /Y "build\src\cocvr\cocvr.asi" "%OUT%\Engine\scripts\" >nul || exit /b 1
copy /Y "torch.obj" "%OUT%\Engine\scripts\" >nul || exit /b 1
copy /Y "build\gui\cocvr-config.exe" "%OUT%\Engine\scripts\" >nul || exit /b 1
copy /Y "src\cocvr\cocvr.ini" "%OUT%\Engine\scripts\" >nul || exit /b 1
copy /Y "scripts\instalar.bat" "%OUT%\" >nul || exit /b 1
copy /Y "scripts\LEIA-ME.txt" "%OUT%\" >nul || exit /b 1
powershell -NoProfile -Command "Compress-Archive -Path 'dist\coc-vr\*' -DestinationPath 'dist\coc-vr.zip' -Force" || exit /b 1
echo Gerado dist\coc-vr\ e dist\coc-vr.zip
