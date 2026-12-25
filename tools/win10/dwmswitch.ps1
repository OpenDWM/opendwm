<#
.SYNOPSIS
  In a Windows 10 VM (10240, LTSC 2021): chooses the session's DWM, OpenDWM or System32's dwm.exe, and restarts the DWM with it. The choice
  stays until the next switch, across restarts of the DWM and of Windows.

.DESCRIPTION
  dwmswitch               which DWM runs, and which one is chosen
  dwmswitch opendwm       OpenDWM, from this script's folder (C:\opendwm: the binaries, theme\)
  dwmswitch system32      %SystemRoot%\System32\dwm.exe

  Installed in the guest as C:\opendwm\dwmswitch.cmd and dwmswitch.ps1. Switching needs an elevated command prompt.
  OpenDWM is chosen with a filtered Image File Execution Options value: under IFEO\dwm.exe, UseFilter = 1 and a subkey
  OpenDWM with FilterFullPath = System32's dwm.exe and Debugger = this folder's dwm.exe. dwminit's start of System32's
  dwm.exe then runs ours, which is not redirected again although it is named dwm.exe too (a plain Debugger value would
  be: docs/win10-plan.md section 6, 2026-12-12). DisableSessionTermination = 1 keeps repeated crashes from ending the
  session. Switching back deletes the value: OpenDWM watches it, closes its session port and exits, and dwminit starts
  System32's dwm.exe; DisableSessionTermination goes once that one runs. System32's files are not touched. A
  vm_takeover.ps1 run always ends with System32's DWM.

  If OpenDWM leaves no usable desktop, switch back from the host (vmrun's guest programs run elevated):
    vmrun -T ws -gu <user> -gp <password> runProgramInGuest "<vmx>" C:\opendwm\dwmswitch.cmd system32
  Deleting the subkey by hand does the same: reg delete "<IFEO>\dwm.exe\OpenDWM" /f
#>
param([string]$Mode = '')
$ErrorActionPreference = 'Stop'
$ifeo = 'HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\dwm.exe'
$filter = "$ifeo\OpenDWM"
$dwmKey = 'HKLM\SOFTWARE\Microsoft\Windows\DWM'
$ours = Join-Path $PSScriptRoot 'dwm.exe'
$system32 = Join-Path ([Environment]::SystemDirectory) 'dwm.exe'

function Value([string]$key, [string]$name) { (Get-ItemProperty "Registry::$key" -ErrorAction SilentlyContinue).$name }
function Running { @(Get-Process dwm -ErrorAction SilentlyContinue | ForEach-Object { $_.Path }) }

# Kills every dwm.exe; dwminit starts dwm.exe again, through the IFEO value if there is one. A switch to OpenDWM may:
# ours waits for the killed one to be gone before it creates the session port. Windows' own does not, and failed on the
# port a killed DWM still held (docs/win10-plan.md section 6, 2026-11-21), so a switch to System32's lets OpenDWM end
# itself, and kills only as the fallback.
function Restart { taskkill /f /im dwm.exe | Out-Null }

# Up to 60 s for the chosen dwm.exe, with one more restart halfway (as vm_takeover.ps1 does).
function WaitFor([string]$path) {
    for ($i = 1; $i -le 30; $i++) {
        Start-Sleep 2
        if ((Running) -contains $path) { return $true }
        if ($i -eq 15) { Restart }
    }
    return $false
}

function Chosen {
    $d = Value $ifeo 'Debugger'
    if ($d) { return "another IFEO Debugger: $d" }
    $f = Value $filter 'Debugger'
    if (-not $f) { return "System32 ($system32)" }
    if ((Value $ifeo 'UseFilter') -and $f -eq $ours -and (Value $filter 'FilterFullPath') -eq $system32) { return "OpenDWM ($ours)" }
    return "another IFEO Debugger: $f"
}

function Status {
    $chosen = Chosen
    Write-Host "Chosen:  $chosen"
    $paths = Running
    if (-not $paths) { Write-Host 'Running: no dwm.exe' }
    foreach ($p in $paths) { Write-Host "Running: $(if ($p) { $p } else { 'dwm.exe (path unknown: not elevated)' })" }
    # Windows' own binaries on Windows 10 have file version 10.x; OpenDWM's carry its own version, or none. The fixed version
    # is read, because Windows can take a file's version strings from its .mui.
    $v = (Get-Item $system32).VersionInfo
    if ($v.FileMajorPart -ne 10) {
        $n = "$($v.FileMajorPart).$($v.FileMinorPart).$($v.FileBuildPart).$($v.FilePrivatePart)"
        Write-Host "Note:    System32's dwm.exe is OpenDWM's (version $n), not Windows' own."
    }
    $v = (Get-Item (Join-Path ([Environment]::SystemDirectory) 'dwmapi.dll')).VersionInfo
    if ($v.FileMajorPart -ne 10) {
        Write-Host "Note:    System32's dwmapi.dll is OpenDWM's: applications see no DWM unless the DWM speaks the OpenDWM"
        Write-Host '         protocol (OpenDWM from 2026-11-13 on; not Windows'' own). docs/protocol.md in the repository.'
    }
}

if (-not $Mode) { Status; exit 0 }
if ($Mode -ne 'opendwm' -and $Mode -ne 'system32') { Write-Host 'usage: dwmswitch [opendwm | system32]'; exit 1 }
$principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host 'dwmswitch: switching needs an elevated command prompt.'
    exit 1
}

if ($Mode -eq 'opendwm') {
    foreach ($f in 'dwm.exe', 'uDWM.dll', 'dwmcore.dll', 'dwmredir.dll', 'dwmapi.dll') {
        if (-not (Test-Path (Join-Path $PSScriptRoot $f))) { Write-Host "dwmswitch: $f is not in $PSScriptRoot."; exit 1 }
    }
    # The DWM runs as DWM-n: it reads this folder, and writes logs\ (HKLM\SOFTWARE\OpenDWM LogDir, if set there).
    icacls $PSScriptRoot /grant '*S-1-1-0:(OI)(CI)RX' | Out-Null
    $logs = Join-Path $PSScriptRoot 'logs'
    if (Test-Path $logs) { icacls $logs /grant '*S-1-1-0:(OI)(CI)M' | Out-Null }
    reg add $dwmKey /v DisableSessionTermination /t REG_DWORD /d 1 /f | Out-Null
    # A plain Debugger value (the IFEO launcher's, before 2026-12-12) gives way to the filtered one.
    if (Value $ifeo 'Debugger') { reg delete $ifeo /v Debugger /f | Out-Null }
    reg add $ifeo /v UseFilter /t REG_DWORD /d 1 /f | Out-Null
    reg add $filter /v FilterFullPath /t REG_SZ /d $system32 /f | Out-Null
    reg add $filter /v Debugger /t REG_SZ /d $ours /f | Out-Null
    Write-Host 'Switching to OpenDWM...'
    Restart
    $ok = WaitFor $ours
}
else {
    if (Test-Path "Registry::$filter") { reg delete $filter /f | Out-Null }
    if ($null -ne (Value $ifeo 'UseFilter')) { reg delete $ifeo /v UseFilter /f | Out-Null }
    if (Value $ifeo 'Debugger') { reg delete $ifeo /v Debugger /f | Out-Null }
    # OpenDWM ends itself now (CSessionPort::WatchChoice); WaitFor kills only if it has not after 30 s.
    Write-Host "Switching to System32's DWM..."
    $ok = WaitFor $system32
    # Only now: deleted while dwminit still counted OpenDWM's exits, it gave up once (docs/win10-plan.md, run t3dbg).
    if ($ok) { reg delete $dwmKey /v DisableSessionTermination /f 2>$null | Out-Null }
}
Status
if (-not $ok) { Write-Host 'dwmswitch: the chosen dwm.exe did not start within 60 s.'; exit 1 }
exit 0
