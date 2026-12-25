#!/bin/bash
# One recording (docs/plan.md, layer 0 step 8): dwmtapesession.sh <tag> <host output dir>. The proxy must be installed (dwmredirswap.cmd tape).
# Restarts the DWM for a fresh tape, drives a GDI session, stops the DWM cleanly so the tape is flushed, and fetches it as <tag>.tape.
source "$(dirname "$0")/../../../tools/vm.sh"
TAG=$1; OUT=$2
DRIVE='C:\dwmcore_test\dwmdrive.exe'; CLIENT='C:\dwm_test\dwmclient.exe'
ui() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$@"; }
bg() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive -noWait "$@"; }
g 'net stop uxsms & del /q C:\dwm_test\tape\*.tape & net start uxsms'; sleep 10
bg 'C:\Windows\notepad.exe'; sleep 2; bg 'C:\Windows\System32\calc.exe'; sleep 2; bg 'C:\Windows\explorer.exe'; sleep 3
ui "$CLIENT" api; sleep 2
ui "$DRIVE" flip3d 2000; sleep 3
ui "$DRIVE" peek 2000; sleep 3
g 'taskkill /im notepad.exe & taskkill /im calc.exe'; sleep 3
ui "$CLIENT" hold 2000; sleep 5
ui "$CLIENT" api; sleep 2
g 'net stop uxsms'; sleep 3
g 'for %%f in (C:\dwm_test\tape\*.tape) do copy /y %%f C:\dwm_test\session.tape'
get 'C:\dwm_test\session.tape' "$OUT/$TAG.tape"
g 'net start uxsms'; sleep 8
