#!/bin/bash
# Flip 3D, Peek and thumbnails for <minutes>, logging dwm.exe's handles, GDI objects and working set each minute: dwmsoak.sh <minutes> <host output file>. Run in the guest's session.
source "$(dirname "$0")/../../../tools/vm.sh"
MIN=$1; OUT=$2
ui() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$@"; }
for i in $(seq 1 "$MIN"); do
  ui 'C:\dwmcore_test\dwmdrive.exe' flip3d 8000
  ui 'C:\dwm_test\dwmclient.exe' api
  ui 'C:\dwmcore_test\dwmdrive.exe' peek 8000
  ui 'C:\dwm_test\dwmclient.exe' api
  g 'wmic process where name="dwm.exe" get HandleCount,ThreadCount,WorkingSetSize,ProcessId /format:csv > C:\dwm_test\soak.txt 2>&1'
  get 'C:\dwm_test\soak.txt' "$TEMP/soak.txt"
  echo "$(date +%H:%M:%S) $(tr -d '\000\r' < "$TEMP/soak.txt" | grep -i -v node | grep -v '^$' | tail -1)" >> "$OUT"
  sleep 30
done
