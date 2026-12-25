@echo off
rem Runs in the guest, elevated: dwmrediretw start | stop <tag>. Traces Microsoft-Windows-Dwm-Redir (docs/dwmredir.md section 10) to
rem C:\dwm_test\etw\<tag>.etl and dumps it to <tag>.csv with tracerpt. Every event is keyword 0x8000000000000001, level 4.
set ACT=%~1
set TAG=%~2
set OUT=C:\dwm_test\etw
if "%ACT%"=="start" goto start
logman stop dwmredirtrace -ets >> %OUT%\%TAG%.log 2>&1
tracerpt %OUT%\%TAG%.etl -o %OUT%\%TAG%.csv -of CSV -y >> %OUT%\%TAG%.log 2>&1
exit /b 0

:start
mkdir %OUT% 2>nul
del /q %OUT%\%TAG%.* 2>nul
logman stop dwmredirtrace -ets >nul 2>&1
logman start dwmredirtrace -p {57E0B31D-DE8C-4181-BCD1-F70E880B49FC} 0x8000000000000001 5 -o %OUT%\%TAG%.etl -bs 1024 -nb 64 256 -ets > %OUT%\%TAG%.log 2>&1
exit /b 0
