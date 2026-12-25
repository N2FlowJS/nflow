@echo off
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" %*
if errorlevel 1 (
  echo Installation failed.
  pause
  exit /b 1
)
echo.
echo nflow installed successfully!
pause
