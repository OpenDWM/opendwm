# Layer 8 (docs/plan.md): the window colour changed the way the Personalization control panel does it (themecpl.dll calls #127 and #131),
# for the Windows 7 VM's interactive session (64-bit PowerShell, System32's dwmapi.dll):
#   powershell -ExecutionPolicy Bypass -File dwmapicolor.ps1 <set|restore> <output file>
# set      saves the current parameters to C:\dwm_test\color_saved.txt (once), then sets a red colour with another intensity
# restore  sets the saved parameters back
# Each writes the parameters and DwmGetColorizationColor before and after.
param([string]$Action, [string]$Out)
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class DwmColor
{
    [DllImport("dwmapi.dll", EntryPoint = "#127")] public static extern int Get([Out] uint[] p);
    [DllImport("dwmapi.dll", EntryPoint = "#131")] public static extern int Set(uint[] p, uint f);
    [DllImport("dwmapi.dll")] public static extern int DwmGetColorizationColor(out uint c, out int opaque);
}
"@
function Show([string]$what) {
    $p = New-Object 'uint32[]' 7
    $hr = [DwmColor]::Get($p)
    $c = [uint32]0; $o = 0
    $hr2 = [DwmColor]::DwmGetColorizationColor([ref]$c, [ref]$o)
    "{0}: #127 0x{1:X8} p={2}; DwmGetColorizationColor 0x{3:X8} 0x{4:X8} {5}" -f $what, $hr, (($p | ForEach-Object { '{0:X8}' -f $_ }) -join ' '), $hr2, $c, $o | Out-File -Append $Out
    return ,$p
}
$saved = 'C:\dwm_test\color_saved.txt'
$p = Show 'before'
if ($Action -eq 'set') {
    if (-not (Test-Path $saved)) { ($p | ForEach-Object { [string]$_ }) -join ' ' | Out-File $saved }
    $q = $p.Clone()
    $q[0] = [uint32]0xC4D11F1F; $q[1] = [uint32]0xC4D11F1F; $q[2] = [uint32]60
    $hr = [DwmColor]::Set($q, 0)
} else {
    $q = [uint32[]]((Get-Content $saved).Trim() -split ' ' | ForEach-Object { [uint32]$_ })
    $hr = [DwmColor]::Set($q, 0)
}
"{0}: #131 0x{1:X8}" -f $Action, $hr | Out-File -Append $Out
Start-Sleep -Seconds 2
$null = Show 'after'
