@echo off
REM Double-click to run the scripted check instead of the interactive session.
REM Audacity will record for a few seconds.
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0audacity-remote.ps1" -SelfTest %*
echo.
pause
