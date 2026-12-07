@echo off
rem =====================================================================
rem  dcGetter - batch collection script for Windows intranets
rem
rem  Put this file next to dcGetter.exe, then run it (or call it from a
rem  logon script).  One <HOSTNAME>.txt is produced per machine.
rem
rem  Usage:
rem     collect.bat                        write to the current folder
rem     collect.bat \\server\share\asset   write to a share
rem
rem  NOTE: this file is kept pure ASCII on purpose.  A .bat containing
rem  UTF-8 Chinese comments breaks on a GBK console because cmd.exe reads
rem  the file bytes with the OEM code page.
rem =====================================================================
setlocal enabledelayedexpansion

set "OUTDIR=%~1"
if "%OUTDIR%"=="" set "OUTDIR=%~dp0"

set "EXE=%~dp0dcGetter.exe"
if not exist "%EXE%" (
    echo [ERROR] dcGetter.exe not found next to this script.
    exit /b 1
)

set "HOST="
for /f "usebackq delims=" %%H in (`"%EXE%" -k host`) do set "HOST=%%H"
if not defined HOST set "HOST=unknown"

set "TARGET=%OUTDIR%\%HOST%.txt"

"%EXE%" -c -o "%TARGET%"
if errorlevel 1 (
    echo [FAILED] cannot write %TARGET%
    exit /b 1
)

echo [OK] %HOST%  -^>  %TARGET%
exit /b 0
