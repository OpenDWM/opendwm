#!/bin/bash
# Layer 9: dwm.exe's memory before and after DX clients come and go, on each whole stack: dwmdxexit.sh <host output file> <guest dir> ...
# Each stage installs the stack in <guest dir> (the genuine one or ours, never a mix) with win7stack.cmd, as
# C:\opendwm_test\win7stack.cmd (a fresh dwm.exe). Then, for each client set in CLIENTS (default: the three of dwmsoak9.sh at once, twice),
# the clients present for 90 seconds, and dwm.exe's handles, private bytes and working set are logged while they present and after.
# CLIENTS is a list of sets separated by ';', each a list of "api scenario" pairs separated by ','.
source "$(dirname "$0")/../../../tools/vm.sh"
OUT=$1; shift
CLIENTS=${CLIENTS:-"9 plain,11 child,90 glass;9 plain,11 child,90 glass"}
bg() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive -noWait "$@"; }
stats() {
  g 'wmic process where name="dwm.exe" get HandleCount,ProcessId,WorkingSetSize,PrivatePageCount /format:csv | findstr /v Node > C:\dwm_test\soak.txt 2>&1'
  get 'C:\dwm_test\soak.txt' "$TEMP/dxexit.txt"
  echo "[$(date +%H:%M:%S)] $1 $(tr -d '\000\r' < "$TEMP/dxexit.txt" | grep -v '^$' | tr '\n' ' ')" >> "$OUT"
}
for dll in "$@"; do
  g "C:\\opendwm_test\\win7stack.cmd install $dll > C:\\dwm_test\\swap.txt 2>&1"; sleep 30
  stats "$dll fresh"
  IFS=';' read -ra sets <<< "$CLIENTS"
  for set in "${sets[@]}"; do
    IFS=',' read -ra clients <<< "$set"
    for c in "${clients[@]}"; do bg 'C:\dwm_test\dwmdx.exe' $c 0 90000; done
    sleep 45; stats "$dll [$set] presenting"
    sleep 70; stats "$dll [$set] after"
  done
done
echo "[$(date +%H:%M:%S)] done" >> "$OUT"
