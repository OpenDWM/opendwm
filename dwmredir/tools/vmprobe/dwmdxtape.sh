#!/bin/bash
# A DX tape with rows (docs/plan.md, layer 7): dwmdxtape.sh <tag> <host output dir> [mode]. Installs the recording proxy in front of the genuine
# dwmredir (C:\dwm_test\dwmtape.dll, built by build_dwmtape.cmd), runs the quick DX session (dwmdxsession.sh ... quick, or the given mode: l8 for layer 8), fetches the tape
# of that DWM as <tag>.tape (the largest: the DWM started after the session has only its start on its own), and puts the genuine DLL back.
source "$(dirname "$0")/../../../tools/vm.sh"
TAG=$1; OUT=$2; MODE=${3:-quick}
g 'call C:\dwm_test\dwmredirswap.cmd tape'; sleep 10
g 'del /q C:\dwm_test\tape\*.tape'
bash "$(dirname "$0")/dwmdxsession.sh" "$TAG" "$OUT" "$MODE"
g 'net stop uxsms'; sleep 3
# The largest tape, named from a listing on the host: the guest's for-loop copy failed in layer 8 with four tapes there.
g 'dir /b /o-s C:\dwm_test\tape\*.tape > C:\dwm_test\tapes.txt'
get 'C:\dwm_test\tapes.txt' "$OUT/$TAG.tapes.txt"
NAME=$(head -1 "$OUT/$TAG.tapes.txt" | tr -d '\r')
get "C:\\dwm_test\\tape\\$NAME" "$OUT/$TAG.tape"
g 'call C:\dwm_test\dwmredirswap.cmd genuine'; sleep 10
echo "[$(date +%H:%M:%S)] $TAG: tape done"
