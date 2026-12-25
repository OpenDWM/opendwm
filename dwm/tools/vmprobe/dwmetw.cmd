@echo off
rem Runs in the guest, elevated: dwmetw start | stop <tag>. Traces the providers dwm.exe writes to (Dwm-Dwm, Dwm-Udwm) to C:\dwm_test\etw\<tag>.etl and
rem dumps the events to <tag>.csv with tracerpt. dwm.exe's events test keyword 0x8000000000000001 at level 4. vmrun quotes arguments, hence %~1.
set ACT=%~1
set TAG=%~2
set OUT=C:\dwm_test\etw
if "%ACT%"=="start" goto start
logman stop dwmtrace -ets >> %OUT%\%TAG%.log 2>&1
tracerpt %OUT%\%TAG%.etl -o %OUT%\%TAG%.csv -of CSV -y >> %OUT%\%TAG%.log 2>&1
exit /b 0

:start
mkdir %OUT% 2>nul
del /q %OUT%\%TAG%.* 2>nul
logman stop dwmtrace -ets >nul 2>&1
logman start dwmtrace -p {bc2eeeec-b77a-4a52-b6a4-dffb1b1370cb} 0x8000000000000001 5 -o %OUT%\%TAG%.etl -bs 1024 -nb 64 256 -ets > %OUT%\%TAG%.log 2>&1
logman update trace dwmtrace -p {98583af0-fc93-4e71-96d5-9f8da716c6b8} 0x8000000000000001 5 -ets >> %OUT%\%TAG%.log 2>&1
exit /b 0
