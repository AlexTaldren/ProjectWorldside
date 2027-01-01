@echo off
rem Two bots fight each other. Double-click this, or run it with the options listed in JoinTest.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0JoinTest.ps1" -Fight %*
set RESULT=%ERRORLEVEL%
pause
exit /b %RESULT%
