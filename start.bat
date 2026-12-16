@echo off
setlocal
title Damage Optimiser
cd /d "%~dp0"

where node >nul 2>nul
if errorlevel 1 goto missing
node -e "const [a, b] = process.versions.node.split('.').map(Number); process.exit(a > 20 || (a === 20 && b >= 10) ? 0 : 1)"
if errorlevel 1 goto old

if not exist "app\main.mjs" goto unzip

rem Uses the PC's proxy if HTTPS_PROXY is set. Does nothing otherwise.
set NODE_USE_ENV_PROXY=1
if not defined NO_PROXY set NO_PROXY=127.0.0.1,localhost

node app\main.mjs
if errorlevel 1 pause
exit /b

:missing
echo.
echo   Damage Optimiser needs Node.js, which is not installed on this PC.
echo   1. Get the LTS version from https://nodejs.org
echo   2. Install it
echo   3. Double-click start.bat again
echo.
pause
exit /b 1

:old
echo.
echo   Your Node.js is too old. Damage Optimiser needs version 20.10 or newer.
echo   Get the LTS version from https://nodejs.org, then double-click start.bat again.
echo.
pause
exit /b 1

:unzip
echo.
echo   Some files are missing. Unzip the whole download into a folder first,
echo   then double-click start.bat in that folder.
echo.
pause
exit /b 1
