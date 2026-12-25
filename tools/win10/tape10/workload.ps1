# Runs in the 10240 guest, in the user's interactive session (vmrun runProgramInGuest -activeWindow -interactive):
# the scripted window workload a 10240 tape records (docs/win10-plan.md, Phase 3). Win32 apps only (no UWP).
# Covers: create/show/destroy of top-level and child windows, move, resize, minimize/restore/maximize, activation,
# z-order changes, typing (child repaint), menus, a layered window, and closing.
param([int]$Rounds = 2, [string]$Log = 'C:\opendwm\tapes\workload.log')
$ErrorActionPreference = 'Continue'
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint f);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern int GetWindowLong(IntPtr h, int i);
  [DllImport("user32.dll")] public static extern int SetWindowLong(IntPtr h, int i, int v);
  [DllImport("user32.dll")] public static extern bool SetLayeredWindowAttributes(IntPtr h, uint key, byte a, uint f);
}
'@
Add-Type -AssemblyName System.Windows.Forms
function L($s) { Add-Content -Path $Log -Value ("{0:HH:mm:ss.fff} {1}" -f (Get-Date), $s) }
function WaitWin($p) { for ($i = 0; $i -lt 50 -and $p.MainWindowHandle -eq 0; $i++) { Start-Sleep -Milliseconds 100; $p.Refresh() }; return $p.MainWindowHandle }

L "workload start, rounds $Rounds"
for ($r = 0; $r -lt $Rounds; $r++) {
  $apps = @()
  foreach ($exe in 'notepad.exe', 'mspaint.exe', 'charmap.exe', 'write.exe', 'cmd.exe') {
    try { $p = Start-Process $exe -PassThru; $apps += $p; L "start $exe pid $($p.Id)" } catch { L "start $exe failed: $_" }
    Start-Sleep -Milliseconds 700
  }
  Start-Sleep 2
  $i = 0
  foreach ($p in $apps) {
    $h = WaitWin $p
    if ($h -eq 0) { L "no window for pid $($p.Id)"; continue }
    L "pid $($p.Id) hwnd $h"
    [W]::SetForegroundWindow($h) | Out-Null; Start-Sleep -Milliseconds 300
    for ($k = 0; $k -lt 10; $k++) { [W]::SetWindowPos($h, 0, 50 + 20 * $k + 30 * $i, 40 + 15 * $k, 0, 0, 0x15) | Out-Null; Start-Sleep -Milliseconds 40 }
    for ($k = 0; $k -lt 10; $k++) { [W]::SetWindowPos($h, 0, 0, 0, 400 + 25 * $k, 300 + 15 * $k, 0x16) | Out-Null; Start-Sleep -Milliseconds 40 }
    [W]::ShowWindow($h, 6) | Out-Null; Start-Sleep -Milliseconds 500     # minimize
    [W]::ShowWindow($h, 9) | Out-Null; Start-Sleep -Milliseconds 500     # restore
    [W]::ShowWindow($h, 3) | Out-Null; Start-Sleep -Milliseconds 500     # maximize
    [W]::ShowWindow($h, 9) | Out-Null; Start-Sleep -Milliseconds 300
    $i++
  }
  # Typing into notepad (child edit repaints), a menu, then alt-tab style activation.
  $np = $apps | Where-Object { $_.ProcessName -eq 'notepad' } | Select-Object -First 1
  if ($np -and $np.MainWindowHandle -ne 0) {
    [W]::SetForegroundWindow($np.MainWindowHandle) | Out-Null; Start-Sleep -Milliseconds 300
    [System.Windows.Forms.SendKeys]::SendWait("opendwm phase 3 tape round $r{ENTER}The quick brown fox.{ENTER}")
    [System.Windows.Forms.SendKeys]::SendWait("%f"); Start-Sleep -Milliseconds 600
    [System.Windows.Forms.SendKeys]::SendWait("{ESC}{ESC}"); Start-Sleep -Milliseconds 300
    L "typed into notepad"
    # A layered window: notepad at 60% alpha, then back.
    $hn = $np.MainWindowHandle
    $ex = [W]::GetWindowLong($hn, -20)
    [W]::SetWindowLong($hn, -20, $ex -bor 0x80000) | Out-Null
    [W]::SetLayeredWindowAttributes($hn, 0, 150, 2) | Out-Null; Start-Sleep -Milliseconds 800
    [W]::SetWindowLong($hn, -20, $ex) | Out-Null; Start-Sleep -Milliseconds 300
    L "layered on/off"
  }
  foreach ($p in $apps) { if ($p.MainWindowHandle -ne 0) { [W]::SetForegroundWindow($p.MainWindowHandle) | Out-Null; Start-Sleep -Milliseconds 250 } }
  # Topmost on/off for z-order.
  foreach ($p in $apps) { if ($p.MainWindowHandle -ne 0) { [W]::SetWindowPos($p.MainWindowHandle, -1, 0, 0, 0, 0, 0x13) | Out-Null; [W]::SetWindowPos($p.MainWindowHandle, -2, 0, 0, 0, 0, 0x13) | Out-Null } }
  Start-Sleep 1
  foreach ($p in $apps) {
    try { if (-not $p.HasExited) { $p.CloseMainWindow() | Out-Null; Start-Sleep -Milliseconds 500 } } catch {}
    try { if (-not $p.HasExited) { [System.Windows.Forms.SendKeys]::SendWait("{TAB}{ENTER}"); Start-Sleep -Milliseconds 300 } } catch {}   # notepad's "Don't Save"
    try { if (-not $p.HasExited) { $p.Kill(); L "killed $($p.Id)" } } catch {}
  }
  L "round $r done"
  Start-Sleep 1
}
L "workload end"
