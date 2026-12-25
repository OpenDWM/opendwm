<#
.SYNOPSIS
  Runs the stack's dwm.exe --probe on the Windows 7, the 10240 or the LTSC 2021 (19041) VM (docs/win10-plan.md, Phase 2
  exit; docs/win10-19041-plan.md, P1 exit).

.DESCRIPTION
  Copies the five binaries and theme\ from the superbuild's bin folder into C:\opendwm\ in the guest (never
  System32), runs `C:\opendwm\dwm.exe --probe C:\opendwm\dwmprobe.txt` there and prints the report it writes. The probe
  loads dwmcore/dwmredir (static imports), uDWM (by name) and our dwmapi (by path), binds the platform layer for that
  OS, opens the theme and exits; it never touches the session. Exit code: the probe's (0 = all checks passed).

  The VM and its guest account: .config\<Vm>.conf (.config\example.conf).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\vm_probe.ps1' -Vm 10240"
#>
param(
    [ValidateSet('win7', '10240', '19041')][string]$Vm = '10240',
    [string]$BinDir = (Join-Path $PSScriptRoot '..\..\build\bin\Release'),
    [string]$GuestDir = 'C:\opendwm',
    [string]$OutFile,
    [switch]$NoInteractive
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\vm.ps1') $Vm
$BinDir = [IO.Path]::GetFullPath($BinDir)
if (-not $OutFile) { $OutFile = Join-Path $BinDir "dwmprobe_$Vm.txt" }

$files = 'dwm.exe', 'uDWM.dll', 'dwmcore.dll', 'dwmredir.dll', 'dwmapi.dll'
foreach ($f in $files) { if (-not (Test-Path (Join-Path $BinDir $f))) { throw "$f not in $BinDir (build the superbuild)" } }

Invoke-Vmrun @('createDirectoryInGuest', $vmx, $GuestDir) -AllowFail | Out-Null
Invoke-Vmrun @('createDirectoryInGuest', $vmx, "$GuestDir\theme") -AllowFail | Out-Null
foreach ($f in $files) { Invoke-Vmrun @('copyFileFromHostToGuest', $vmx, (Join-Path $BinDir $f), "$GuestDir\$f") | Out-Null }
foreach ($t in Get-ChildItem (Join-Path $BinDir 'theme') -File -Recurse) {
    $rel = $t.FullName.Substring((Join-Path $BinDir 'theme').Length + 1)
    if ($rel.Contains('\')) { Invoke-Vmrun @('createDirectoryInGuest', $vmx, "$GuestDir\theme\$(Split-Path $rel)") -AllowFail | Out-Null }
    Invoke-Vmrun @('copyFileFromHostToGuest', $vmx, $t.FullName, "$GuestDir\theme\$rel") | Out-Null
}
Invoke-Vmrun @('deleteFileInGuest', $vmx, "$GuestDir\dwmprobe.txt") -AllowFail | Out-Null

# In the logged-on user's session: without a desktop (vmrun's default) uxtheme refuses the theme with 0xD0000022.
$where = if ($NoInteractive) { @() } else { @('-activeWindow', '-interactive') }
$run = Invoke-Vmrun (@('runProgramInGuest', $vmx) + $where + @("$GuestDir\dwm.exe", '--probe', "$GuestDir\dwmprobe.txt")) -AllowFail
$code = 0
if ($run.Out -match 'exit code: (-?\d+)') { $code = [int]$Matches[1] } elseif ($run.Code -ne 0) { $code = $run.Code }
Invoke-Vmrun @('copyFileFromGuestToHost', $vmx, "$GuestDir\dwmprobe.txt", $OutFile) | Out-Null
Get-Content $OutFile | ForEach-Object { Write-Host $_ }
Write-Host "dwm.exe --probe on $Vm exited with $code; report: $OutFile"
exit $code
