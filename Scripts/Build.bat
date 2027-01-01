@echo off
rem Double-click this, or run it with the options listed in Build.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Build.ps1" %*
set RESULT=%ERRORLEVEL%
pause
exit /b %RESULT%
