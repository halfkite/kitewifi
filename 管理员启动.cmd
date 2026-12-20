@echo off
cd /d "%~dp0"
echo Starting kitewifi as administrator...
echo Click YES on the UAC window that appears.
powershell -NoProfile -Command "Start-Process -FilePath '%~dp0kitewifi.exe' -Verb RunAs"
echo.
echo If kitewifi is already running as administrator, just close this window.
timeout /t 3 >nul
