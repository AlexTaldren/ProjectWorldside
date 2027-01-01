@echo off
rem Play against bots. Double-click this, or run it with the options listed in Play.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0Play.ps1" %*
set RESULT=%ERRORLEVEL%
pause
exit /b %RESULT%
