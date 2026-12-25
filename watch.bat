@echo off
cd /d "%~dp0"
title Dropa watch
echo Waiting for build requests. Close this window to stop.

:loop
if not exist build.request goto :wait
del build.request
if exist build.result del build.result
rem ask Dropa to close (it saves first), so the exe can be replaced
taskkill /im Dropa.exe >nul 2>&1
timeout /t 3 /nobreak >nul
call build.bat watch
>build.result echo %ERRORLEVEL%
echo.
echo Waiting for build requests. Close this window to stop.

:wait
timeout /t 2 /nobreak >nul
goto :loop
