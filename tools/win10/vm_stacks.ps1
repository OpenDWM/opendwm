<#
.SYNOPSIS
  Dumps every thread's stack of a process in the 10240 VM (-Vm 19041: the LTSC 2021 VM) with cdb, non-invasively (-pv:
  the process keeps running and is not debugged), with the public PDBs of the host's symbol cache. For a process that
  hangs, such as a genuine dwm.exe that composes nothing after a takeover (docs/win10-plan.md, Phase 4).

.DESCRIPTION
  Copies cdb (Windows Kits) to C:\opendwm\dbg\ and the symbol cache (-Symbols, default C:\symbols, a symstore layout
  that tools/win10/make_i64.ps1 filled) to C:\opendwm\sym\ in the guest once, then runs, elevated:
    cdb -pv -p <pid> -y srv*C:\opendwm\sym;C:\opendwm -c "~*kn 50; q"
  for each process named -Image (or only the one whose path is -Path), and copies the log to
  shared\takeover10\stacks-<Name>.log. -Commands replaces "~*kn 50": "!handle 0 0" counts the process's handles by
  type, "!handle 0 f Event" lists its events.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\vm_stacks.ps1' -Image dwm.exe -Name black1"
#>
param(
    [string]$Image = 'dwm.exe',
    [string]$Path = '',
    [string]$Name = 'stacks',
    [string]$Symbols = 'C:\symbols',
    [string]$Debuggers = "${env:ProgramFiles(x86)}\Windows Kits\10\Debuggers\x64",
    [string]$Commands = '~*kn 50',
    [ValidateSet('10240', '19041')][string]$Vm = '10240'
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
. (Join-Path $PSScriptRoot '..\vm.ps1') $Vm
$scratch = Join-Path $env:TEMP 'opendwm_stacks'
$out = Join-Path $root 'shared\takeover10'
New-Item -ItemType Directory -Force $scratch, $out | Out-Null

function G([string[]]$lines) {
    $f = Join-Path $scratch 'stacks.cmd'
    [IO.File]::WriteAllText($f, "@echo off`r`n" + ($lines -join "`r`n") + "`r`nexit /b 0`r`n")
    # Not vm_takeover.ps1's step.cmd: a census can run during a takeover.
    V @('CopyFileFromHostToGuest', $vmx, $f, 'C:\opendwm\stacks.cmd') | Out-Null
    V @('runProgramInGuest', $vmx, 'C:\opendwm\stacks.cmd') -AllowFail | Out-Null
}

foreach ($d in 'C:\opendwm', 'C:\opendwm\dbg', 'C:\opendwm\logs', 'C:\opendwm\sym') { V @('createDirectoryInGuest', $vmx, $d) -AllowFail | Out-Null }
foreach ($f in 'cdb.exe', 'dbgeng.dll', 'dbghelp.dll', 'dbgmodel.dll', 'dbgcore.dll', 'symsrv.dll', 'srcsrv.dll') {
    V @('CopyFileFromHostToGuest', $vmx, (Join-Path $Debuggers $f), "C:\opendwm\dbg\$f") -AllowFail | Out-Null
}
# !handle's extension (cdb looks in winxp\ next to itself).
V @('createDirectoryInGuest', $vmx, 'C:\opendwm\dbg\winxp') -AllowFail | Out-Null
V @('CopyFileFromHostToGuest', $vmx, (Join-Path $Debuggers 'winxp\ntsdexts.dll'), 'C:\opendwm\dbg\winxp\ntsdexts.dll') -AllowFail | Out-Null
# The symbol cache, once (a marker file says it is there).
$marker = Join-Path $scratch 'sym.txt'
V @('CopyFileFromGuestToHost', $vmx, 'C:\opendwm\sym\copied.txt', $marker) -AllowFail | Out-Null
if (-not (Test-Path $marker)) {
    Write-Host "copying the symbol cache $Symbols to C:\opendwm\sym"
    foreach ($file in Get-ChildItem $Symbols -Recurse -File) {
        $rel = $file.FullName.Substring($Symbols.TrimEnd('\').Length + 1)
        $dir = Split-Path $rel
        if ($dir) {
            $acc = 'C:\opendwm\sym'
            foreach ($part in $dir.Split('\')) { $acc = "$acc\$part"; V @('createDirectoryInGuest', $vmx, $acc) -AllowFail | Out-Null }
        }
        V @('CopyFileFromHostToGuest', $vmx, $file.FullName, "C:\opendwm\sym\$rel") | Out-Null
    }
    [IO.File]::WriteAllText($marker, 'copied')
    V @('CopyFileFromHostToGuest', $vmx, $marker, 'C:\opendwm\sym\copied.txt') | Out-Null
}

$filter = if ($Path) { "`$_.Path -eq '$Path'" } else { '$true' }
$base = [IO.Path]::GetFileNameWithoutExtension($Image)
$ps = "Get-Process $base -ErrorAction SilentlyContinue | Where-Object { $filter } | ForEach-Object { `$_.Id }"
G @("del /q C:\opendwm\logs\stacks.log C:\opendwm\logs\pids.txt 2>nul",
    "powershell -NoProfile -Command `"$ps`" > C:\opendwm\logs\pids.txt",
    ('for /f %%P in (C:\opendwm\logs\pids.txt) do (echo ==== pid %%P >> C:\opendwm\logs\stacks.log & C:\opendwm\dbg\cdb.exe -pv -p %%P -y srv*C:\opendwm\sym;C:\opendwm -c ".symopt+ 0x40; lm; ' + $Commands + '; q" < nul >> C:\opendwm\logs\stacks.log 2>&1)'))
$log = Join-Path $out "stacks-$Name.log"
V @('CopyFileFromGuestToHost', $vmx, 'C:\opendwm\logs\stacks.log', $log) -AllowFail | Out-Null
if (Test-Path $log) { Write-Host "stacks: $log ($((Get-Item $log).Length) bytes)" } else { Write-Host 'no stacks'; exit 1 }
