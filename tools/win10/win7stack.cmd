@echo off
rem Windows 7 VM, in the guest, elevated (docs/win10-plan.md, Phase 2 exit: the portable stack in a real session).
rem   win7stack save            copies System32's dwm.exe, uDWM.dll, dwmcore.dll and dwmredir.dll (whatever is installed)
rem                             to C:\opendwm_test\saved, once: an existing saved copy is never overwritten.
rem   win7stack install <dir>   installs those four from <dir> (the DWM restarts: uxsms is stopped around the copy), and
rem                             OpenDWM's rdsdwmdr.dll when <dir> has it (docs/rdp-plan.md: remote sessions; Windows 7
rem                             has none of its own, so there is nothing to save, and "saved" leaves it, unused).
rem   win7stack saved           puts the saved set back.
rem dwmapi.dll is never touched. The sister projects' saved sets (C:\dwm_test\saved, C:\dwmapi_test\saved) are not used.
rem vmrun quotes each argument, hence %~1 and %~2.
set ACT=%~1
set SRC=%~2
set SYS=C:\Windows\System32
set SAVE=C:\opendwm_test\saved
if "%ACT%"=="save" goto save
if "%ACT%"=="install" goto install
if "%ACT%"=="saved" (set SRC=%SAVE%& goto install)
echo bad action & exit /b 2

:save
mkdir %SAVE% 2>nul
for %%F in (dwm.exe uDWM.dll dwmcore.dll dwmredir.dll) do if not exist %SAVE%\%%F copy /y %SYS%\%%F %SAVE%\%%F
exit /b 0

:install
for %%F in (dwm.exe uDWM.dll dwmcore.dll dwmredir.dll) do if not exist %SRC%\%%F (echo missing %SRC%\%%F & exit /b 3)
net stop uxsms
for %%F in (dwm.exe uDWM.dll dwmcore.dll dwmredir.dll) do takeown /f %SYS%\%%F >nul & icacls %SYS%\%%F /grant Administrators:F >nul
for %%F in (dwm.exe uDWM.dll dwmcore.dll dwmredir.dll) do copy /y %SRC%\%%F %SYS%\%%F
if exist %SRC%\rdsdwmdr.dll copy /y %SRC%\rdsdwmdr.dll %SYS%\rdsdwmdr.dll
net start uxsms
exit /b 0
