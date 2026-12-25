<#
.SYNOPSIS
  Runs the stack in hosted mode on the 10240 or the LTSC 2021 (19041) VM (docs/win10-plan.md, Phase 3;
  docs/win10-19041-plan.md, P2): `C:\opendwm\dwm.exe --hosted` in the user's session, on top of the genuine DWM, with
  screenshots.

.DESCRIPTION
  Copies the staged stack (build\bin\Release: the five binaries and theme\) to C:\opendwm\, starts
  our dwm.exe --hosted (no wait), takes a screenshot after -SettleSeconds, optionally runs
  tools\win10\tape10\workload.ps1 for -Rounds rounds, keeps it running for -Seconds in all (a screenshot every
  -ShotEvery seconds), checks it is still alive, and stops it: only the process whose image is C:\opendwm\dwm.exe, never
  the genuine dwm.exe. Hosted mode registers nothing with win32k and touches no system file, so no snapshot is needed.
  Output: shared\hosted10\<Name>-*.png (each from the host and, as *-gdi.png, from inside the guest) and <Name>.txt
  (process checks), and the observer's stream as
  shared\tapes10\hosted-<Name>.w7.tape; on -Vm 19041, shared\hosted19041\ and shared\tapes19041\.
  On 10240, C:\opendwm\dwm.exe may be the session's DWM (dwmswitch): run this only while the session runs Windows' own.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\vm_hosted.ps1' -Name h1 -Seconds 60 -Rounds 1"
  powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\vm_hosted.ps1' -Vm 19041 -Name h1 -Seconds 600 -ShotEvery 120"
#>
param(
    [ValidateSet('10240', '19041')][string]$Vm = '10240',
    [string]$Name = 'h1',
    [int]$Seconds = 60,
    [int]$SettleSeconds = 10,
    [int]$ShotEvery = 0,
    [int]$Rounds = 0,
    [string]$BinDir = (Join-Path $PSScriptRoot '..\..\build\bin\Release')
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
. (Join-Path $PSScriptRoot '..\vm.ps1') $Vm
$suffix = @{ '10240' = '10'; '19041' = '19041' }[$Vm]
$BinDir = [IO.Path]::GetFullPath($BinDir)
$out = Join-Path $root "shared\hosted$suffix"
$scratch = Join-Path $env:TEMP 'opendwm_hosted'
New-Item -ItemType Directory -Force $out, $scratch | Out-Null

function G([string[]]$lines) {
    $f = Join-Path $scratch 'step.cmd'
    [IO.File]::WriteAllText($f, "@echo off`r`n" + ($lines -join "`r`n") + "`r`nexit /b 0`r`n")
    V @('CopyFileFromHostToGuest', $vmx, $f, 'C:\opendwm\step.cmd') | Out-Null
    V @('runProgramInGuest', $vmx, 'C:\opendwm\step.cmd') -AllowFail | Out-Null
}
# Our dwm.exe only: matched by image path. Writes C:\opendwm\hosted.txt.
$ps = "Get-Process dwm | Where-Object { `$_.Path -eq 'C:\opendwm\dwm.exe' } | ForEach-Object { 'ours ' + `$_.Id + ' ' + `$_.Path }"
function Check([string]$tag) {
    G @("echo [$tag] >> C:\opendwm\hosted.txt",
        "powershell -NoProfile -Command `"$ps`" >> C:\opendwm\hosted.txt",
        'tasklist /fi "imagename eq dwm.exe" >> C:\opendwm\hosted.txt')
}
# Each screenshot twice: the host's captureScreen (it can show old frames, and on 19041 showed none of ours) and
# <file>-gdi.png, taken in the guest's session with GDI's CopyFromScreen, which gets what the session's DWM composed.
$cap = Join-Path $scratch 'gdicap.ps1'
[IO.File]::WriteAllText($cap, @'
param([string]$Out)
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
$b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
$bmp.Save($Out, [System.Drawing.Imaging.ImageFormat]::Png)
'@)
function Shot([string]$file) {
    V @('captureScreen', $vmx, (Join-Path $out "$file.png")) -AllowFail | Out-Null
    V @('runProgramInGuest', $vmx, '-activeWindow', '-interactive', 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe',
        '-WindowStyle', 'Hidden', '-ExecutionPolicy', 'Bypass', '-File', 'C:\opendwm\gdicap.ps1', '-Out', "C:\opendwm\$file-gdi.png") -AllowFail | Out-Null
    V @('CopyFileFromGuestToHost', $vmx, "C:\opendwm\$file-gdi.png", (Join-Path $out "$file-gdi.png")) -AllowFail | Out-Null
    V @('deleteFileInGuest', $vmx, "C:\opendwm\$file-gdi.png") -AllowFail | Out-Null
}

$files = 'dwm.exe', 'uDWM.dll', 'dwmcore.dll', 'dwmredir.dll', 'dwmapi.dll'
foreach ($f in $files) { if (-not (Test-Path (Join-Path $BinDir $f))) { throw "$f not in $BinDir (build the superbuild)" } }
V @('createDirectoryInGuest', $vmx, 'C:\opendwm') -AllowFail | Out-Null
V @('createDirectoryInGuest', $vmx, 'C:\opendwm\theme') -AllowFail | Out-Null
V @('createDirectoryInGuest', $vmx, 'C:\opendwm\tape10') -AllowFail | Out-Null
foreach ($f in $files) { V @('CopyFileFromHostToGuest', $vmx, (Join-Path $BinDir $f), "C:\opendwm\$f") | Out-Null }
foreach ($t in Get-ChildItem (Join-Path $BinDir 'theme') -File -Recurse) {
    $rel = $t.FullName.Substring((Join-Path $BinDir 'theme').Length + 1)
    if ($rel.Contains('\')) { V @('createDirectoryInGuest', $vmx, "C:\opendwm\theme\$(Split-Path $rel)") -AllowFail | Out-Null }
    V @('CopyFileFromHostToGuest', $vmx, $t.FullName, "C:\opendwm\theme\$rel") | Out-Null
}
V @('CopyFileFromHostToGuest', $vmx, (Join-Path $PSScriptRoot 'tape10\workload.ps1'), 'C:\opendwm\tape10\workload.ps1') | Out-Null
V @('CopyFileFromHostToGuest', $vmx, $cap, 'C:\opendwm\gdicap.ps1') | Out-Null
G @('del /q C:\opendwm\hosted.txt C:\opendwm\hosted.log C:\opendwm\udwm.log C:\opendwm\tapes\workload.log 2>nul', 'mkdir C:\opendwm\tapes 2>nul')

$t0 = Get-Date
Write-Host 'start dwm.exe --hosted'
V @('runProgramInGuest', $vmx, '-noWait', '-activeWindow', '-interactive', 'C:\opendwm\dwm.exe', '--hosted') | Out-Null
try {
    Start-Sleep $SettleSeconds
    Check 'settled'
    Shot "$Name-0settled"
    if ($Rounds -gt 0) {
        # Not waited for: the periodic screenshots below fall inside the workload.
        Write-Host "workload, $Rounds rounds"
        V @('runProgramInGuest', $vmx, '-noWait', '-activeWindow', '-interactive', 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe',
            '-ExecutionPolicy', 'Bypass', '-File', 'C:\opendwm\tape10\workload.ps1', '-Rounds', "$Rounds") -AllowFail | Out-Null
    }
    $i = 0
    while (((Get-Date) - $t0).TotalSeconds -lt $Seconds) {
        $step = if ($ShotEvery -gt 0) { $ShotEvery } else { $Seconds }
        Start-Sleep ([Math]::Max(1, [Math]::Min($step, $Seconds - ((Get-Date) - $t0).TotalSeconds)))
        if ($ShotEvery -gt 0) { $i++; Shot ("$Name-2t{0:D3}" -f $i); Check "t$i" }
    }
    Check 'end'
    Shot "$Name-3end"
}
finally {
    Write-Host 'stop our dwm.exe'
    G @("powershell -NoProfile -Command `"Get-Process dwm | Where-Object { `$_.Path -eq 'C:\opendwm\dwm.exe' } | Stop-Process -Force`"")
    V @('CopyFileFromGuestToHost', $vmx, 'C:\opendwm\hosted.txt', (Join-Path $out "$Name.txt")) -AllowFail | Out-Null
    V @('CopyFileFromGuestToHost', $vmx, 'C:\opendwm\hosted.log', (Join-Path $out "$Name.log")) -AllowFail | Out-Null
    V @('CopyFileFromGuestToHost', $vmx, 'C:\opendwm\udwm.log', (Join-Path $out "$Name.udwm.log")) -AllowFail | Out-Null
    # The observer's stream (Win7 form), for grammar10.py.
    V @('CopyFileFromGuestToHost', $vmx, 'C:\opendwm\hosted.w7.tape', (Join-Path $root "shared\tapes$suffix\hosted-$Name.w7.tape")) -AllowFail | Out-Null
    V @('CopyFileFromGuestToHost', $vmx, 'C:\opendwm\tapes\workload.log', (Join-Path $out "$Name.workload.log")) -AllowFail | Out-Null
}
Get-Content (Join-Path $out "$Name.txt") -ErrorAction SilentlyContinue | Write-Host
Write-Host ("hosted run {0}: {1:N0} s; screenshots in {2}" -f $Name, ((Get-Date) - $t0).TotalSeconds, $out)
