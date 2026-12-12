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

rem 合并镜像在 0x8000 处有分区表（magic AAh 50h）。app-only 的 firmware.bin
rem 烧到 0x0 会覆盖 bootloader，芯片复位后不启动，串口也再也不枚举。
%PY% -c "import sys;d=open(sys.argv[1],'rb').read();sys.exit(0 if len(d)>0x9000 and d[0x8000:0x8002]==b'\xaa\x50' else 1)" "%BIN%"
if errorlevel 1 (
  echo [错误] 这个 bin 不是合并镜像，0x8000 处没有分区表。
  echo        烧进去会覆盖 bootloader，芯片起不来。请换 dist 里的合并版。
  pause
  exit /b 1
)

echo 端口 %PORT%，镜像 %BIN%
echo.
%ESP% --chip esp32c3 -p %PORT% -b 460800 --before default_reset --after hard_reset write_flash 0x0 "%BIN%"
if errorlevel 1 (
  echo.
  echo [失败] 上面是 esptool 的原话。常见原因：
  echo   1. 端口不对，例如实际是 COM5：flash-bridge.bat COM5
  echo   2. 板子没进下载模式：按住 BOOT 再点一下 EN/RST，出现 Connecting 后松开 BOOT
  echo   3. 当前 python 没装 esptool：pip install esptool
)
echo.
pause
