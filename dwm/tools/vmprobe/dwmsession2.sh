#!/bin/bash
# The steps of layer 5 that dwmsession.sh does not have: dwmsession2.sh <tag> <width> <height> <host output dir, Windows form>. dwmclient.exe must be in the guest.
source "$(dirname "$0")/../../../tools/vm.sh"
TAG=$1; W=$2; H=$3; OUT=$4
CLIENT='C:\dwm_test\dwmclient.exe'
ui() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$CLIENT" "$@"; }
step() { echo "[$(date +%H:%M:%S)] $TAG: $1"; }
ETW='C:\dwm_test\etw\'

g 'del /q C:\dwm_test\client.txt 2>nul'
step start;     g "call C:\\dwm_test\\dwmetw.cmd start $TAG"; sleep 3
step uxsms;     g 'net stop uxsms'; sleep 3; g 'net start uxsms'; sleep 10
step api;       ui api; sleep 3
step theme;     g 'net stop themes'; sleep 6; ui api; g 'net start themes'; sleep 6
step api;       ui api; sleep 3
step hold;      ui hold 4000; sleep 6        # the process exits with composition off: the disconnect releases the override
step api;       ui api; sleep 3
step bpp16;     ui bpp "$W" "$H" 16; sleep 6
step api16;     ui api; sleep 3
step bpp32;     ui bpp "$W" "$H" 32; sleep 6
step api;       ui api; sleep 3
step winlogon;  g 'schtasks /create /tn dwmtscon /ru SYSTEM /sc once /st 23:59 /tr "tscon 1 /dest:console" /f'
                g 'tsdiscon 1'; sleep 8      # the Winlogon desktop
                g 'schtasks /run /tn dwmtscon'; sleep 8
                g 'schtasks /delete /tn dwmtscon /f'
step api;       ui api; sleep 3
step stop;      g "call C:\\dwm_test\\dwmetw.cmd stop $TAG"
"$V" "${A[@]}" CopyFileFromGuestToHost "$X" "$ETW$TAG.csv" "$OUT"'\'"$TAG.csv"
"$V" "${A[@]}" CopyFileFromGuestToHost "$X" 'C:\dwm_test\client.txt' "$OUT"'\'"$TAG.client.txt"
step done
