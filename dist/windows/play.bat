@echo off
rem OpenBF1942-Plus launcher.
rem   play.bat                       the original main menu (Singleplay, Instant battle: a skirmish)
rem   play.bat <level> [options]     e.g. play.bat Wake --play 1, play.bat Market_Garden --play 2 --drive Sherman
rem The Battlefield 1942 folder (the one with Mods\) is asked once and kept in bf1942_dir.txt.
rem Console output is also written to play.log: attach it to bug reports.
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
if "%~1"=="" (set "ARGS=--menu") else (set ARGS=%*)
if exist update.txt del update.txt
set OBF_LAUNCHER=1
obf_mapview.exe "%BF1942_DIR%" bf1942 %ARGS% 2>&1 | powershell -NoProfile -Command "$input | Tee-Object -FilePath play.log"
rem One line, read before it runs: update.ps1 replaces this very file.
if exist update.txt powershell -NoProfile -ExecutionPolicy Bypass -File update.ps1 & call "%~f0" & exit /b
pause
