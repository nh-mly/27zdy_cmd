@echo off
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\demo.ps1" %*
if errorlevel 1 (
    echo.
    echo Demo startup failed. Keep this error message for troubleshooting.
    pause
)
