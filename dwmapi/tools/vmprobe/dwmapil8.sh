#!/bin/bash
# Layer 8 (docs/plan.md): one session on whichever dwmapi.dll System32 holds, for comparing the genuine DLL with ours system-wide.
#   dwmapil8.sh <tag> <host output dir, Windows form> <width> <height>
# Steps, each writing into <dir>\<tag>.*:
#   session2   ../dwm's dwmsession2.sh: uxsms restart, themes off and on, a composition hold, 16 and 32 bpp, the Winlogon desktop,
#              dwmclient between them; dwm.exe's ETW (<tag>.csv, compare with ../dwm/tools/vmprobe/dwmsessiondiff.py) and client.txt
#   udwm       ../udwm's layer6probe thumb, layer7probe peek, flip3d and stress 3 (<tag>.udwm.txt, their probe.log in turn)
#   probe      dwmapiprobe64 from a folder without dwmapi.dll (so System32's), phases basic off write shell (<tag>.probe.txt)
#   dx         dwmdx plain with D3D9, D3D10.1, D3D9Ex (<tag>.dx.txt)
# Guest: C:\dwm_test\{dwmclient,dwmdx}.exe, C:\dwm_test\dwmapi_l7g\dwmapiprobe64.exe, C:\udwm_test\layer{6,7}probe.exe.
source "$(dirname "$0")/../../../tools/vm.sh"
TAG=$1; OUT=$2; W=$3; H=$4
HOSTOUT=$(cygpath "$OUT")
SISTER=$(cd "$(dirname "$0")/../../../dwm/tools/vmprobe" && pwd)
ui() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$@"; }
step() { echo "[$(date +%H:%M:%S)] $TAG: $1"; }
mkdir -p "$HOSTOUT"

step session2
bash "$SISTER/dwmsession2.sh" "$TAG" "$W" "$H" "$OUT"

step udwm
: > "$HOSTOUT/$TAG.udwm.txt"
for args in "layer6probe.exe thumb" "layer7probe.exe peek" "layer7probe.exe flip3d" "layer7probe.exe stress 3"; do
  ui "C:\\udwm_test\\${args%% *}" ${args#* }
  get 'C:\udwm_test\probe.log' "$TEMP/l8probe.log"
  { echo "== $args"; tr -d '\r' < "$TEMP/l8probe.log"; } >> "$HOSTOUT/$TAG.udwm.txt"
done

step probe
printf '@echo off\r\ncd /d C:\\dwm_test\\dwmapi_l7g\r\ndwmapiprobe64.exe C:\\dwm_test\\l8probe.txt basic off write shell\r\nexit 0\r\n' > "$TEMP/l8probe.cmd"
put "$TEMP/l8probe.cmd" 'C:\dwm_test\l8probe.cmd'
ui 'C:\dwm_test\l8probe.cmd'
get 'C:\dwm_test\l8probe.txt' "$HOSTOUT/$TAG.probe.txt"

step dx
g 'del C:\dwm_test\dwmdx.txt 2>nul'
for api in 9 10 90; do ui 'C:\dwm_test\dwmdx.exe' $api plain 0 2000; done
get 'C:\dwm_test\dwmdx.txt' "$HOSTOUT/$TAG.dx.txt"
step done
