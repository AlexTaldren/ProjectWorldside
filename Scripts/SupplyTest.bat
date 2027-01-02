@echo off
rem Four bots bring energy to bases that run low. Double-click this, or run it with the options listed in JoinTest.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0JoinTest.ps1" -Supply -Bots 4 %*
set RESULT=%ERRORLEVEL%
pause
exit /b %RESULT%
