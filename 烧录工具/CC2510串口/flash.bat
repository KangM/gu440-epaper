@echo off
chcp 65001 >nul
cd /d "%~dp0"
set PY=python
%PY% -V >nul 2>nul || set PY=py -3
%PY% flash_menu.py %*
if "%~1"=="" pause
