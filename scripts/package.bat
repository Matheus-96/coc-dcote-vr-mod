@echo off
rem Monta dist\coc-vr\ e dist\cocvr-vX.Y.Z.zip. Uso: scripts\package.bat X.Y.Z   (rode build-gui.bat antes)
rem A pasta espelha a raiz do jogo. Variavel ASI = caminho de outro cocvr.asi (padrao: build\src\cocvr\cocvr.asi).
setlocal
cd /d %~dp0..
set VER=%1
if "%VER%"=="" (echo Uso: scripts\package.bat X.Y.Z & exit /b 1)
set ASIF=%ASI%
if "%ASIF%"=="" set ASIF=build\src\cocvr\cocvr.asi
if not exist "%ASIF%" (echo cocvr.asi nao encontrado: %ASIF% & exit /b 1)
if not exist "build\gui\cocvr-config.exe" (echo Rode scripts\build-gui.bat primeiro & exit /b 1)
set OUT=dist\coc-vr
if exist dist rmdir /s /q dist
mkdir "%OUT%\Engine\scripts" || exit /b 1
copy /Y "%ASIF%" "%OUT%\Engine\scripts\cocvr.asi" >nul || exit /b 1
copy /Y "torch.obj" "%OUT%\Engine\scripts\" >nul || exit /b 1
copy /Y "build\src\capture\cocvr-capture.exe" "%OUT%\Engine\scripts\" >nul || exit /b 1
copy /Y "build\gui\cocvr-config.exe" "%OUT%\Engine\scripts\" >nul || exit /b 1
git show HEAD:src/cocvr/cocvr.ini > "%OUT%\Engine\scripts\cocvr.ini" || exit /b 1
copy /Y "scripts\instalar.bat" "%OUT%\" >nul || exit /b 1
copy /Y "scripts\LEIA-ME.txt" "%OUT%\" >nul || exit /b 1
copy /Y "CHANGELOG.md" "%OUT%\cocvr-CHANGELOG.md" >nul || exit /b 1
xcopy /E /I /Q "scripts\licencas" "%OUT%\cocvr-licencas" >nul || exit /b 1
powershell -NoProfile -Command "Compress-Archive -Path 'dist\coc-vr\*' -DestinationPath 'dist\cocvr-v%VER%.zip' -Force" || exit /b 1
echo Gerado dist\cocvr-v%VER%.zip
