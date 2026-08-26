@echo off
REM Double-click to drive Audacity recording from the keyboard.
REM -ExecutionPolicy Bypass so an unsigned script runs without changing machine policy.
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0audacity-remote.ps1" %*
echo.
pause
