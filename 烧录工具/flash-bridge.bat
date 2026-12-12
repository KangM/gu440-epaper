@echo off
chcp 65001 >nul
setlocal
cd /d "%~dp0"
set PORT=%~1
if "%PORT%"=="" set PORT=COM4
set BIN=%~dp0..\dist\gu440-c3-bridge.bin
set PY=python
%PY% -V >nul 2>nul || set PY=py -3
set ESP=%PY% -m esptool
%ESP% version >nul 2>nul || if exist "%USERPROFILE%\.platformio\packages\tool-esptoolpy\esptool.py" set ESP=%PY% "%USERPROFILE%\.platformio\packages\tool-esptoolpy\esptool.py"

if not exist "%BIN%" (
  echo [错误] 找不到镜像: %BIN%
  pause
  exit /b 1
)

echo 端口 %PORT%，镜像 %BIN%
echo.
%ESP% --chip esp32c3 -p %PORT% -b 460800 write_flash 0x0 "%BIN%"
if errorlevel 1 (
  echo.
  echo [失败] 上面是 esptool 的原话。常见三种原因：
  echo   1) 端口不对，例如实际是 COM5：flash-bridge.bat COM5
  echo   2) 板子没进下载模式：按住 BOOT 再点一下 EN/RST，看到等待后松开 BOOT
  echo   3) 当前 python 没装 esptool：pip install esptool
)
echo.
pause
