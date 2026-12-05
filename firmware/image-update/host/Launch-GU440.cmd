@echo off
setlocal
set "PYTHONUTF8=1"
set "GU440_RUNTIME=%LOCALAPPDATA%\VusionImageTool\venv"
set "GU440_PYTHON=%GU440_RUNTIME%\Scripts\python.exe"
if exist "%GU440_PYTHON%" goto dependencies
py -m venv "%GU440_RUNTIME%"
if errorlevel 1 goto failed
:dependencies
"%GU440_PYTHON%" -c "import PIL.ImageTk, pyocd, cryptography"
if not errorlevel 1 goto launch
"%GU440_PYTHON%" -m pip install -r "%~dp0requirements.txt"
if errorlevel 1 goto failed
:launch
"%GU440_PYTHON%" "%~dp0image_tool.py" %*
if not errorlevel 1 exit /b 0
:failed
pause
exit /b 1
