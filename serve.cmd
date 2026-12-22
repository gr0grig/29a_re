@echo off
rem serve.cmd   shows the browser version (build\web, made by "make web" in WSL) at http://localhost:8029/
rem Needs Python.  The pages work only as long as this window is open.
cd /d "%~dp0"
if not exist build\web\index.html echo build\web is missing: run "make web" in WSL first & pause & exit /b 1
set "PY="
for %%p in (python.exe py.exe) do if not defined PY %%p -c "" >nul 2>nul && set "PY=%%p"
if not defined PY echo Python not found & pause & exit /b 1
echo Keep this window open while you read.  Ctrl+C ends the server.
start "" http://localhost:8029/
%PY% -m http.server 8029 --bind 127.0.0.1 --directory build\web
pause
