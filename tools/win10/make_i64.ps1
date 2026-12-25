<#
.SYNOPSIS
  Creates <binary>.i64 next to every binary in shared/dll/win10_10240/<module>/, with its public PDB applied,
  matching the Win7 folders in shared/dll/<module>/.

.DESCRIPTION
  Each database is built headless (idat64 -A) in a scratch folder and moved into place only after
  tools/win10/ida_make_i64.py confirms the PDB names were applied. That way a half-built or symbol-less .i64 never
  lands in shared/. Existing .i64 files are skipped unless -Force (they are rebuilt from scratch, never opened in
  place, per the project rule).

  Symbols: _NT_SYMBOL_PATH = SRV*C:\symbols*https://msdl.microsoft.com/download/symbols (same cache as the Win7
  work). symchk pre-fetches each PDB so IDA does not have to.

  Kernel images (win32k*.sys, dxgkrnl.sys) take a long time; -Jobs runs several databases at once.
#>
param(
    [string]$Root = (Join-Path $PSScriptRoot '..\..\shared\dll\win10_10240'),
    [string]$Ida = 'C:\Program Files\IDA Professional 9.0\idat64.exe',
    [string]$SymbolCache = 'C:\symbols',
    [string]$Scratch = (Join-Path $env:TEMP 'opendwm_i64'),
    [int]$Jobs = [Math]::Max(1, [Environment]::ProcessorCount / 4),
    [string[]]$Only,
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
$Root = [IO.Path]::GetFullPath($Root)
$script = (Resolve-Path (Join-Path $PSScriptRoot 'ida_make_i64.py')).Path
$symchk = "${env:ProgramFiles(x86)}\Windows Kits\10\Debuggers\x64\symchk.exe"
$symPath = "SRV*$SymbolCache*https://msdl.microsoft.com/download/symbols"
New-Item -ItemType Directory -Force $Scratch | Out-Null

$bins = Get-ChildItem $Root -Recurse -File -Include *.dll,*.exe,*.sys |
        Where-Object { -not $Only -or $Only -contains $_.Directory.Name } |
        Where-Object { $Force -or -not (Test-Path "$($_.FullName).i64") } |
        Sort-Object Length   # small first: early feedback, kernel images last

if (-not $bins) { Write-Host 'Nothing to do.'; return }

# 1. Pre-fetch PDBs (cheap, and makes IDA's PDB step deterministic).
if (Test-Path $symchk) {
    foreach ($b in $bins) {
        & $symchk /q /s $symPath $b.FullName | Out-Null
        if ($LASTEXITCODE -ne 0) { Write-Warning "symchk: no PDB for $($b.Name)" }
    }
}

# 2. Build databases, $Jobs at a time.
$env:_NT_SYMBOL_PATH = $symPath
$running = @()
$results = @()
function Complete-Job($j) {
    $j.Proc.WaitForExit()
    $rep = if (Test-Path $j.Report) { Get-Content $j.Report -Raw | ConvertFrom-Json } else { $null }
    $ok = $j.Proc.ExitCode -eq 0 -and $rep -and $rep.pdb -and (Test-Path $j.Db)
    if ($ok) {
        Move-Item -Force $j.Db "$($j.Bin.FullName).i64"
        Write-Host ("ok    {0,-22} {1,6} functions, {2,6} named" -f $j.Bin.Name, $rep.functions, $rep.named)
    } else {
        Write-Warning ("FAIL  {0} (exit {1}, report {2}); log: {3}" -f $j.Bin.Name, $j.Proc.ExitCode,
                       ($(if ($rep) { $rep | ConvertTo-Json -Compress } else { 'none' })), $j.Log)
    }
    return [pscustomobject]@{ Name = $j.Bin.Name; Ok = $ok; Report = $rep }
}

foreach ($b in $bins) {
    while ($running.Count -ge $Jobs) {
        $done = @($running | Where-Object { $_.Proc.HasExited })
        if (-not $done) { Start-Sleep -Seconds 5; continue }
        foreach ($d in $done) { $results += Complete-Job $d }
        # Remove exactly the jobs just completed. Re-testing HasExited here would also drop a job that exited after
        # $done was taken, without ever completing it (its .i64 would be left behind in the scratch folder).
        $running = @($running | Where-Object { $done -notcontains $_ })
    }
    $work = Join-Path $Scratch $b.Directory.Name
    New-Item -ItemType Directory -Force $work | Out-Null
    $db = Join-Path $work "$($b.Name).i64"
    $log = Join-Path $work "$($b.Name).log"
    $rep = Join-Path $work "$($b.Name).json"
    Remove-Item -Force -ErrorAction SilentlyContinue $db, $log, $rep
    $env:OPENDWM_I64_REPORT = $rep
    # -c new database, -o its path, -A autonomous, -S script, -L log. The binary is read in place (read-only).
    $argList = @('-A', '-c', "-o`"$db`"", "-L`"$log`"", "-S`"$script`"", "`"$($b.FullName)`"")
    $p = Start-Process -FilePath $Ida -ArgumentList $argList -PassThru -WindowStyle Hidden
    Write-Host "start $($b.Name)"
    $running += [pscustomobject]@{ Proc = $p; Bin = $b; Db = $db; Log = $log; Report = $rep }
}
foreach ($j in $running) { $results += Complete-Job $j }

$bad = $results | Where-Object { -not $_.Ok }
if ($bad) { throw "Failed: $($bad.Name -join ', ')" }
