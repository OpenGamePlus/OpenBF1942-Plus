@echo off
rem OpenBF1942-Plus server: original Battlefield 1942 clients and our own window can join it.
rem   server.bat                     Berlin, conquest with bots
rem   server.bat <level> [options]   e.g. server.bat El_Alamein --max-players 32 --time-limit 20
rem The Battlefield 1942 folder is asked once and kept in bf1942_dir.txt, shared with play.bat.
rem Output is also written to server.log: attach it to bug reports (it shows IP addresses and player names).
setlocal
cd /d "%~dp0"
set "BF1942_DIR="
if exist "%~dp0..\Mods\bf1942" set "BF1942_DIR=%~dp0.."
if exist "%~dp0Mods\bf1942" set "BF1942_DIR=%~dp0."
if exist bf1942_dir.txt set /p BF1942_DIR=<bf1942_dir.txt
:ask
if not defined BF1942_DIR set /p "BF1942_DIR=Battlefield 1942 folder (the one with Mods), e.g. C:\Games\Battlefield 1942: "
if not defined BF1942_DIR goto ask
set "BF1942_DIR=%BF1942_DIR:"=%"
if not exist "%BF1942_DIR%\Mods\bf1942" (
    echo Not found: "%BF1942_DIR%\Mods\bf1942"
    set "BF1942_DIR="
    if exist bf1942_dir.txt del bf1942_dir.txt
    goto ask
)
> bf1942_dir.txt echo %BF1942_DIR%
if "%~1"=="" (set "ARGS=Berlin") else (set ARGS=%*)
echo To join with the original game, in another command prompt in its folder:
echo   BF1942.exe +restart 1 +game bf1942 +joinServer SERVER_IP:14567 +isInternet 0
echo SERVER_IP: this PC's address (ipconfig), or 127.0.0.1 on this same PC. Ctrl+C stops the server.
obf_server.exe "%BF1942_DIR%" bf1942 %ARGS% 2>&1 | powershell -NoProfile -Command "$input | Tee-Object -FilePath server.log"
pause
