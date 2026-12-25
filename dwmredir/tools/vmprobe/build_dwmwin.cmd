@echo off
rem Builds the guest's window driver into build\vmprobe\dwmwin.exe, static CRT, for Windows 7. Run from the project root.
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build\vmprobe mkdir build\vmprobe
cl /nologo /O2 /MT /W3 /EHs-c- /D_WIN32_WINNT=0x0601 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS /Fobuild\vmprobe\dwmwin.obj /Febuild\vmprobe\dwmwin.exe tools\vmprobe\dwmwin.cpp user32.lib gdi32.lib comctl32.lib /link /SUBSYSTEM:WINDOWS,6.01 || exit /b 1
