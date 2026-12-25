@echo off
rem Builds dwmtape into build\tape\dwmredir.dll with no CRT, so it runs on Windows 7. Run from the project root.
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build\tape mkdir build\tape
cl /nologo /c /O2 /GS- /Zl /W3 /std:c++17 /Zc:threadSafeInit- /Fobuild\tape\dwmtape.obj tools\vmprobe\dwmtape.cpp || exit /b 1
link /nologo /DLL /NODEFAULTLIB /ENTRY:TapeEntry /DEF:tools\vmprobe\dwmtape.def /OUT:build\tape\dwmredir.dll /IMPLIB:build\tape\dwmtape.lib /SUBSYSTEM:WINDOWS,6.1 /OSVERSION:6.1 build\tape\dwmtape.obj kernel32.lib || exit /b 1
