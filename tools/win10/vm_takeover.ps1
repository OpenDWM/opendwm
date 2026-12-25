<#
.SYNOPSIS
  Phase 4 (docs/win10-plan.md): runs the staged stack as the session's DWM on the 10240 VM, or on the LTSC 2021 VM
  with -Vm 19041 (docs/win10-19041-plan.md, P3) ("takeover"), with screenshots, an optional workload and liveness
  checks, and always hands the session back to the genuine DWM.

.DESCRIPTION
  1. Takes no snapshot: the user keeps the VMs' snapshots.
  2. Copies the stack (build\bin\Release: the five binaries and theme\) and dwmswitch.cmd/.ps1 to C:\opendwm\ in the
     guest. A file the guest has in use (the theme a DWM maps, OpenDWM's binaries while dwmswitch.cmd runs it) is kept
     if identical; if it differs, the run stops here.
  3. Elevated: grants Everyone read on C:\opendwm and modify on C:\opendwm\logs (the DWM runs as DWM-n), sets
     HKLM\SOFTWARE\OpenDWM LogDir = C:\opendwm\logs (dwm.log, udwm.log, dwmcore.log),
     HKLM\Software\Microsoft\Windows\DWM DisableSessionTermination = 1 (repeated crashes neither end the session nor
     fall back to the basic display driver), and dwmswitch's filtered IFEO value (IFEO\dwm.exe UseFilter = 1, subkey
     OpenDWM: FilterFullPath = System32's dwm.exe, Debugger = C:\opendwm\dwm.exe), then ends dwm.exe. dwminit starts
     it again, and Windows runs ours instead, with the DWM-n token.
  4. Screenshots after -SettleSeconds and every -ShotEvery seconds (each from the host, and as *-gdi.png from inside
     the guest with GDI, which reads what the session's DWM composed: the host's can be stale or black), process checks (each DWM's working set, handles,
     private and virtual bytes, into status.txt), and optionally tools\win10\tape10\workload.ps1 in the user's
     session for -Rounds rounds, for -Seconds in all. -Workload dcomp instead runs tools\win10\tape10\workload_dcomp.ps1
     once per step of -Steps, in cycles until -Seconds have passed, with a check after each cycle; the probe steps
     (build\dcompprobe\dcompprobe.exe) run in the first cycle only (docs/dcomp-plan.md, D1's exit).
  5. Always (finally): deletes the IFEO value; our dwm.exe sees it, closes its port and exits (dwminit starts the genuine one),
     waits up to 60 s for the genuine C:\Windows\System32\dwm.exe, then deletes DisableSessionTermination unless
     -KeepSettings (only once the genuine one runs), and copies the logs to shared\takeover10\<Name>\
     (shared\takeover19041\<Name>\ on -Vm 19041). This also undoes
     a dwmswitch.cmd choice of OpenDWM (tools\win10\dwmswitch.ps1).
  The recovery channel is vmrun (VMware Tools runs in session 0 and does not need the compositor). If a run leaves
  the VM unusable, the user restores it.

  -Debug runs our dwm.exe under cdb, for failures the logs cannot explain. The binaries come from build-dbg
  (tools\win10\debuginfo.cmake: the same code with PDBs), cdb from the Windows Kits, and the subkey's Debugger is
  "C:\opendwm\dbg\cdb.exe ... C:\opendwm\dwm.exe" (cdb creates the debuggee itself). cdb writes C:\opendwm\logs\cdb.log: every exception with its stack, msvcrt's _amsg_exit (runtime errors
  such as a pure virtual call, which end the process with 255) and ExitProcess, with every thread's stack.

.EXAMPLE
  powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\vm_takeover.ps1' -Name t1 -Seconds 60"
.EXAMPLE
  powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\vm_takeover.ps1' -Name d1soak -Seconds 600 -Workload dcomp"
.EXAMPLE
  powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\vm_takeover.ps1' -Vm 19041 -Name g1 -Seconds 120 -Rounds 1"
#>
param(
    [ValidateSet('10240', '19041')][string]$Vm = '10240',
    [string]$Name = 't1',
    [int]$Seconds = 60,
    [int]$SettleSeconds = 15,
    [int]$ShotEvery = 0,
    [int]$Rounds = 0,
    [ValidateSet('win32', 'dcomp')][string]$Workload = 'win32',
    [string[]]$Steps = @('probe-commits', 'start-open', 'start-close', 'actioncenter-open', 'actioncenter-close',
                         'settings-open', 'settings-page', 'settings-close'),
    [switch]$KeepSettings,
    [switch]$ShotEachStep,
    [switch]$Debug,
    [string]$Debuggers = "${env:ProgramFiles(x86)}\Windows Kits\10\Debuggers\x64",
    [string]$BinDir = (Join-Path $PSScriptRoot '..\..\build\bin\Release')
)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
if ($Debug -and -not $PSBoundParameters.ContainsKey('BinDir')) { $BinDir = Join-Path $root 'build-dbg\bin\Release' }
. (Join-Path $PSScriptRoot '..\vm.ps1') $Vm
$suffix = @{ '10240' = '10'; '19041' = '19041' }[$Vm]
$BinDir = [IO.Path]::GetFullPath($BinDir)
$out = Join-Path $root "shared\takeover$suffix\$Name"
$scratch = Join-Path $env:TEMP 'opendwm_takeover'
New-Item -ItemType Directory -Force $out, $scratch | Out-Null
$ifeo = 'HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Image File Execution Options\dwm.exe'
$dwmKey = 'HKLM\Software\Microsoft\Windows\DWM'

# tools\vm.ps1's V, retried while VMware Tools briefly refuses the login (seen after DWM restarts).
function V([string[]]$a, [switch]$AllowFail) {
    for ($try = 0; ; $try++) {
        $r = Invoke-Vmrun $a -AllowFail
        if ($r.Code -eq 0) { return $r.Out }
        if ($try -lt 10 -and $r.Out -match 'empty passwords|Anonymous guest|VMware Tools are not running|not ready') { Start-Sleep 3; continue }
        if ($AllowFail) { return $r.Out }
        throw "vmrun $($a[0]): $($r.Out)"
    }
}
# One guest command line, elevated, through a .cmd (vmrun quotes every argument).
function G([string[]]$lines, [switch]$AllowFail) {
    $f = Join-Path $scratch 'step.cmd'
    [IO.File]::WriteAllText($f, "@echo off`r`n" + ($lines -join "`r`n") + "`r`nexit /b 0`r`n")
    V @('CopyFileFromHostToGuest', $vmx, $f, 'C:\opendwm\step.cmd') | Out-Null
    return V @('runProgramInGuest', $vmx, 'C:\opendwm\step.cmd') -AllowFail:$AllowFail
}
function Get([string]$guest, [string]$host_) { V @('CopyFileFromGuestToHost', $vmx, $guest, $host_) -AllowFail | Out-Null }
# A file the guest has in use cannot be replaced: the theme a DWM maps (ThemeFile), OpenDWM's binaries while
# dwmswitch.cmd runs it. Kept when it is identical; otherwise the run stops before it changes anything.
function Put([string]$src, [string]$guest) {
    $text = V @('CopyFileFromHostToGuest', $vmx, $src, $guest) -AllowFail
    if ($LASTEXITCODE -eq 0) { return }
    $copy = Join-Path $scratch 'inuse.bin'
    Remove-Item $copy -ErrorAction SilentlyContinue
    Get $guest $copy
    if ((Test-Path $copy) -and (Get-FileHash $copy).Hash -eq (Get-FileHash $src).Hash) { Write-Host "kept, in use and identical: $guest"; return }
    throw "vmrun CopyFileFromHostToGuest ${guest}: $text (in use and different; if dwmswitch.cmd runs OpenDWM, run 'C:\opendwm\dwmswitch.cmd system32' in the guest first)"
}
# Which dwm.exe runs (ours: C:\opendwm\dwm.exe; genuine: System32), into C:\opendwm\logs\status.txt.
$ps = "Get-Process dwm,cdb -ErrorAction SilentlyContinue | ForEach-Object { `$_.Name + ' ' + `$_.Id + ' ' + `$_.Path + ' ' + [int](`$_.WorkingSet64/1MB) + 'MB, handles ' + `$_.HandleCount + ', private ' + [int](`$_.PrivateMemorySize64/1KB) + ' KB, virtual ' + [int](`$_.VirtualMemorySize64/1MB) + ' MB' }"
function Check([string]$tag) {
    G @("echo [$tag %TIME%] >> C:\opendwm\logs\status.txt",
        "powershell -NoProfile -Command `"$ps`" >> C:\opendwm\logs\status.txt") -AllowFail | Out-Null
}
# Each screenshot twice: the host's captureScreen (it can show old frames, and on 19041 black ones) and <file>-gdi.png,
# taken in the user's session with GDI's CopyFromScreen, which reads what the session's DWM composed.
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
function Shot([string]$tag) {
    V @('captureScreen', $vmx, (Join-Path $out "$Name-$tag.png")) -AllowFail | Out-Null
    V @('runProgramInGuest', $vmx, '-interactive', 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe',
        '-WindowStyle', 'Hidden', '-ExecutionPolicy', 'Bypass', '-File', 'C:\opendwm\gdicap.ps1', '-Out', "C:\opendwm\logs\$tag-gdi.png") -AllowFail | Out-Null
    Get "C:\opendwm\logs\$tag-gdi.png" (Join-Path $out "$Name-$tag-gdi.png")
}

$files = 'dwm.exe', 'uDWM.dll', 'dwmcore.dll', 'dwmredir.dll', 'dwmapi.dll'
foreach ($f in $files) { if (-not (Test-Path (Join-Path $BinDir $f))) { throw "$f not in $BinDir (build the superbuild)" } }

V @('createDirectoryInGuest', $vmx, 'C:\opendwm') -AllowFail | Out-Null
foreach ($d in 'theme', 'logs', 'tape10') { V @('createDirectoryInGuest', $vmx, "C:\opendwm\$d") -AllowFail | Out-Null }
foreach ($f in $files) { Put (Join-Path $BinDir $f) "C:\opendwm\$f" }
foreach ($f in 'dwmswitch.cmd', 'dwmswitch.ps1') { Put (Join-Path $PSScriptRoot $f) "C:\opendwm\$f" }
V @('CopyFileFromHostToGuest', $vmx, $cap, 'C:\opendwm\gdicap.ps1') | Out-Null
foreach ($t in Get-ChildItem (Join-Path $BinDir 'theme') -File -Recurse) {
    $rel = $t.FullName.Substring((Join-Path $BinDir 'theme').Length + 1)
    if ($rel.Contains('\')) { V @('createDirectoryInGuest', $vmx, "C:\opendwm\theme\$(Split-Path $rel)") -AllowFail | Out-Null }
    Put $t.FullName "C:\opendwm\theme\$rel"
}
$debugger = 'C:\opendwm\dwm.exe'
if ($Debug) {
    # Our PDBs next to the binaries, cdb and its engine in C:\opendwm\dbg\, and the commands it runs at the start.
    foreach ($proj in 'dwm', 'udwm', 'dwmcore', 'dwmredir', 'dwmapi') {
        foreach ($pdb in Get-ChildItem (Join-Path $root "build-dbg\$proj\src\Release") -Filter *.pdb -ErrorAction SilentlyContinue) {
            V @('CopyFileFromHostToGuest', $vmx, $pdb.FullName, "C:\opendwm\$($pdb.Name)") | Out-Null
        }
    }
    V @('createDirectoryInGuest', $vmx, 'C:\opendwm\dbg') -AllowFail | Out-Null
    # A dead cdb's image can stay locked while dwminit still holds its process handle; the files never change, so an
    # earlier copy is as good.
    foreach ($f in 'cdb.exe', 'dbgeng.dll', 'dbghelp.dll', 'dbgmodel.dll', 'dbgcore.dll', 'symsrv.dll', 'srcsrv.dll') {
        V @('CopyFileFromHostToGuest', $vmx, (Join-Path $Debuggers $f), "C:\opendwm\dbg\$f") -AllowFail | Out-Null
    }
    $cmds = @(
        '.symopt+ 0x40',
        'sxe -c ".echo === FIRST CHANCE; r; kn 40; g" -c2 ".echo === SECOND CHANCE; r; kn 40; ~*kn 30; q" av',
        'sxe -c ".echo === FIRST CHANCE; r; kn 40; g" -c2 ".echo === SECOND CHANCE; r; kn 40; ~*kn 30; q" c0000409',
        'sxi eh',
        'sxi ld',
        'sxi ud',
        'x msvcrt!*amsg*',
        'bm msvcrt!*amsg_exit ".echo === _amsg_exit; r rcx; kn 40; ~*kn 30; g"',
        'bp ntdll!NtTerminateProcess ".echo === NtTerminateProcess; r rcx, rdx; kn 30; ~*kn 30; g"',
        'g')
    $cf = Join-Path $scratch 'cdb.txt'
    [IO.File]::WriteAllText($cf, ($cmds -join "`r`n") + "`r`n")
    V @('CopyFileFromHostToGuest', $vmx, $cf, 'C:\opendwm\dbg\cmds.txt') | Out-Null
    $debugger = 'C:\opendwm\dbg\cdb.exe -G -loga C:\opendwm\logs\cdb.log -y C:\opendwm -cf C:\opendwm\dbg\cmds.txt C:\opendwm\dwm.exe'
}
V @('CopyFileFromHostToGuest', $vmx, (Join-Path $PSScriptRoot 'tape10\workload.ps1'), 'C:\opendwm\tape10\workload.ps1') | Out-Null
if ($Workload -eq 'dcomp') {
    V @('CopyFileFromHostToGuest', $vmx, (Join-Path $PSScriptRoot 'tape10\workload_dcomp.ps1'), 'C:\opendwm\tape10\workload_dcomp.ps1') | Out-Null
    $probeExe = Join-Path $root 'build\dcompprobe\dcompprobe.exe'     # tools\win10\dcompprobe\dcompprobe.cpp has the build line
    if ($Steps -match '^probe') {
        if (-not (Test-Path $probeExe)) { throw "$probeExe missing: build tools\win10\dcompprobe\dcompprobe.cpp" }
        V @('CopyFileFromHostToGuest', $vmx, $probeExe, 'C:\opendwm\tape10\dcompprobe.exe') | Out-Null
    }
}

$t0 = Get-Date
try {
    Write-Host 'install: LogDir, DisableSessionTermination, IFEO; end the genuine dwm.exe'
    G @('del /q C:\opendwm\logs\*.* 2>nul', 'mkdir C:\opendwm\tapes 2>nul',
        'icacls C:\opendwm /grant *S-1-1-0:(OI)(CI)RX >nul',
        'icacls C:\opendwm\logs /grant *S-1-1-0:(OI)(CI)M >nul',
        'icacls C:\opendwm\tapes /grant *S-1-1-0:(OI)(CI)M >nul',
        'reg add HKLM\SOFTWARE\OpenDWM /v LogDir /t REG_SZ /d C:\opendwm\logs /f >nul',
        "reg add `"$dwmKey`" /v DisableSessionTermination /t REG_DWORD /d 1 /f >nul",
        "reg delete `"$ifeo`" /v Debugger /f >nul 2>nul",
        "reg add `"$ifeo`" /v UseFilter /t REG_DWORD /d 1 /f >nul",
        "reg add `"$ifeo\OpenDWM`" /v FilterFullPath /t REG_SZ /d C:\Windows\System32\dwm.exe /f >nul",
        "reg add `"$ifeo\OpenDWM`" /v Debugger /t REG_SZ /d `"$debugger`" /f >nul",
        'taskkill /f /im dwm.exe >nul') | Out-Null
    Start-Sleep $SettleSeconds
    Check 'settled'
    Shot '0settled'
    if ($Rounds -gt 0) {
        Write-Host "workload, $Rounds rounds"
        V @('runProgramInGuest', $vmx, '-noWait', '-activeWindow', '-interactive', 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe',
            '-ExecutionPolicy', 'Bypass', '-File', 'C:\opendwm\tape10\workload.ps1', '-Rounds', "$Rounds") -AllowFail | Out-Null
    }
    $i = 0
    while ($Workload -eq 'dcomp' -and ((Get-Date) - $t0).TotalSeconds -lt $Seconds) {
        foreach ($s in $Steps) {
            if ($i -gt 0 -and $s -like 'probe*') { continue }
            V @('runProgramInGuest', $vmx, '-interactive', 'C:\Windows\System32\WindowsPowerShell\v1.0\powershell.exe',
                '-WindowStyle', 'Hidden', '-ExecutionPolicy', 'Bypass', '-File', 'C:\opendwm\tape10\workload_dcomp.ps1', '-Step', $s) -AllowFail | Out-Null
            if ($ShotEachStep) { Shot ('2c{0:D2}-{1}' -f $i, $s) }
        }
        $i++
        Check "cycle$i"
        if ($ShotEvery -gt 0) { Shot ('2c{0:D3}' -f $i) }
    }
    while ($Workload -ne 'dcomp' -and ((Get-Date) - $t0).TotalSeconds -lt $Seconds) {
        $step = if ($ShotEvery -gt 0) { $ShotEvery } else { $Seconds }
        Start-Sleep ([Math]::Max(1, [Math]::Min($step, $Seconds - ((Get-Date) - $t0).TotalSeconds)))
        if ($ShotEvery -gt 0) { $i++; Shot ('2t{0:D3}' -f $i); Check "t$i" }
    }
    Check 'end'
    Shot '3end'
}
finally {
    # Our dwm.exe watches the value and ends itself when it is gone, its port closed first; killing it would leave the
    # port in the genuine DWM's way (docs/win10-plan.md section 6, 2026-11-21). Under -Debug, cdb ends with it. The
    # kills below are the fallback.
    Write-Host 'revert: remove IFEO (our dwm.exe ends itself), the genuine DWM comes back'
    G @("reg delete `"$ifeo\OpenDWM`" /f >nul 2>nul", "reg delete `"$ifeo`" /v UseFilter /f >nul 2>nul",
        "reg delete `"$ifeo`" /v Debugger /f >nul 2>nul") -AllowFail | Out-Null
    # DisableSessionTermination stays until the genuine DWM runs: removing it while dwminit is still counting our
    # rapid exits made it give up once (run t3dbg: no DWM at all, black screen; recovered from the snapshot).
    $genuine = $false
    $probe = "if (Get-Process dwm -ErrorAction SilentlyContinue | Where-Object { `$_.Path -like '*\System32\dwm.exe' }) { 'GENUINE' } else { 'NONE' }"
    for ($try = 0; $try -lt 12 -and -not $genuine; $try++) {
        Start-Sleep 5
        G @("powershell -NoProfile -Command `"$probe`" > C:\opendwm\logs\genuine.txt") -AllowFail | Out-Null
        Get 'C:\opendwm\logs\genuine.txt' (Join-Path $scratch 'genuine.txt')
        $genuine = (Get-Content (Join-Path $scratch 'genuine.txt') -ErrorAction SilentlyContinue) -match 'GENUINE'
        if (-not $genuine -and $try -eq 5) { G @('taskkill /f /im cdb.exe >nul 2>nul', 'taskkill /f /im dwm.exe >nul 2>nul') -AllowFail | Out-Null }
    }
    $lines = @()
    if ($genuine -and -not $KeepSettings) { $lines += "reg delete `"$dwmKey`" /v DisableSessionTermination /f >nul 2>nul" }
    # The DWM that came back, thread by thread (state and wait reason need no handle to the process): a genuine DWM
    # stuck at startup after a takeover has a single thread (runs t6dbg, t10).
    $threads = "Get-Process dwm -ErrorAction SilentlyContinue | ForEach-Object { `$p = `$_; `$_.Threads | ForEach-Object { 'thread ' + `$p.Id + '.' + `$_.Id + ' ' + `$_.ThreadState + ' ' + `$_.WaitReason + ' start 0x' + ('{0:X}' -f [int64]`$_.StartAddress) } }"
    $lines += @('echo [reverted %TIME%] >> C:\opendwm\logs\status.txt',
                "powershell -NoProfile -Command `"$ps`" >> C:\opendwm\logs\status.txt",
                "powershell -NoProfile -Command `"$threads`" >> C:\opendwm\logs\status.txt",
                "reg query `"$ifeo`" /s >> C:\opendwm\logs\status.txt 2>&1")
    G $lines -AllowFail | Out-Null
    if (-not $genuine) {
        Write-Warning 'The genuine DWM did not come back within 60 s: check the VM (C:\opendwm\dwmswitch.cmd system32 from the host).'
    }
    Shot '4reverted'
    foreach ($f in 'status.txt', 'dwm.log', 'udwm.log', 'dwmcore.log', 'cdb.log') { Get "C:\opendwm\logs\$f" (Join-Path $out $f) }
    Get 'C:\opendwm\tapes\workload.log' (Join-Path $out 'workload.log')
    Get 'C:\opendwm\tapes\probe.log' (Join-Path $out 'probe.log')
}
Get-Content (Join-Path $out 'status.txt') -ErrorAction SilentlyContinue | Write-Host
Write-Host ("takeover run {0}: {1:N0} s; output in {2}" -f $Name, ((Get-Date) - $t0).TotalSeconds, $out)
