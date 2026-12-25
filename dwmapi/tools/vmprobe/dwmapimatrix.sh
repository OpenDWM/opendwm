#!/bin/bash
# Layer 8 (docs/plan.md): the sister projects' VM scripts on our DWM stack, once with Windows' own dwmapi.dll and once with ours.
#   dwmapimatrix.sh <stack name> <host output dir> <rva OnTriggeredInfoNotification> <rva CDisqualifiedNotification::Show> [dll ...]
# The stack is whatever System32 holds: install ours beforehand (../../../tools/win10/win7stack.cmd). Windows' own dwmapi on our stack is
# the one mix of modules kept; our dwmapi never runs on the genuine stack, so there pass orig alone (the reference). dll is orig
# (System32\dwmapi_orig.dll) or ours (C:\dwm_test\dwmapi_l8), default "orig ours". For each: dwmapiswap.cmd, uxsms restarted (a fresh dwm.exe), explorer restarted (so every process of the session
# loads the DLL under test), then into <dir>/<stack>-<dll>/: dwmapil8.sh, ../dwm's dwmghost.sh and dwmui.sh, ../dwmredir's
# dwmredirsession.sh and dwmdxsession.sh quick (outputs <tag>.session.csv, .ghost.txt, -ui.txt, .redir.txt, .redir.csv,
# .dxsession.txt, the screenshots). The width and height of the guest's screen are fixed (1718 x 929). Compare a stack's two stages
# with dwmapimatrixdiff.py. To restore a stack afterwards, rename each DLL in use before copying it back: dwm.exe may still hold it.
source "$(dirname "$0")/../../../tools/vm.sh"
STACK=$1; OUT=$2; RVA=$3; SHOW=$4; shift 4
DLLS=${*:-orig ours}
HERE=$(cd "$(dirname "$0")" && pwd)
DWMV=$(cd "$HERE/../../../dwm/tools/vmprobe" && pwd)
REDIRV=$(cd "$HERE/../../../dwmredir/tools/vmprobe" && pwd)
log() { echo "[$(date +%H:%M:%S)] $*" | tee -a "$(cygpath "$OUT")/matrix.log"; }
mkdir -p "$(cygpath "$OUT")"
for dll in $DLLS; do
  dir="$OUT\\$STACK-$dll"; udir=$(cygpath "$dir"); mkdir -p "$udir"
  tag="$STACK-$dll"
  if [ "$dll" = orig ]; then g 'call C:\dwm_test\dwmapiswap.cmd orig > C:\dwm_test\swapm.txt 2>&1'
  else g 'call C:\dwm_test\dwmapiswap.cmd install C:\dwm_test\dwmapi_l8 > C:\dwm_test\swapm.txt 2>&1'; fi
  g 'net stop uxsms & net start uxsms & taskkill /f /im explorer.exe'
  "$V" "${A[@]}" runProgramInGuest "$X" -noWait -activeWindow -interactive 'C:\Windows\explorer.exe'
  sleep 25
  g 'certutil -hashfile C:\Windows\System32\dwmapi.dll SHA1 >> C:\dwm_test\swapm.txt & for %%F in (dwm.exe uDWM.dll dwmcore.dll dwmredir.dll) do certutil -hashfile C:\Windows\System32\%%F SHA1 >> C:\dwm_test\swapm.txt'
  get 'C:\dwm_test\swapm.txt' "$udir/swap.txt"
  log "$tag: installed; dwmapi $(tr -d '\r' < "$udir/swap.txt" | grep -A1 'dwmapi.dll' | tail -1)"
  # The scripts share output names (<tag>.csv, <tag>.txt): each one's are renamed before the next runs.
  log "$tag: dwmapil8";        bash "$HERE/dwmapil8.sh" "$tag" "$dir" 1718 929 > "$udir/l8.log" 2>&1
  mv -f "$udir/$tag.csv" "$udir/$tag.session.csv"
  log "$tag: dwmghost";        bash "$DWMV/dwmghost.sh" "$tag" "$udir" > "$udir/ghost.log" 2>&1
  mv -f "$udir/$tag.txt" "$udir/$tag.ghost.txt"
  log "$tag: dwmui";           bash "$DWMV/dwmui.sh" "$tag" "$udir" "$RVA" "$SHOW" > "$udir/ui.log" 2>&1
  log "$tag: dwmredirsession"; bash "$REDIRV/dwmredirsession.sh" "$tag" "$udir" 1718 929 > "$udir/redir.log" 2>&1
  mv -f "$udir/$tag.txt" "$udir/$tag.redir.txt"; mv -f "$udir/$tag.csv" "$udir/$tag.redir.csv"
  log "$tag: dwmdxsession";    bash "$REDIRV/dwmdxsession.sh" "$tag" "$udir" quick > "$udir/dx.log" 2>&1
  mv -f "$udir/$tag.txt" "$udir/$tag.dxsession.txt"
  log "$tag: done"
done
log "$STACK: done"
