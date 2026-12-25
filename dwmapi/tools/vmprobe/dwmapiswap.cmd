@echo off
rem Runs in the guest, elevated: dwmapiswap install <dir> | orig | status. Layer 8 (docs/plan.md): System32's dwmapi.dll replaced.
rem Our dwmapi.dll runs on our stack only (tools\win10\win7stack.cmd install first); Windows' own runs on either.
rem install  keeps the genuine System32\dwmapi.dll as System32\dwmapi_orig.dll (once: an existing copy is never overwritten), then
rem          puts <dir>\dwmapi.dll in its place. The file in use is renamed, not overwritten, so running processes keep the old one;
rem          every process started afterwards (and everything after a reboot or logoff) loads the new one.
rem orig     puts System32\dwmapi_orig.dll back the same way.
rem status   prints the size and the first bytes of the hash of both files.
rem SysWOW64\dwmapi.dll is never touched (the 32-bit DLL stays genuine). Take a VM snapshot before install: explorer, logon and dwm.exe
rem load this DLL. A renamed old file that is still in use is deleted at the next reboot (MoveFileEx is not available here, so
rem it stays as dwmapi_old_*.dll until removed by hand).
set ACT=%~1
set SYS=C:\Windows\System32
if "%ACT%"=="install" goto install
if "%ACT%"=="orig" goto orig
if "%ACT%"=="status" goto status
echo bad action & exit /b 2

:install
if "%~2"=="" (echo missing dir & exit /b 2)
if not exist "%~2\dwmapi.dll" (echo missing %~2\dwmapi.dll & exit /b 3)
takeown /f %SYS%\dwmapi.dll >nul
icacls %SYS%\dwmapi.dll /grant Administrators:F >nul
if not exist %SYS%\dwmapi_orig.dll copy /y %SYS%\dwmapi.dll %SYS%\dwmapi_orig.dll >nul
call :replace "%~2\dwmapi.dll"
goto status

:orig
if not exist %SYS%\dwmapi_orig.dll (echo missing %SYS%\dwmapi_orig.dll & exit /b 3)
takeown /f %SYS%\dwmapi.dll >nul
icacls %SYS%\dwmapi.dll /grant Administrators:F >nul
call :replace "%SYS%\dwmapi_orig.dll"
goto status

:replace
set OLD=dwmapi_old_%RANDOM%%RANDOM%.dll
ren %SYS%\dwmapi.dll %OLD% || exit /b 4
copy /y "%~1" %SYS%\dwmapi.dll >nul || (ren %SYS%\%OLD% dwmapi.dll & exit /b 5)
del %SYS%\%OLD% 2>nul
exit /b 0

:status
for %%F in (%SYS%\dwmapi.dll %SYS%\dwmapi_orig.dll) do if exist %%F (echo %%~nxF %%~zF) else (echo %%~nxF missing)
certutil -hashfile %SYS%\dwmapi.dll SHA1 | findstr /v ":"
exit /b 0
