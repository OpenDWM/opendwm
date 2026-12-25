#!/bin/bash
# The DX session of layer 7 (docs/plan.md): dwmdxsession.sh <tag> <host output dir> [quick]. Run once per whole stack (win7stack.cmd,
# as its own step). Each API (9, 10.1, 11) in each scenario of tools/vmprobe/dwmdx.cpp, with screenshots while it presents; 1,000 resizes
# with dwm.exe's handles before and after; an adapter restart under a presenting window. "quick": plain, child and resize 50 only, for a
# tape. "l8": the scenarios of layer 8 instead (present, timing, gdi, magnify, flush, on D3D9, D3D9Ex flip ex and discard, D3D10.1, D3D11).
# Writes to <dir>:
#   <tag>-<api>-<scenario>-N.png   screenshots, decoded by tools/vmprobe/dxshots.py with the origin from <tag>.txt
#   <tag>.txt                      dwmdx.txt (places, presents, failures), dwm.exe's process id, handles and working set, crashes
# Guest: C:\dwm_test\dwmdx.exe; C:\dwmcore_test\dwmdrive.exe.
source "$(dirname "$0")/../../../tools/vm.sh"
TAG=$1; OUT=$2; QUICK=$3
DX='C:\dwm_test\dwmdx.exe'; DRIVE='C:\dwmcore_test\dwmdrive.exe'
bg() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive -noWait "$@"; }
ui() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$@"; }
step() { echo "[$(date +%H:%M:%S)] $TAG: $1"; g "echo -- $1 >> C:\\dwm_test\\dwmdx.txt"; }
stats() {
  g 'wmic process where name="dwm.exe" get HandleCount,ProcessId,WorkingSetSize /format:csv | findstr /v Node >> C:\dwm_test\dwmdx.txt 2>&1'
}
# A scenario in the background, four screenshots once it presents, then wait for it to end.
scene() {
  local api=$1 sc=$2 count=$3 ms=$4 wait=$5 total=$6
  step "$api $sc"
  bg "$DX" "$api" "$sc" "$count" "$ms"
  sleep "$wait"
  for n in 1 2 3 4; do shot "$OUT/$TAG-$api-$sc-$n.png"; sleep 0.5; done
  sleep "$total"
}

g 'del C:\dwm_test\dwmdx.txt'
g 'net stop uxsms'; sleep 3; g 'net start uxsms'; sleep 10; stats
if [ "$QUICK" = l8 ]; then
  for api in 9 90 91 10 11; do
    scene $api present 0 6000 2 6
    scene $api timing 0 4000 2 3
  done
  for api in 10 11; do scene $api gdi 0 4000 2 3; done
  scene 9 magnify 0 5000 3 4
  scene 11 magnify 1 5000 3 4
  scene 90 magnify 1 5000 3 4
  # ../dwmcore's scene: its magnifier gave layer 0's tape the hosting message (0x80000005), which dwmdx's magnifiers do not send.
  step "dwmscene"; bg 'C:\dwmcore_test\dwmscene.exe' 8; sleep 4
  for n in 1 2; do shot "$OUT/$TAG-dwmscene-$n.png"; sleep 0.5; done
  sleep 6
  for api in 9 90; do step "$api flush"; ui "$DX" $api flush 300 0; done
  step "90 resize"; ui "$DX" 90 resize 50 1500
  stats
fi
for api in 9 10 11; do
  [ "$QUICK" = l8 ] && break
  scene $api plain 0 6000 2 5
  scene $api child 0 6000 2 5
  if [ "$QUICK" != quick ]; then
    scene $api clip 0 6000 2 5
    scene $api glass 0 6000 2 5
    scene $api move 100 6000 5 4
    scene $api full 0 9000 11 6
  fi
  step "$api resize"; stats
  if [ "$QUICK" = quick ]; then ui "$DX" $api resize 50 1500; else ui "$DX" $api resize 1000 1500; fi
  stats
done
if [ -z "$QUICK" ]; then
  step "adapter restart"
  bg "$DX" 9 plain 0 25000; sleep 3
  bg "$DX" 11 plain 0 25000; sleep 3
  g "$DRIVE restart"; sleep 12
  for n in 1 2 3 4; do shot "$OUT/$TAG-restart-$n.png"; sleep 0.7; done
  sleep 10; stats
fi
g 'net stop uxsms'; sleep 3
g 'wevtutil qe Application /c:5 /rd:true /f:text "/q:*[System[Provider[@Name='"'"'Application Error'"'"']]]" >> C:\dwm_test\dwmdx.txt 2>&1'
get 'C:\dwm_test\dwmdx.txt' "$OUT/$TAG.txt"
g 'net start uxsms'; sleep 8
echo "[$(date +%H:%M:%S)] $TAG: done"
