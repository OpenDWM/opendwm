#!/bin/bash
# The long session of layer 9 (docs/plan.md): dwmlong9.sh <host output dir>. On whatever stack is installed (normally our four modules),
# with DX clients presenting across each stage: lock and unlock, theme to Basic and back, a hung window and its ghost, hibernate with
# AlwaysHibernateThumbnails at 1, 2, 0 and missing, logoff with automatic logon, and a reboot. After each stage: dwm.exe's process id,
# handles and working set, dwmclient's API calls, a screenshot, the event log's DWM and crash entries, and dwmdx's last lines.
# Turns on autologon (ForceAutoLogon, so that a logoff logs on again; the .config account's password is in the registry meanwhile) and hibernation, and turns them
# off at the end, and turns off the password on wake for the run, so take a snapshot first: a stage that fails leaves them so.
# Unlocking after the lock stage runs tscon as SYSTEM from a scheduled task.
# Guest: C:\dwm_test\{dwmclient,dwmdx,dwmghost}.exe, C:\dwmcore_test\dwmdrive.exe.
source "$(dirname "$0")/../../../tools/vm.sh"
OUT=$1
log() { echo "[$(date +%H:%M:%S)] $*" | tee -a "$OUT/long.log"; }
ui() { timeout 180 "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$@"; }
bg() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive -noWait "$@"; }
WL='HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon'
DWMKEY='HKCU\Software\Microsoft\Windows\DWM'

wait_session() {  # until a shell runs in the user's session
  for i in $(seq 1 60); do
    if "$V" "${A[@]}" listProcessesInGuest "$X" 2>/dev/null | grep -qi 'explorer.exe'; then sleep 25; return 0; fi
    sleep 10
  done
  log "NO SESSION after wait"; return 1
}
dwmpid() { "$V" "${A[@]}" listProcessesInGuest "$X" 2>/dev/null | grep -i 'cmd=dwm.exe' | sed 's/.*pid=\([0-9]*\).*/\1/' | tr '\n' ' '; }
dx() {  # three presenting clients for an hour
  bg 'C:\dwm_test\dwmdx.exe' 9 plain 0 3600000
  bg 'C:\dwm_test\dwmdx.exe' 11 child 0 3600000
  bg 'C:\dwm_test\dwmdx.exe' 90 glass 0 3600000
  sleep 8
}
check() {  # stage
  g 'del /q C:\dwm_test\client.txt 2>nul'
  ui 'C:\dwm_test\dwmclient.exe' api
  get 'C:\dwm_test\client.txt' "$OUT/long-$1.client.txt"
  shot "$OUT/long-$1.png"
  g 'wmic process where name="dwm.exe" get HandleCount,ProcessId,WorkingSetSize /format:csv | findstr /v Node > C:\dwm_test\ev.txt 2>&1 & wevtutil qe System /c:20 /rd:true /f:text /q:"*[System[Provider[@Name='"'"'Microsoft-Windows-Dwm-Dwm'"'"' or @Name='"'"'Microsoft-Windows-WER-SystemErrorReporting'"'"']]]" >> C:\dwm_test\ev.txt 2>&1 & wevtutil qe Application /c:20 /rd:true /f:text /q:"*[System[Provider[@Name='"'"'Application Error'"'"' or @Name='"'"'Windows Error Reporting'"'"' or @Name='"'"'Desktop Window Manager'"'"']]]" >> C:\dwm_test\ev.txt 2>&1 & powershell -command "Get-Content C:\dwm_test\dwmdx.txt | Select-Object -Last 12" >> C:\dwm_test\ev.txt 2>&1'
  get 'C:\dwm_test\ev.txt' "$OUT/long-$1.ev.txt"
  log "$1: dwm $(tr -d '\000\r' < "$OUT/long-$1.ev.txt" | grep -m1 -E '^[^,]+(,[0-9]+){3}$'); client: $(tr -d '\r' < "$OUT/long-$1.client.txt" 2>/dev/null | head -1)"
}
hibernate() {  # stage value: value empty deletes it
  if [ -n "$2" ]; then g "reg add $DWMKEY /v AlwaysHibernateThumbnails /t REG_DWORD /d $2 /f"; else g "reg delete $DWMKEY /v AlwaysHibernateThumbnails /f"; fi
  local before=$(dwmpid)
  g 'wmic process where name="dwm.exe" get HandleCount,ProcessId,WorkingSetSize /format:csv | findstr /v Node > C:\dwm_test\ev.txt 2>&1'
  get 'C:\dwm_test\ev.txt' "$OUT/long-$1.before.txt"
  log "$1: before, dwm $(tr -d '\000\r' < "$OUT/long-$1.before.txt" | grep -m1 -E '^[^,]+(,[0-9]+){3}$')"
  "$V" "${A[@]}" runProgramInGuest "$X" -noWait 'C:\Windows\System32\shutdown.exe' /h
  for i in $(seq 1 30); do sleep 10; running || break; done
  log "$1: powered off ($("$V" list | head -1 | tr -d '\r'))"
  "$V" -T ws start "$X" gui
  sleep 30; wait_session
  log "$1: AlwaysHibernateThumbnails=${2:-missing}, dwm.exe before $before, after $(dwmpid)"
  check "$1"
}

g 'del /q C:\dwm_test\dwmdx.txt 2>nul'
g "reg add \"$WL\" /v AutoAdminLogon /t REG_SZ /d 1 /f & reg add \"$WL\" /v ForceAutoLogon /t REG_SZ /d 1 /f & reg add \"$WL\" /v DefaultUserName /t REG_SZ /d \"$GUEST_USER\" /f & reg add \"$WL\" /v DefaultPassword /t REG_SZ /d \"${GUEST_PASSWORD//%/%%}\" /f & powercfg -h on"
# No password on wake, so that a resume lands on the desktop: tscon does not unlock the session a resume locked.
g 'powercfg -setacvalueindex SCHEME_CURRENT SUB_NONE CONSOLELOCK 0 & powercfg -setdcvalueindex SCHEME_CURRENT SUB_NONE CONSOLELOCK 0 & powercfg -setactive SCHEME_CURRENT'
g 'schtasks /create /tn dwmunlock /tr "C:\Windows\System32\tscon.exe 1 /dest:console" /sc once /st 23:59 /ru SYSTEM /f'

log start; dx; check start

log lock
ui 'C:\Windows\System32\rundll32.exe' user32.dll,LockWorkStation
sleep 20; shot "$OUT/long-locked.png"
g 'schtasks /run /tn dwmunlock'; sleep 20
check unlock

log theme
ui 'C:\dwmcore_test\dwmdrive.exe' basic 5 3000
sleep 10; check theme

log ghost
bg 'C:\dwm_test\dwmghost.exe' hang recover 13000; sleep 8
ui 'C:\dwm_test\dwmghost.exe' click recover; sleep 2; shot "$OUT/long-ghost.png"
ui 'C:\dwm_test\dwmghost.exe' key; sleep 10
check ghost

log hibernate
hibernate hib1 1
hibernate hib2 2
hibernate hib0 0
hibernate hibnone ""

log logoff
"$V" "${A[@]}" runProgramInGuest "$X" -noWait -activeWindow -interactive 'C:\Windows\System32\logoff.exe'
sleep 40; wait_session; dx; check logoff

log reboot
"$V" -T ws reset "$X" soft; sleep 60
wait_session; dx; check reboot

log cleanup
g 'taskkill /im dwmdx.exe'
g "schtasks /delete /tn dwmunlock /f & powercfg -setacvalueindex SCHEME_CURRENT SUB_NONE CONSOLELOCK 1 & powercfg -setdcvalueindex SCHEME_CURRENT SUB_NONE CONSOLELOCK 1 & powercfg -setactive SCHEME_CURRENT & powercfg -h off & reg delete $DWMKEY /v AlwaysHibernateThumbnails /f & reg delete \"$WL\" /v AutoAdminLogon /f & reg delete \"$WL\" /v ForceAutoLogon /f & reg delete \"$WL\" /v DefaultUserName /f & reg delete \"$WL\" /v DefaultPassword /f"
log done
