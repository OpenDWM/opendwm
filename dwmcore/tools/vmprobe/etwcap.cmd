@echo off
rem Runs in the guest, elevated: etwcap <tag> [seconds]. Traces the Dwm-Core provider of the running DWM to C:\dwmcore_test\etw\<tag>.etl
rem and writes a dump of the events next to it (tracerpt). etwcompare.py compares the counts of two runs.
set TAG=%1
set SECS=%2
if "%SECS%"=="" set SECS=20
mkdir C:\dwmcore_test\etw 2>nul
del /q C:\dwmcore_test\etw\%TAG%.* 2>nul
logman stop dwmcoretrace -ets >nul 2>&1
logman start dwmcoretrace -p {8C9DD1AD-E6E5-4B07-B455-684A9D879900} 0x8000000000000001 5 -o C:\dwmcore_test\etw\%TAG%.etl -bs 1024 -nb 64 256 -ets > C:\dwmcore_test\etw\%TAG%.log 2>&1
ping -n %SECS% 127.0.0.1 >nul
logman stop dwmcoretrace -ets >> C:\dwmcore_test\etw\%TAG%.log 2>&1
tracerpt C:\dwmcore_test\etw\%TAG%.etl -o C:\dwmcore_test\etw\%TAG%.csv -of CSV -y >> C:\dwmcore_test\etw\%TAG%.log 2>&1
exit /b 0
