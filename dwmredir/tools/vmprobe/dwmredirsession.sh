#!/bin/bash
# The scripted Windows 7 session of layer 6 (docs/plan.md): dwmredirsession.sh <tag> <host output dir> <width> <height>.
# Run once per whole stack, the genuine one and ours (../../../tools/win10/win7stack.cmd, as its own step). Writes to <dir>:
#   <tag>-NN-<step>.png   screenshots, compared across runs by tools/vmprobe/shotdiff.py
#   <tag>.txt             what the drivers logged, dwm.exe's process id, handles and working set after each step, crashes
#   <tag>.csv             the Microsoft-Windows-Dwm-Redir events (tools/vmprobe/dwmrediretw.cmd)
# Guest: C:\dwm_test\dwmwin.exe, dwmclient.exe, dwmghost.exe, dwmrediretw.cmd; C:\dwmcore_test\dwmdrive.exe.
source "$(dirname "$0")/../../../tools/vm.sh"
TAG=$1; OUT=$2; W=$3; H=$4
WIN='C:\dwm_test\dwmwin.exe'; CLIENT='C:\dwm_test\dwmclient.exe'; DRIVE='C:\dwmcore_test\dwmdrive.exe'; GHOST='C:\dwm_test\dwmghost.exe'
ui() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive "$@"; }
bg() { "$V" "${A[@]}" runProgramInGuest "$X" -activeWindow -interactive -noWait "$@"; }
N=0
snap() { N=$((N + 1)); shot "$OUT/$TAG-$(printf %02d $N)-$1.png"; }
step() { echo "[$(date +%H:%M:%S)] $TAG: $1"; g "echo -- $1 >> C:\\dwm_test\\session.txt"; }
stats() {
  g 'wmic process where name="dwm.exe" get HandleCount,ProcessId,WorkingSetSize /format:csv | findstr /v Node >> C:\dwm_test\session.txt 2>&1'
}

g 'del C:\dwm_test\dwmwin.txt C:\dwm_test\client.txt C:\dwm_test\ghost.txt C:\dwm_test\session.txt'
g "call C:\\dwm_test\\dwmrediretw.cmd start $TAG"; sleep 2

step bring-up;  g 'net stop uxsms'; sleep 3; g 'net start uxsms'; sleep 10; stats; snap desktop
step basic;     bg "$WIN" basic 6000; sleep 8; snap basic; sleep 6; stats
step layered;   bg "$WIN" layered 6000; sleep 6; snap layered; sleep 6; stats
step tree;      bg "$WIN" tree 6000; sleep 6; snap tree; sleep 6; stats
step api;       ui "$CLIENT" api; sleep 2
step flip3d;    bg "$DRIVE" flip3d 4000; sleep 2.5; snap flip3d; sleep 3
step peek;      bg "$DRIVE" peek 4000; sleep 2.5; snap peek; sleep 3; stats
step ghost;     bg "$GHOST" hang recover 13000; sleep 8; ui "$GHOST" click recover; sleep 2; ui "$GHOST" list; snap ghost
                sleep 2; ui "$GHOST" key; sleep 9; ui "$GHOST" list; stats
step basic20;   ui "$DRIVE" basic 20 1500; sleep 5; stats; snap after-basic
step bpp16;     ui "$CLIENT" bpp "$W" "$H" 16; sleep 8; snap bpp16; ui "$CLIENT" bpp "$W" "$H" 32; sleep 8; stats; snap bpp32
step churn;     ui "$WIN" churn 1000 300; sleep 3; stats
step churn2;    ui "$WIN" churn 1000 300; sleep 3; stats
step teardown;  g 'net stop uxsms'; sleep 3; g 'net start uxsms'; sleep 10; stats; snap restarted

g "call C:\\dwm_test\\dwmrediretw.cmd stop $TAG"
g 'wevtutil qe Application /c:5 /rd:true /f:text "/q:*[System[Provider[@Name='"'"'Application Error'"'"']]]" > C:\dwm_test\crash.txt 2>&1'
g 'copy /b C:\dwm_test\session.txt+C:\dwm_test\dwmwin.txt+C:\dwm_test\client.txt+C:\dwm_test\ghost.txt+C:\dwm_test\crash.txt C:\dwm_test\all.txt'
get 'C:\dwm_test\all.txt' "$OUT/$TAG.txt"
get "C:\\dwm_test\\etw\\$TAG.csv" "$OUT/$TAG.csv"
echo "[$(date +%H:%M:%S)] $TAG: done"
