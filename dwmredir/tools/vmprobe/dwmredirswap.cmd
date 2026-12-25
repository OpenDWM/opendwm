@echo off
rem Runs in the guest, elevated, on the genuine stack. dwmredirswap tape: the recording proxy in front of the genuine DLL.
rem genuine: the genuine DLL back. The DWM restarts each time. The genuine DLL stays in System32 as dwmredir_orig.dll.
rem Our dwmredir.dll only runs with our other modules: install the whole stack with tools\win10\win7stack.cmd (repository root).
set ACT=%~1
set SYS=C:\Windows\System32
net stop uxsms
takeown /f %SYS%\dwmredir.dll
icacls %SYS%\dwmredir.dll /grant Administrators:F
if not exist %SYS%\dwmredir_orig.dll copy /y %SYS%\dwmredir.dll %SYS%\dwmredir_orig.dll
if "%ACT%"=="tape" copy /y C:\dwm_test\dwmtape.dll %SYS%\dwmredir.dll
if "%ACT%"=="genuine" copy /y %SYS%\dwmredir_orig.dll %SYS%\dwmredir.dll
net start uxsms
exit /b 0
