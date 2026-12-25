@echo off
rem Runs in the guest, elevated, once: a dump of every dwm.exe crash in C:\dwmcore_test\dumps, no WER dialogs in the way.
reg add "HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\dwm.exe" /v DumpFolder /t REG_EXPAND_SZ /d C:\dwmcore_test\dumps /f
reg add "HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\dwm.exe" /v DumpType /t REG_DWORD /d 2 /f
reg add "HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps\dwm.exe" /v DumpCount /t REG_DWORD /d 5 /f
reg add "HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting" /v DontShowUI /t REG_DWORD /d 1 /f
mkdir C:\dwmcore_test\dumps
wevtutil qe Application /c:3 /rd:true /f:text "/q:*[System[Provider[@Name='Application Error']]]" > C:\dwmcore_test\ev.txt
taskkill /f /im WerFault.exe
