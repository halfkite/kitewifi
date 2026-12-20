@echo off
chcp 65001 >nul
cd /d "%~dp0"
if not exist kitewifi.exe (
  echo kitewifi.exe not found next to this script.
  pause
  exit /b 1
)
echo Running kitewifi self test...
kitewifi.exe --selftest
echo.
echo Report saved to %%LOCALAPPDATA%%\Kwifi\data\selftest.txt
echo (or next to the exe if that folder is not writable)
pause
