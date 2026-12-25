@echo off
rem Builds dwmlaunch.exe (no CRT, KERNEL32 and USER32) and dwmtape10.dll (no CRT, KERNEL32 only) into build\tape10\.
rem Run from the repository root.
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build\tape10 mkdir build\tape10
set CF=/nologo /c /O2 /GS- /Zl /W4 /std:c++17 /Zc:threadSafeInit- /D_UNICODE /DUNICODE
cl %CF% /Fobuild\tape10\dwmtape10.obj tools\win10\tape10\dwmtape10.cpp || exit /b 1
link /nologo /DLL /NODEFAULTLIB /ENTRY:Tape10Entry /OUT:build\tape10\dwmtape10.dll /SUBSYSTEM:WINDOWS build\tape10\dwmtape10.obj kernel32.lib || exit /b 1
cl %CF% /Fobuild\tape10\dwmlaunch.obj tools\win10\tape10\dwmlaunch.cpp || exit /b 1
link /nologo /NODEFAULTLIB /ENTRY:LaunchEntry /OUT:build\tape10\dwmlaunch.exe /SUBSYSTEM:WINDOWS build\tape10\dwmlaunch.obj kernel32.lib user32.lib || exit /b 1
