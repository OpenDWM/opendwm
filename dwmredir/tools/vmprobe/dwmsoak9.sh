#!/bin/bash
# The soak of layer 9 (docs/plan.md): dwmsoak9.sh <minutes> <host output dir>. GDI and DX together on whatever stack is installed
# (normally our four modules). Three DX clients present for the whole run (D3D9 in a window, D3D11 in a child, D3D9Ex flip ex with glass),
# and each minute the GDI and shell drivers of the three projects take turns: dwmwin's scenes and churn, flip 3D and peek (dwmdrive),
# dwmclient's API calls, Alt+PrintScreen (dwmsnap), a hung window and its ghost (dwmghost), udwm's thumbnail and magnifier probes.
# After each minute: dwm.exe's process id, handles, working set and private bytes, one line in <dir>/soak.log.
# Guest: C:\dwm_test\{dwmwin,dwmclient,dwmghost,dwmdx,dwmsnap}.exe, C:\dwmcore_test\dwmdrive.exe, C:\udwm_test\layer{6,7}probe.exe.
source "$(dirname "$0")/../../../tools/vm.sh"
MIN=$1; OUT=$2
ui() { timeout 180 "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$@"; }
bg() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive -noWait "$@"; }
log() { echo "[$(date +%H:%M:%S)] $*" >> "$OUT/soak.log"; }
stats() {
  g 'wmic process where name="dwm.exe" get HandleCount,ProcessId,WorkingSetSize,PrivatePageCount /format:csv | findstr /v Node > C:\dwm_test\soak.txt 2>&1'
  get 'C:\dwm_test\soak.txt' "$OUT/soak.txt"
  log "$1 $(tr -d '\000\r' < "$OUT/soak.txt" | grep -v '^$' | tr '\n' ' ')"
}
MS=$(( (MIN + 2) * 60000 ))
g 'del /q C:\dwm_test\dwmdx.txt C:\dwm_test\dwmwin.txt C:\dwm_test\ghost.txt 2>nul'
log "start, $MIN minutes"
stats before
bg 'C:\dwm_test\dwmdx.exe' 9 plain 0 $MS
bg 'C:\dwm_test\dwmdx.exe' 11 child 0 $MS
bg 'C:\dwm_test\dwmdx.exe' 90 glass 0 $MS
sleep 10
stats dx-up
for i in $(seq 1 "$MIN"); do
  t0=$(date +%s)
  case $((i % 3)) in
    0) ui 'C:\dwm_test\dwmwin.exe' basic 3000 ;;
    1) ui 'C:\dwm_test\dwmwin.exe' layered 3000 ;;
    2) ui 'C:\dwm_test\dwmwin.exe' tree 3000 ;;
  esac
  ui 'C:\dwm_test\dwmwin.exe' churn 1000 100
  ui 'C:\dwmcore_test\dwmdrive.exe' flip3d 3000
  ui 'C:\dwmcore_test\dwmdrive.exe' peek 3000
  ui 'C:\dwm_test\dwmclient.exe' api
  ui 'C:\dwm_test\dwmsnap.exe' "soak$i"
  case $((i % 4)) in
    0) bg 'C:\dwm_test\dwmghost.exe' hang recover 13000; sleep 8; ui 'C:\dwm_test\dwmghost.exe' click recover; sleep 2
       ui 'C:\dwm_test\dwmghost.exe' key; sleep 9 ;;
    1) ui 'C:\udwm_test\layer6probe.exe' thumb ;;
    2) ui 'C:\udwm_test\layer7probe.exe' magnify ;;
    3) ui 'C:\udwm_test\layer7probe.exe' flip3d ;;
  esac
  stats "minute $i"
  left=$(( 60 - ($(date +%s) - t0) )); [ $left -gt 0 ] && sleep $left
done
sleep 5
stats end
g 'type C:\dwm_test\dwmdx.txt > C:\dwm_test\soakdx.txt 2>&1 & wevtutil qe Application /c:10 /rd:true /f:text "/q:*[System[Provider[@Name='"'"'Application Error'"'"']]]" >> C:\dwm_test\soakdx.txt 2>&1'
get 'C:\dwm_test\soakdx.txt' "$OUT/soakdx.txt"
log done
