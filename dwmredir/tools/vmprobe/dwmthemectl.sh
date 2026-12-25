#!/bin/bash
# Layer 9: dwm.exe's handles and memory across composition off and on (dwmdrive basic), on each whole stack: dwmthemectl.sh <host output
# file> <guest dir> ... Each stage installs the stack in <guest dir> (the genuine one or ours, never a mix) with win7stack.cmd (a fresh
# dwm.exe), then three rounds of five toggles, with the numbers after each round. Needs ../../../tools/win10/win7stack.cmd as
# C:\opendwm_test\win7stack.cmd.
source "$(dirname "$0")/../../../tools/vm.sh"
OUT=$1; shift
stats() {
  g 'wmic process where name="dwm.exe" get HandleCount,ProcessId,WorkingSetSize,PrivatePageCount /format:csv | findstr /v Node > C:\dwm_test\soak.txt 2>&1'
  get 'C:\dwm_test\soak.txt' "$TEMP/themectl.txt"
  echo "[$(date +%H:%M:%S)] $1 $(tr -d '\000\r' < "$TEMP/themectl.txt" | grep -v '^$' | tr '\n' ' ')" >> "$OUT"
}
for dll in "$@"; do
  g "C:\\opendwm_test\\win7stack.cmd install $dll > C:\\dwm_test\\swap.txt 2>&1"; sleep 30
  stats "$dll fresh"
  for round in 1 2 3; do
    timeout 180 "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive 'C:\dwmcore_test\dwmdrive.exe' basic 5 3000
    sleep 10; stats "$dll after round $round"
  done
done
echo "[$(date +%H:%M:%S)] done" >> "$OUT"
