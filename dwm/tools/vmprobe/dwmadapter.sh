#!/bin/bash
# How many 0x4000003A one adapter restart brings: dwmadapter.sh <tag> <count> <host output dir, Windows form>. Traces <count> restarts.
source "$(dirname "$0")/../../../tools/vm.sh"
TAG=$1; N=$2; OUT=$3
ETW='C:\dwm_test\etw\'
g "call C:\dwm_test\dwmetw.cmd start $TAG"; sleep 3
for i in $(seq 1 "$N"); do g 'C:\dwmcore_test\dwmdrive.exe restart'; sleep 14; done
g "call C:\dwm_test\dwmetw.cmd stop $TAG"
"$V" "${A[@]}" CopyFileFromGuestToHost "$X" "$ETW$TAG.csv" "$OUT"'\'"$TAG.csv"
