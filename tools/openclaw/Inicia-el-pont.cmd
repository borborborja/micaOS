@echo off
cd /d "%~dp0"
where py >nul 2>nul
if errorlevel 1 (
  python -B start.py %*
) else (
  py -3 -B start.py %*
)
if errorlevel 1 pause
