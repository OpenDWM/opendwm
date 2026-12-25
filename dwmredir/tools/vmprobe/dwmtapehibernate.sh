#!/bin/bash
# A tape with a hibernate (docs/plan.md, layer 4): dwmtapehibernate.sh <tag> <host output dir>. The proxy must be installed. Hibernating sends
# 0x40000033 through DwmRedirectionManagerShouldRemainOnHibernate, and the same dwm.exe resumes, so the tape goes on. Turns hibernation on
# in the guest and off at the end, so take a snapshot first.
source "$(dirname "$0")/../../../tools/vm.sh"
TAG=$1; OUT=$2
bg() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive -noWait "$@"; }
wait_tools() { for i in $(seq 1 40); do "$V" -T ws checkToolsState "$X" 2>/dev/null | grep -q running && return 0; sleep 5; done; return 1; }
g 'powercfg -h on'
g 'net stop uxsms & del /q C:\dwm_test\tape\*.tape & net start uxsms'; sleep 10
bg 'C:\Windows\notepad.exe'; sleep 3
"$V" "${A[@]}" runProgramInGuest "$X" -noWait 'C:\Windows\System32\shutdown.exe' /h
for i in $(seq 1 30); do sleep 10; running || break; done
echo "powered off: $("$V" list | head -1)"
"$V" -T ws start "$X" gui
sleep 30; wait_tools
bg 'C:\Windows\System32\calc.exe'; sleep 3
g 'taskkill /im notepad.exe & taskkill /im calc.exe'; sleep 2
g 'net stop uxsms'; sleep 3
g 'for %%f in (C:\dwm_test\tape\*.tape) do copy /y %%f C:\dwm_test\session.tape'
get 'C:\dwm_test\session.tape' "$OUT/$TAG.tape"
g 'powercfg -h off & net start uxsms'; sleep 8
