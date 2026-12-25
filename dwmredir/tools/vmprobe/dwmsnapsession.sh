#!/bin/bash
# Layer 9: Alt+PrintScreen (SnapshotWindow, 0x8000000A) on each whole stack: dwmsnapsession.sh <host output dir> <tag>:<guest dir> ...
# Installs the stack in each <guest dir> (the genuine one or ours, never a mix) with win7stack.cmd, runs C:\dwm_test\dwmsnap.exe <tag> in
# the user's session, and fetches <tag>.txt and the five bitmaps. Ends with the stack of the last stage installed. Needs
# ../../../tools/win10/win7stack.cmd as C:\opendwm_test\win7stack.cmd, C:\dwm_test\dwmsnap.exe and C:\dwm_test\snap writable by the user.
source "$(dirname "$0")/../../../tools/vm.sh"
OUT=$1; shift
log() { echo "[$(date +%H:%M:%S)] $*" | tee -a "$OUT/snap.log"; }
for stage in "$@"; do
  tag=${stage%%:*}; dll=${stage#*:}
  log "$tag: installing $dll"
  g "C:\\opendwm_test\\win7stack.cmd install $dll > C:\\dwm_test\\swap.txt 2>&1"
  sleep 20
  log "$tag: snapping"
  timeout 180 "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive 'C:\dwm_test\dwmsnap.exe' "$tag"
  get 'C:\dwm_test\snap\'"$tag.txt" "$OUT/$tag.txt"
  for i in 0 1 2 3 4; do get 'C:\dwm_test\snap\'"${tag}_$i.bmp" "$OUT/${tag}_$i.bmp"; done
  log "$tag: $(tr -d '\r' < "$OUT/$tag.txt" | grep -c 'foreground 1') of 5 foreground"
done
log done
