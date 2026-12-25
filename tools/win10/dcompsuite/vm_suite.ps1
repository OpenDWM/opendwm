<#
.SYNOPSIS
  Runs dcompsuite's pages in the 10240 VM, one screenshot and one layout file per page (README.md).

.DESCRIPTION
  Copies dcompsuite.exe to C:\Users\Public\dsuite\<Name>\ in the guest and runs each page there in the logged-on
  user's session (`--page N --still --seconds S --layout ...`). Once the page is still, vmrun captures the guest's
  screen. Writes shared\dcompsuite\<Name>\page-NN.png and page-NN.json, and run.txt (the guest's DWM processes before
  and after, and every page's failed cells). report.py compares two such runs.

  Whichever DWM runs in the guest is the one tested. Run Windows' own DWM (`dwmswitch system32`, elevated, in the
  guest) with -Dwmapi C:\Windows\System32\dwmapi.dll.orig: Windows' own dwmapi.dll is copied beside the exe, so the
  suite never pairs OpenDWM's dwmapi with Windows' DWM (CLAUDE.md, "No mixed stacks"). dwmapi.dll must not be a
  KnownDLL in the guest for that copy to load (10240's list has no dwmapi).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\dcompsuite\vm_suite.ps1' -Name opendwm"
  powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\dcompsuite\vm_suite.ps1' -Name genuine -Dwmapi C:\Windows\System32\dwmapi.dll.orig"
#>
param(
    [Parameter(Mandatory)][string]$Name,
    [ValidateSet('10240', '19041')][string]$Vm = '10240',
    [int[]]$Pages = 1..11,
    [string]$Dwmapi = '',
    [string]$Exe = (Join-Path $PSScriptRoot '..\..\..\build\dcompsuite\Release\dcompsuite.exe'),
    [string]$OutDir = (Join-Path $PSScriptRoot "..\..\..\shared\dcompsuite\$Name"),
    [int]$Settle = 5,
    [int]$Seconds = 8,
    [string]$Cells = ''
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\..\vm.ps1') $Vm
$guestDir = "C:\Users\Public\dsuite\$Name"
$Exe = [IO.Path]::GetFullPath($Exe)
$OutDir = [IO.Path]::GetFullPath($OutDir)
if (-not (Test-Path $Exe)) { throw "$Exe not found (cmake --build build/dcompsuite --config Release)" }
New-Item -ItemType Directory -Force $OutDir | Out-Null

function DwmProcesses {
    (Invoke-Vmrun @('listProcessesInGuest', $vmx)).Out -split "`n" | Where-Object { $_ -match 'cmd=(dwm|dwmlaunch)\.exe' }
}

$log = @("dcompsuite run '$Name', $(Get-Date -Format s)", 'Guest DWM before:') + (DwmProcesses | ForEach-Object { "  $_" })

Invoke-Vmrun @('createDirectoryInGuest', $vmx, 'C:\Users\Public\dsuite') -AllowFail | Out-Null
Invoke-Vmrun @('createDirectoryInGuest', $vmx, $guestDir) -AllowFail | Out-Null
Invoke-Vmrun @('copyFileFromHostToGuest', $vmx, $Exe, "$guestDir\dcompsuite.exe") | Out-Null
if ($Vm -eq '19041') {
    # Host captureScreen can return black frames on 19041: capture inside the guest with GDI CopyFromScreen.
    $cap = Join-Path $env:TEMP 'dsuite_gdicap.ps1'
    [IO.File]::WriteAllText($cap, @'
param([string]$Out)
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
'@)
    Invoke-Vmrun @('copyFileFromHostToGuest', $vmx, $cap, "$guestDir\gdicap.ps1") | Out-Null
}
if ($Dwmapi) {
    # vmrun quotes every argument: the copy goes through a one-line .cmd (CLAUDE.md, Machines).
    $cmd = Join-Path $env:TEMP 'dsuite_copy.cmd'
    Set-Content -Encoding ascii $cmd "copy /y `"$Dwmapi`" `"$guestDir\dwmapi.dll`""
    Invoke-Vmrun @('copyFileFromHostToGuest', $vmx, $cmd, "$guestDir\copy.cmd") | Out-Null
    Invoke-Vmrun @('runProgramInGuest', $vmx, 'C:\Windows\System32\cmd.exe', '/c', "$guestDir\copy.cmd") | Out-Null
    $log += "App-local dwmapi.dll: $Dwmapi"
}
else {
    Invoke-Vmrun @('deleteFileInGuest', $vmx, "$guestDir\dwmapi.dll") -AllowFail | Out-Null
}

foreach ($n in $Pages) {
    $nn = '{0:D2}' -f $n
    Invoke-Vmrun @('deleteFileInGuest', $vmx, "$guestDir\page-$nn.json") -AllowFail | Out-Null
    $started = Get-Date
    $runArgs = @('runProgramInGuest', $vmx, '-noWait', '-activeWindow', '-interactive', "$guestDir\dcompsuite.exe",
                 '--page', "$n", '--still', '--seconds', "$Seconds", '--layout', "$guestDir\page-$nn.json")
    if ($Cells) { $runArgs += @('--cells', $Cells) }
    Invoke-Vmrun $runArgs | Out-Null
    Start-Sleep -Seconds $Settle
    if ($Vm -eq '19041') {
        Invoke-Vmrun @('runProgramInGuest', $vmx, '-activeWindow', '-interactive',
                       'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe',
                       '-WindowStyle', 'Hidden', '-ExecutionPolicy', 'Bypass', '-File', "$guestDir\gdicap.ps1",
                       '-Out', "$guestDir\page-$nn.png") | Out-Null
        Invoke-Vmrun @('copyFileFromGuestToHost', $vmx, "$guestDir\page-$nn.png", (Join-Path $OutDir "page-$nn.png")) | Out-Null
    }
    else {
        Invoke-Vmrun @('captureScreen', $vmx, (Join-Path $OutDir "page-$nn.png")) | Out-Null
    }
    $left = $Seconds + 1 - ((Get-Date) - $started).TotalSeconds
    if ($left -gt 0) { Start-Sleep -Milliseconds ([int]($left * 1000)) }
    $r = Invoke-Vmrun @('copyFileFromGuestToHost', $vmx, "$guestDir\page-$nn.json", (Join-Path $OutDir "page-$nn.json")) -AllowFail
    if ($r.Code -ne 0) { $log += "page ${n}: no layout file (the suite did not start, or failed before its first commit)"; continue }
    $j = Get-Content -Raw -Encoding UTF8 (Join-Path $OutDir "page-$nn.json") | ConvertFrom-Json
    if ($n -eq $Pages[0]) { $log += "System: $($j.system)" }
    $failed = @($j.cells | Where-Object { $_.hr -ne '0x00000000' })
    $log += "page ${n} $($j.name): $($j.cells.Count) cells, $($failed.Count) failed, commit $($j.commit)"
    foreach ($c in $failed) { $log += "  $($c.id): $($c.error)" }
}

$log += 'Guest DWM after:'
$log += DwmProcesses | ForEach-Object { "  $_" }
$log | Set-Content -Encoding UTF8 (Join-Path $OutDir 'run.txt')
$log | ForEach-Object { Write-Host $_ }
