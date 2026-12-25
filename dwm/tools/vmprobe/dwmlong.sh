#!/bin/bash
# The long session of layer 8, on our full stack: dwmlong.sh <host output dir>. Logoff, reboot, 120 DPI and back, hibernate, each followed by
# the client, a screenshot and the event log. Turns on autologon (the .config account; its password is in the registry meanwhile) and hibernation in the guest, and turns
# them off at the end, so take a snapshot first: a stage that fails leaves them on. Needs C:\dwm_test\dwmclient.exe.
# Autologon only follows a reboot: after a logoff someone must log on at the console, or the stage times out after 10 minutes. VMware Tools
# resets the DPI at logon, so the 120 DPI stage does not reach a 120 DPI session.
source "$(dirname "$0")/../../../tools/vm.sh"
cd "$1" || exit 2
log() { echo "[$(date +%H:%M:%S)] $*" | tee -a long.log; }
WL='HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon'

wait_tools() {  # waits until the guest answers and a shell runs in the user's session
  for i in $(seq 1 60); do
    if "$V" "${A[@]}" listProcessesInGuest "$X" 2>/dev/null | grep -qi 'explorer.exe'; then sleep 25; return 0; fi
    sleep 10
  done
  log "NO SESSION after wait"; return 1
}

check() {  # stage
  local pid=$("$V" "${A[@]}" listProcessesInGuest "$X" 2>/dev/null | grep -i 'dwm.exe' | sed 's/.*pid=\([0-9]*\).*/\1/' | tr '\n' ' ')
  g 'del /q C:\dwm_test\client.txt 2>nul'
  "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive 'C:\dwm_test\dwmclient.exe' api
  get 'C:\dwm_test\client.txt' "./long-$1.client.txt"
  shot "long-$1.png"
  g 'wevtutil qe System /c:40 /rd:true /f:text /q:"*[System[Provider[@Name='"'"'Microsoft-Windows-Dwm-Dwm'"'"' or @Name='"'"'Application Error'"'"' or @Name='"'"'Microsoft-Windows-WER-SystemErrorReporting'"'"']]]" > C:\dwm_test\ev.txt 2>&1 & wevtutil qe Application /c:30 /rd:true /f:text /q:"*[System[Provider[@Name='"'"'Application Error'"'"' or @Name='"'"'Windows Error Reporting'"'"' or @Name='"'"'Desktop Window Manager'"'"']]]" >> C:\dwm_test\ev.txt 2>&1'
  get 'C:\dwm_test\ev.txt' "./long-$1.ev.txt"
  log "$1: dwm pid $pid; client: $(tr -d '\r' < long-$1.client.txt | head -2 | tr '\n' ' ')"
}

g "reg add \"$WL\" /v AutoAdminLogon /t REG_SZ /d 1 /f & reg add \"$WL\" /v DefaultUserName /t REG_SZ /d \"$GUEST_USER\" /f & reg add \"$WL\" /v DefaultPassword /t REG_SZ /d \"${GUEST_PASSWORD//%/%%}\" /f"

log logoff
"$V" "${A[@]}" runProgramInGuest "$X" -noWait -activeWindow -interactive 'C:\Windows\System32\logoff.exe'
sleep 40; wait_tools; check logoff

log reboot
"$V" -T ws reset "$X" soft; sleep 60
wait_tools; check reboot

log dpi120
"$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive 'C:\Windows\System32\reg.exe' add 'HKCU\Control Panel\Desktop' /v LogPixels /t REG_DWORD /d 120 /f
"$V" "${A[@]}" runProgramInGuest "$X" -noWait -activeWindow -interactive 'C:\Windows\System32\logoff.exe'
sleep 40; wait_tools; check dpi120
"$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive 'C:\Windows\System32\reg.exe' add 'HKCU\Control Panel\Desktop' /v LogPixels /t REG_DWORD /d 96 /f
"$V" "${A[@]}" runProgramInGuest "$X" -noWait -activeWindow -interactive 'C:\Windows\System32\logoff.exe'
sleep 40; wait_tools; check dpi96

log hibernate
g 'powercfg -h on'
"$V" "${A[@]}" runProgramInGuest "$X" -noWait 'C:\Windows\System32\shutdown.exe' /h
for i in $(seq 1 30); do sleep 10; running || break; done
log "powered off after hibernate: $("$V" list | head -1)"
"$V" -T ws start "$X" gui
sleep 30; wait_tools; check hibernate

log cleanup
g "powercfg -h off & reg delete \"$WL\" /v AutoAdminLogon /f & reg delete \"$WL\" /v DefaultUserName /f & reg delete \"$WL\" /v DefaultPassword /f"
log done
