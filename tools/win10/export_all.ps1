<#
.SYNOPSIS
  Runs tools/win10/ida_export.py (the projects' exporter plus long-name handling) over every
  shared/dll/win10_10240/<module>/<binary>.i64, writing <module>/export/ next to it like the Win7 folders.

.DESCRIPTION
  Each .i64 is copied to a scratch folder first: opening a database rewrites it, and the shared copies must
  stay pristine. A module whose export/functions.json already exists is skipped unless -Force.
  Modules the port's open questions depend on are exported first (see $priority).
#>
param(
    [string]$Root = (Join-Path $PSScriptRoot '..\..\shared\dll\win10_10240'),
    [string]$Ida = 'C:\Program Files\IDA Professional 9.0\idat64.exe',
    [string]$Scratch = (Join-Path $env:TEMP 'opendwm_export'),
    [int]$Jobs = 6,
    [string[]]$Only,
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
$Root = [IO.Path]::GetFullPath($Root)
$exporter = (Resolve-Path (Join-Path $PSScriptRoot 'ida_export.py')).Path
New-Item -ItemType Directory -Force $Scratch | Out-Null

$priority = 'dwm','udwm','dwmredir','dwmcore','dwmapi','user32','gdi32','win32kbase','win32kfull','win32k',
            'dxgkrnl','uxtheme','winlogon','dcomp'
$dbs = Get-ChildItem $Root -Recurse -Filter *.i64 |
       Where-Object { -not $Only -or $Only -contains $_.Directory.Name } |
       Where-Object { $Force -or -not (Test-Path (Join-Path $_.Directory.FullName 'export\functions.json')) } |
       Sort-Object @{ Expression = { $i = [array]::IndexOf($priority, $_.Directory.Name); if ($i -lt 0) { 999 } else { $i } } }, Length
if (-not $dbs) { Write-Host 'Nothing to do.'; return }

$running = @()
$failed = @()
function Complete-Job($j) {
    $j.Proc.WaitForExit()
    $ok = $j.Proc.ExitCode -eq 0 -and (Test-Path (Join-Path $j.Out 'functions.json'))
    if ($ok) {
        $n = (Get-ChildItem (Join-Path $j.Out 'classes') -File).Count
        Write-Host ("ok    {0,-12} {1,5} class files  ({2:N0}s)" -f $j.Module, $n, ((Get-Date) - $j.Start).TotalSeconds)
        Remove-Item -Force -ErrorAction SilentlyContinue $j.Db, "$($j.Db).id0", "$($j.Db).id1", "$($j.Db).id2", "$($j.Db).nam", "$($j.Db).til"
    } else {
        Write-Warning "FAIL  $($j.Module) (exit $($j.Proc.ExitCode)); log: $($j.Log)"
    }
    return $ok
}

foreach ($d in $dbs) {
    while ($running.Count -ge $Jobs) {
        $done = @($running | Where-Object { $_.Proc.HasExited })
        if (-not $done) { Start-Sleep -Seconds 5; continue }
        foreach ($j in $done) { if (-not (Complete-Job $j)) { $failed += $j.Module } }
        $running = @($running | Where-Object { $done -notcontains $_ })
    }
    $module = $d.Directory.Name
    $work = Join-Path $Scratch $module
    New-Item -ItemType Directory -Force $work | Out-Null
    $db = Join-Path $work $d.Name
    Copy-Item -Force $d.FullName $db
    $out = Join-Path $d.Directory.FullName 'export'
    $log = Join-Path $work 'export.log'
    $env:UDWM_EXPORT = $out
    $p = Start-Process -FilePath $Ida -ArgumentList @('-A', "-L`"$log`"", "-S`"$exporter`"", "`"$db`"") -PassThru -WindowStyle Hidden
    Write-Host "start $module"
    $running += [pscustomobject]@{ Proc = $p; Module = $module; Db = $db; Out = $out; Log = $log; Start = Get-Date }
}
foreach ($j in $running) { if (-not (Complete-Job $j)) { $failed += $j.Module } }
if ($failed) { throw "Failed: $($failed -join ', ')" }
