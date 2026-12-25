#!/bin/bash
# Layer 8 (docs/plan.md): the soak with System32's dwmapi.dll: dwmapisoak.sh <minutes> <host output file>
# One D3D9Ex client (dwmdx 90) presents throughout. Each minute: Aero Peek and Flip 3D through explorer, udwm's thumbnail probe, a
# dwmclient and a dwmapiprobe run (basic phase), then a sample of the handles, working set and private bytes of explorer.exe, dwm.exe
# and dwmdx.exe. At the end the D3D client's own log (presents, failures).
source "$(dirname "$0")/../../../tools/vm.sh"
MIN=$1; OUT=$2
ui() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$@"; }
: > "$OUT"
g 'del C:\dwm_test\dwmdx.txt 2>nul'
"$V" "${A[@]}" runProgramInGuest "$X" -noWait -activeWindow -interactive 'C:\dwm_test\dwmdx.exe' 90 plain 0 $(( (MIN + 2) * 60000 ))
printf '@echo off\r\ncd /d C:\\dwm_test\\dwmapi_l7g\r\ndwmapiprobe64.exe C:\\dwm_test\\soakprobe.txt basic\r\nexit 0\r\n' > "$TEMP/soakprobe.cmd"
put "$TEMP/soakprobe.cmd" 'C:\dwm_test\soakprobe.cmd'
sleep 10
sample() {
  g "wmic process where \"name='explorer.exe' or name='dwm.exe' or name='dwmdx.exe'\" get Name,ProcessId,HandleCount,WorkingSetSize,PrivatePageCount /format:csv > C:\dwm_test\soak.txt 2>&1"
  get 'C:\dwm_test\soak.txt' "$TEMP/soak.txt"
  echo "$(date +%H:%M:%S) $1 $(tr -d '\000\r\377\376' < "$TEMP/soak.txt" | grep -v -i '^node' | grep -v '^$' | cut -d, -f2- | tr '\n' ' ')" >> "$OUT"
}
sample 0
for i in $(seq 1 "$MIN"); do
  ui 'C:\dwmcore_test\dwmdrive.exe' peek 3000
  ui 'C:\dwmcore_test\dwmdrive.exe' flip3d 3000
  ui 'C:\udwm_test\layer6probe.exe' thumb
  ui 'C:\dwm_test\dwmclient.exe' api
  ui 'C:\dwm_test\soakprobe.cmd'
  sample "$i"
  sleep 20
done
sleep 150
get 'C:\dwm_test\dwmdx.txt' "$OUT.dwmdx.txt"
get 'C:\dwm_test\soakprobe.txt' "$OUT.probe.txt"
echo "$(date +%H:%M:%S) done" >> "$OUT"
