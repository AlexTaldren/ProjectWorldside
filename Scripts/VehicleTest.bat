@echo off
rem Four bots fight with tanks, aircraft and big creatures. Double-click this, or run it with the options listed in JoinTest.ps1.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0JoinTest.ps1" -Vehicles -Bots 4 %*
set RESULT=%ERRORLEVEL%
pause
exit /b %RESULT%
