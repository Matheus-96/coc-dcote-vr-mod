@echo off
rem Gera build\gui\cocvr-config.exe (unico, sem Python na maquina de destino). Precisa de: pip install pyinstaller PySide6
setlocal
cd /d %~dp0..\gui
python -m PyInstaller --noconfirm --clean --onefile --windowed --name cocvr-config ^
  --distpath ..\build\gui --workpath ..\build\gui-work --specpath ..\build\gui-work ^
  --paths . ^
  --add-data "%CD%\cocvr_config\schema.json;cocvr_config" ^
  --add-data "%CD%\cocvr_config\default.ini;cocvr_config" ^
  --exclude-module PySide6.QtWebEngineCore --exclude-module PySide6.QtQml --exclude-module PySide6.QtQuick ^
  --exclude-module PySide6.Qt3DCore --exclude-module PySide6.QtMultimedia --exclude-module PySide6.QtPdf ^
  --exclude-module PySide6.QtCharts --exclude-module PySide6.QtDataVisualization ^
  launcher.py || exit /b 1
echo Gerado build\gui\cocvr-config.exe
