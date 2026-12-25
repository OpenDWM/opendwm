<#
.SYNOPSIS
  Records a 10240 tape (docs/win10-plan.md, Phase 3: the port; docs/dcomp-plan.md, D0: the DirectComposition frames)
  in the 10240 VM and copies it to shared\tapes10\<Name>.tape. -Vm 19041: a tape of the LTSC 2021 VM, port traffic
  only (docs/win10-19041-plan.md, P0), in shared\tapes19041\.

.DESCRIPTION
  1. Takes no snapshot (the user manages the VM's snapshots); prints the ones there are.
  2. Copies build\tape10\{dwmlaunch.exe,dwmtape10.dll} and the workloads to C:\opendwm\tape10\ in the guest.
  3. Elevated: sets DWM DisableSessionTermination = 1 and IFEO dwm.exe Debugger = C:\opendwm\tape10\dwmlaunch.exe, and
     ends dwm.exe. dwminit relaunches it through the launcher, which loads the recorder into the genuine dwm.exe.
  4. -Workload win32: runs workload.ps1 in the user's session, then takes a screenshot.
     -Workload dcomp: runs workload_dcomp.ps1 once per step of -Steps, with a screenshot after each
     (<Name>.<nn>.<step>.png), and copies the window list to <Name>.windows.txt (dcomptape.py names channels by it).
  5. Always (finally): deletes the IFEO value and ends dwm.exe, so dwminit brings back the genuine DWM unrecorded,
     copies the tape, launch.log and workload.log to the host, and once the genuine DWM runs deletes
     DisableSessionTermination again (unless it was set before).
  Build first: tools\win10\tape10\build.cmd (from the repo root).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\tape10\tape10_session.ps1' -Name s1"
  powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\tape10\tape10_session.ps1' -Name d1 -Workload dcomp"
#>
param(
    [string]$Name = 's1',
    [int]$Rounds = 2,
    [switch]$NoWorkload,
    [int]$IdleSeconds = 0,
    [ValidateSet('win32', 'dcomp')][string]$Workload = 'win32',
    [string[]]$Steps = @('idle', 'windows', 'start-open', 'windows', 'start-close', 'actioncenter-open', 'windows',
                         'actioncenter-close', 'taskview-open', 'windows', 'taskview-close', 'settings-open', 'windows',
                         'settings-page', 'alttab-hold', 'alttab-release', 'settings-close', 'probe', 'windows',
                         'probe-commits', 'idle'),
    [ValidateSet('10240', '19041')][string]$Vm = '10240'
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\..'))
. (Join-Path $PSScriptRoot '..\..\vm.ps1') $Vm
$bin = Join-Path $root 'build\tape10'
$out = Join-Path $root @{ '10240' = 'shared\tapes10'; '19041' = 'shared\tapes19041' }[$Vm]
$scratch = Join-Path $env:TEMP 'opendwm_tape10'
New-Item -ItemType Directory -Force $out, $scratch | Out-Null
$ifeo = 'HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\dwm.exe'

# One guest command line, elevated, through a .cmd (vmrun quotes every argument).
function G([string[]]$lines, [switch]$AllowFail) {
    $f = Join-Path $scratch 'step.cmd'
    [IO.File]::WriteAllText($f, "@echo off`r`n" + ($lines -join "`r`n") + "`r`n")
    V @('CopyFileFromHostToGuest', $vmx, $f, 'C:\opendwm\step.cmd') | Out-Null
    return V @('runProgramInGuest', $vmx, 'C:\opendwm\step.cmd') -AllowFail:$AllowFail
}
function Get([string]$guest, [string]$host_) { V @('CopyFileFromGuestToHost', $vmx, $guest, $host_) -AllowFail | Out-Null }

foreach ($f in 'dwmlaunch.exe', 'dwmtape10.dll') { if (-not (Test-Path (Join-Path $bin $f))) { throw "$f missing: run tools\win10\tape10\build.cmd" } }

Write-Host (V @('listSnapshots', $vmx))

V @('createDirectoryInGuest', $vmx, 'C:\opendwm\tape10') -AllowFail | Out-Null
V @('createDirectoryInGuest', $vmx, 'C:\opendwm\tapes') -AllowFail | Out-Null

# A tape is ground truth only from Windows' own stack. Stop, before anything changes in the guest, when dwm.exe has an
# IFEO Debugger, its own or a filter subkey's (a dwmswitch choice, which this script would overwrite and then delete),
# or when System32's dwmapi.dll is not Windows' own: its fixed file version is not 10.x (OpenDWM's carries its own
# version, or none). The fixed version, because Windows can take a file's version strings from its .mui.
$dwmKey = 'HKLM\SOFTWARE\Microsoft\Windows\DWM'
G @("reg query `"$ifeo`" /v Debugger /s > C:\opendwm\tapes\pre.txt 2>&1",
    'powershell -NoProfile -Command "''dwmapi='' + (Get-Item C:\Windows\System32\dwmapi.dll).VersionInfo.FileMajorPart" >> C:\opendwm\tapes\pre.txt',
    "reg query `"$dwmKey`" /v DisableSessionTermination >> C:\opendwm\tapes\pre.txt 2>&1") -AllowFail | Out-Null
Get 'C:\opendwm\tapes\pre.txt' (Join-Path $scratch 'pre.txt')
$pre = Get-Content -Raw (Join-Path $scratch 'pre.txt')
if ($pre -match 'Debugger\s+REG_SZ\s+(\S+)') { throw "dwm.exe has an IFEO Debugger ($($Matches[1])): run 'dwmswitch system32' in the guest first" }
if ($pre -notmatch '(?m)^dwmapi=10\s*$') { throw "System32's dwmapi.dll is not Windows' own (its version is not 10.x): a tape would not be Windows' own stack" }
# The recording ends the DWM twice. Without DisableSessionTermination, dwminit counts those exits: on 2026-11-15 the
# third one in a row ended the user's session, and in the next session the second one left no DWM at all (black
# screen; a restart of Windows recovered it). The value is set for the recording, and deleted, if it was not there
# before, only once Windows' DWM runs again (as vm_takeover.ps1 and dwmswitch do).
$hadDst = $pre -match 'DisableSessionTermination\s+REG_DWORD\s+0x1'
foreach ($f in 'dwmlaunch.exe', 'dwmtape10.dll') { V @('CopyFileFromHostToGuest', $vmx, (Join-Path $bin $f), "C:\opendwm\tape10\$f") | Out-Null }
foreach ($f in 'workload.ps1', 'workload_dcomp.ps1') { V @('CopyFileFromHostToGuest', $vmx, (Join-Path $PSScriptRoot $f), "C:\opendwm\tape10\$f") | Out-Null }
$probeExe = Join-Path $root 'build\dcompprobe\dcompprobe.exe'     # tools\win10\dcompprobe\dcompprobe.cpp has the build line
if ($Workload -eq 'dcomp' -and ($Steps -match '^probe')) {
    if (-not (Test-Path $probeExe)) { throw "$probeExe missing: build tools\win10\dcompprobe\dcompprobe.cpp" }
    V @('CopyFileFromHostToGuest', $vmx, $probeExe, 'C:\opendwm\tape10\dcompprobe.exe') | Out-Null
}

$t0 = Get-Date
try {
    Write-Host 'install IFEO, restart dwm.exe through the launcher'
    G @('del /q C:\opendwm\tapes\*.tape C:\opendwm\tapes\*.log C:\opendwm\tapes\windows.txt 2>nul',
        'icacls C:\opendwm\tapes /grant *S-1-1-0:(OI)(CI)M >nul',
        'icacls C:\opendwm\tape10 /grant *S-1-1-0:(OI)(CI)RX >nul',
        "reg add `"$dwmKey`" /v DisableSessionTermination /t REG_DWORD /d 1 /f >nul",
        "reg add `"$ifeo`" /v Debugger /t REG_SZ /d C:\opendwm\tape10\dwmlaunch.exe /f >nul",
        'taskkill /f /im dwm.exe >nul') | Out-Null
    Start-Sleep 8
    G @('dir /b C:\opendwm\tapes > C:\opendwm\tapes\ls.txt', 'tasklist /fi "imagename eq dwm*" >> C:\opendwm\tapes\ls.txt') -AllowFail | Out-Null
    Get 'C:\opendwm\tapes\ls.txt' (Join-Path $scratch 'ls.txt')
    Get-Content (Join-Path $scratch 'ls.txt') | Write-Host
    Get 'C:\opendwm\tapes\launch.log' (Join-Path $scratch 'launch.log')
    if (Test-Path (Join-Path $scratch 'launch.log')) { Get-Content (Join-Path $scratch 'launch.log') | Write-Host }

    if (-not $NoWorkload -and $Workload -eq 'dcomp') {
        $i = 0
        foreach ($s in $Steps) {
            Write-Host "step $s"
            V @('runProgramInGuest', $vmx, '-activeWindow', '-interactive', 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe',
                '-ExecutionPolicy', 'Bypass', '-File', 'C:\opendwm\tape10\workload_dcomp.ps1', '-Step', $s) -AllowFail | Write-Host
            V @('captureScreen', $vmx, (Join-Path $out ('{0}.{1:D2}.{2}.png' -f $Name, $i, $s))) -AllowFail | Out-Null
            $i++
        }
    }
    elseif (-not $NoWorkload) {
        Write-Host "workload, $Rounds rounds"
        V @('runProgramInGuest', $vmx, '-activeWindow', '-interactive', 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe',
            '-ExecutionPolicy', 'Bypass', '-File', 'C:\opendwm\tape10\workload.ps1', '-Rounds', "$Rounds") -AllowFail | Write-Host
    }
    if ($IdleSeconds) { Start-Sleep $IdleSeconds }
    V @('captureScreen', $vmx, (Join-Path $out "$Name.png")) -AllowFail | Out-Null
}
finally {
    Write-Host 'remove IFEO, restart the genuine dwm.exe'
    G @("reg delete `"$ifeo`" /v Debugger /f >nul", 'taskkill /f /im dwmlaunch.exe >nul 2>nul', 'taskkill /f /im dwm.exe >nul 2>nul',
        'ping -n 4 127.0.0.1 >nul', 'dir /b /od C:\opendwm\tapes\dwm10-*.tape > C:\opendwm\tapes\tapes.txt 2>nul',
        'for %%F in (C:\opendwm\tapes\dwm10-*.tape) do copy /y %%F C:\opendwm\tapes\last.tape >nul',
        "reg query `"$ifeo`" > C:\opendwm\tapes\ifeo.txt 2>&1") -AllowFail | Out-Null
    Get 'C:\opendwm\tapes\last.tape' (Join-Path $out "$Name.tape")
    Get 'C:\opendwm\tapes\launch.log' (Join-Path $out "$Name.launch.log")
    Get 'C:\opendwm\tapes\workload.log' (Join-Path $out "$Name.workload.log")
    Get 'C:\opendwm\tapes\tapes.txt' (Join-Path $out "$Name.tapes.txt")
    Get 'C:\opendwm\tapes\windows.txt' (Join-Path $out "$Name.windows.txt")
    Get 'C:\opendwm\tapes\probe.log' (Join-Path $out "$Name.probe.log")
    Get 'C:\opendwm\tapes\ifeo.txt' (Join-Path $scratch 'ifeo.txt')
    if (Test-Path (Join-Path $scratch 'ifeo.txt')) { Get-Content (Join-Path $scratch 'ifeo.txt') | Write-Host }
    $probe = "if (Get-Process dwm -ErrorAction SilentlyContinue | Where-Object { `$_.Path -like '*\System32\dwm.exe' }) { 'GENUINE' } else { 'NONE' }"
    $genuine = $false
    for ($try = 0; $try -lt 12 -and -not $genuine; $try++) {
        Start-Sleep 5
        G @("powershell -NoProfile -Command `"$probe`" > C:\opendwm\tapes\genuine.txt") -AllowFail | Out-Null
        Get 'C:\opendwm\tapes\genuine.txt' (Join-Path $scratch 'genuine.txt')
        $genuine = (Get-Content (Join-Path $scratch 'genuine.txt') -ErrorAction SilentlyContinue) -match 'GENUINE'
    }
    if (-not $genuine) { Write-Host 'Windows'' DWM did not come back within 60 s: DisableSessionTermination stays set' }
    elseif (-not $hadDst) { G @("reg delete `"$dwmKey`" /v DisableSessionTermination /f >nul 2>nul") -AllowFail | Out-Null }
}
$tape = Join-Path $out "$Name.tape"
if (Test-Path $tape) { Write-Host ("tape: {0} ({1:N0} bytes, {2:N0} s)" -f $tape, (Get-Item $tape).Length, ((Get-Date) - $t0).TotalSeconds) }
else { Write-Host 'no tape'; exit 1 }
