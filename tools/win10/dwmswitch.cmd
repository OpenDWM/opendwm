@echo off
rem dwmswitch [opendwm ^| system32]: chooses a Windows 10 VM's session DWM (dwmswitch.ps1, next to this file).
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0dwmswitch.ps1" %*
exit /b %ERRORLEVEL%
