#!/bin/bash
# The scripted explanation session of layer 6: dwmui.sh <tag> <host output dir> <rva OnTriggeredInfoNotification> <rva CDisqualifiedNotification::Show>
# Genuine dwm.exe: 1DAC 784C. Ours: from build/src/Release/dwm.map, minus 100000000. A slow scene or a memory limit cannot be scripted,
# so dwmghost inject calls the handler in dwm.exe with the MIL_MESSAGE dwmcore would send, on a thread of its own.
source "$(dirname "$0")/../../../tools/vm.sh"
TAG=$1; OUT=$2; RVA=$3; SHOW=$4
T='C:\dwm_test\dwmghost.exe'
ui() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$T" "$@"; }
bg() { "$V" "${A[@]}" runProgramInGuest "$X" -noWait -activeWindow -interactive "$@"; }
g 'del C:\dwm_test\ghost.txt'

echo "$TAG: performance dialog, Keep"
ui inject "$RVA" 7 0; sleep 3; ui dialogs; shot "$OUT/$TAG-ui1-perf.png"
ui tdclick 1203; sleep 3; ui dialogs

echo "$TAG: memory, locking, then balloon 9901 and its dialog"
ui inject "$RVA" 12 20; sleep 1
ui inject "$RVA" 12 28; sleep 3; shot "$OUT/$TAG-ui2-balloon.png"
ui tray 9901 1029; sleep 3; ui dialogs; shot "$OUT/$TAG-ui2-choices.png"
ui tdclick 1431; sleep 3; ui dialogs

echo "$TAG: an application disables composition"
bg 'C:\dwm_test\dwmclient.exe' hold 14000
sleep 5; shot "$OUT/$TAG-ui3-balloon.png"
ui tray 9905 1029; sleep 3; ui dialogs; shot "$OUT/$TAG-ui3-dialog.png"
ui tdclick 1; sleep 12; ui dialogs

echo "$TAG: disqualified balloon"
ui inject "$SHOW" 0 0; sleep 3; shot "$OUT/$TAG-ui4-balloon.png"
ui tray 9906 1028; sleep 1

echo "$TAG: memory limit exceeded, balloon 9900"
ui inject "$RVA" 12 35; sleep 5; shot "$OUT/$TAG-ui5-basic.png"; ui dialogs
ui tray 9900 1028
g 'net stop uxsms'; sleep 3; g 'net start uxsms'; sleep 8
ui dialogs

get 'C:\dwm_test\ghost.txt' "$OUT/$TAG-ui.txt"
echo "$TAG: done"
