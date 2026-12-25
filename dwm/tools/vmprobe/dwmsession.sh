#!/bin/bash
# Host side of the scripted session (docs/plan.md, layer 0 step 8, layer 5): dwmsession.sh <tag> <width> <height> <host output dir>
# Drives one run in the guest under an ETW trace and fetches <tag>.csv. dwmetw.cmd and dwmdrive.exe must already be in the guest. Each step waits long enough to settle.
# vmrun quotes each argument, so every guest command runs from a one-line .cmd written to C:\dwm_test\step.cmd.
source "$(dirname "$0")/../../../tools/vm.sh"
TAG=$1; W=$2; H=$3; OUT=$4
DRIVE='C:\dwmcore_test\dwmdrive.exe'
TMP="$OUT\\step.cmd"
# vmrun with the guest login; retried while VMware Tools refuses the login for a moment, which it does for some seconds
# around a DWM or display restart ("does not support empty passwords", "Anonymous guest operations").
vr() {
  local out i
  for i in 1 2 3 4 5 6 7 8 9 10 11 12; do
    out=$("$V" "${A[@]}" "$@" 2>&1)
    case "$out" in
      *"does not support empty passwords"*|*"Anonymous guest operations"*) sleep 5 ;;
      *) [ -n "$out" ] && echo "$out"; return 0 ;;
    esac
  done
  echo "$out"
}
g() {   # elevated
  printf '@echo off\r\n%s\r\n' "$1" > "$(cygpath "$TMP")"
  vr CopyFileFromHostToGuest "$X" "$TMP" 'C:\dwm_test\step.cmd'
  vr runProgramInGuest "$X" 'C:\dwm_test\step.cmd'
}
ui() { vr runProgramInGuest "$X" -activeWindow -interactive "$DRIVE" "$@"; }   # the user's session
step() { echo "[$(date +%H:%M:%S)] $TAG: $1"; }

step start;    g "call C:\\dwm_test\\dwmetw.cmd start $TAG"; sleep 3
step uxsms;    g 'net stop uxsms'; sleep 3; g 'net start uxsms'; sleep 10
step basic;    ui basic 1 4000; sleep 3
step mode;     ui mode 1280 800; sleep 5; ui mode "$W" "$H"; sleep 5
step adapter;  g "$DRIVE restart"; sleep 12
step age;      sleep 45     # past uxsms's 60 second rule since the start above
step kill-old; g 'taskkill /f /im dwm.exe'; sleep 10
step kill-new; g 'taskkill /f /im dwm.exe'; sleep 10   # under 60 seconds old: uxsms should not restart it
step procs;    vr listProcessesInGuest "$X" | grep -i -c 'dwm.exe'
step recover;  g 'net stop uxsms'; sleep 3; g 'net start uxsms'; sleep 8
step stop;     g "call C:\\dwm_test\\dwmetw.cmd stop $TAG"
vr CopyFileFromGuestToHost "$X" "C:\\dwm_test\\etw\\$TAG.csv" "$OUT\\$TAG.csv"
vr CopyFileFromGuestToHost "$X" "C:\\dwm_test\\etw\\$TAG.log" "$OUT\\$TAG.log"
step done
