@echo off
rem Four bots fight over the bases. Double-click this, or run it with the options listed in JoinTest.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0JoinTest.ps1" -Capture -Bots 4 %*
set RESULT=%ERRORLEVEL%
pause
exit /b %RESULT%
