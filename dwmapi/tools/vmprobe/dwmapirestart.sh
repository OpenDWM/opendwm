#!/bin/bash
# Layer 8 (docs/plan.md): dwm.exe killed under live callers: dwmapirestart.sh <host output dir>
# A D3D9Ex client (dwmdx 90) presents for 45 s; dwm.exe is killed (uxsms starts a new one); then Aero Peek and Flip 3D through explorer
# (Win+Space, Win+Tab: explorer's own dwmapi connection, #113 and #105), a fresh client, and dwmapiprobe's restart phase. Screenshots
# while each runs; restart.txt gets dwm.exe's pid before and after, dwmdx.txt (its failures), client.txt and the probe's output.
source "$(dirname "$0")/../../../tools/vm.sh"
OUT=$1
mkdir -p "$OUT"
bg() { "$V" "${A[@]}" runProgramInGuest "$X" -noWait -activeWindow -interactive "$@"; }
ui() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$@"; }
dwmpid() { "$V" "${A[@]}" listProcessesInGuest "$X" | grep -i 'cmd=.*dwm.exe' | sed 's/.*pid=\([0-9]*\).*/\1/' | tr '\n' ' '; }
log() { echo "[$(date +%H:%M:%S)] $*" | tee -a "$OUT/restart.txt"; }
: > "$OUT/restart.txt"
g 'del C:\dwm_test\dwmdx.txt C:\dwm_test\client.txt 2>nul'

bg 'C:\dwm_test\dwmdx.exe' 90 plain 0 45000
sleep 8
log "dwm.exe before: $(dwmpid)"
shot "$OUT/restart-1-before.png"
g 'taskkill /f /im dwm.exe'
log "killed"
sleep 15
log "dwm.exe after: $(dwmpid)"
shot "$OUT/restart-2-after.png"

bg 'C:\dwmcore_test\dwmdrive.exe' peek 4000
sleep 2; shot "$OUT/restart-3-peek.png"; sleep 4
bg 'C:\dwmcore_test\dwmdrive.exe' flip3d 4000
sleep 2; shot "$OUT/restart-4-flip3d.png"; sleep 4

ui 'C:\dwm_test\dwmclient.exe' api
printf '@echo off\r\ncd /d C:\\dwm_test\\dwmapi_l7g\r\ndwmapiprobe64.exe C:\\dwm_test\\l8restart.txt restart basic\r\nexit 0\r\n' > "$TEMP/l8restart.cmd"
put "$TEMP/l8restart.cmd" 'C:\dwm_test\l8restart.cmd'
ui 'C:\dwm_test\l8restart.cmd'
log "dwm.exe after the probe's restart: $(dwmpid)"
sleep 20     # dwmdx ends
get 'C:\dwm_test\dwmdx.txt' "$OUT/restart-dwmdx.txt"
get 'C:\dwm_test\client.txt' "$OUT/restart-client.txt"
get 'C:\dwm_test\l8restart.txt' "$OUT/restart-probe.txt"
log "explorer: $("$V" "${A[@]}" listProcessesInGuest "$X" | grep -ci 'explorer.exe') process(es)"
log done
