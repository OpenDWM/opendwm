@echo off
rem Runs in the guest, elevated: dwmapietw start | stop <tag>. Traces Microsoft-Windows-Dwm-Api {92ae46d7-6d9c-4727-9ed5-e49af9c24cbf}, the provider
rem every dwmapi export writes its Api*_Start/Stop events to (keyword 0x8000000000000001, level 4; docs/dwmapi.md section 11), to
rem C:\dwmapi_test\etw\<tag>.etl, and dumps it to <tag>.csv with tracerpt. Every process that calls dwmapi shows up: filter by the probe's pid.
set ACT=%~1
set TAG=%~2
set OUT=C:\dwmapi_test\etw
if "%ACT%"=="start" goto start
logman stop dwmapitrace -ets >> %OUT%\%TAG%.log 2>&1
tracerpt %OUT%\%TAG%.etl -o %OUT%\%TAG%.csv -of CSV -y >> %OUT%\%TAG%.log 2>&1
exit /b 0

:start
mkdir %OUT% 2>nul
del /q %OUT%\%TAG%.* 2>nul
logman stop dwmapitrace -ets >nul 2>&1
logman start dwmapitrace -p {92ae46d7-6d9c-4727-9ed5-e49af9c24cbf} 0x8000000000000001 5 -o %OUT%\%TAG%.etl -bs 1024 -nb 64 256 -ets > %OUT%\%TAG%.log 2>&1
exit /b 0
