<#
.SYNOPSIS
  Copies the Windows 7 system DLLs that the five modules import out of the Windows 7 VM into shared/dll/<module>/.

.DESCRIPTION
  The Phase 2 import audit (tools/win10/audit_imports.py, docs/win10-plan.md) resolves every import of a portable
  binary against both Windows 7 and 10240. The 10240 side is shared/dll/win10_10240/ (fetch_10240.ps1); this fills the
  Windows 7 side, next to the original DWM modules in shared/dll/. A folder that already exists (user32, uxtheme and
  dwmapi, which are the reference binaries of their projects) is left alone unless -Force.
  Writes shared/dll/VERSIONS_win7.txt (file version + SHA-256 of every binary this script manages).

  The VM and its guest account: .config\win7.conf (.config\example.conf).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\win10\fetch_win7.ps1
#>
param(
    [string]$OutDir = (Join-Path $PSScriptRoot '..\..\shared\dll'),
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\vm.ps1') win7
$OutDir = [IO.Path]::GetFullPath($OutDir)

$sys = 'C:\Windows\System32'
$files = [ordered]@{
    'kernel32'      = "$sys\kernel32.dll"
    'kernelbase'    = "$sys\KernelBase.dll"
    'ntdll'         = "$sys\ntdll.dll"
    'advapi32'      = "$sys\advapi32.dll"
    'gdi32'         = "$sys\gdi32.dll"
    'user32'        = "$sys\user32.dll"
    'uxtheme'       = "$sys\uxtheme.dll"
    'dwmapi'        = "$sys\dwmapi.dll"
    'imm32'         = "$sys\imm32.dll"
    'msvcrt'        = "$sys\msvcrt.dll"
    'shell32'       = "$sys\shell32.dll"
    'ole32'         = "$sys\ole32.dll"
    'oleaut32'      = "$sys\oleaut32.dll"
    'oleacc'        = "$sys\oleacc.dll"
    'shlwapi'       = "$sys\shlwapi.dll"
    'winsta'        = "$sys\winsta.dll"
    'avrt'          = "$sys\avrt.dll"
    'slc'           = "$sys\slc.dll"
    'windowscodecs' = "$sys\WindowsCodecs.dll"
    'd3d9'          = "$sys\d3d9.dll"
    'd3d10_1'       = "$sys\d3d10_1.dll"
    'd3d11'         = "$sys\d3d11.dll"
    'dxgi'          = "$sys\dxgi.dll"
    'setupapi'      = "$sys\setupapi.dll"      # dwmcore's remote display adapter (docs/rdp-plan.md step 6)
    'apisetschema'  = "$sys\apisetschema.dll"
    'magnification' = "$sys\Magnification.dll"     # the magnifier API (docs/magnifier-plan.md)
    'magnify'       = "$sys\Magnify.exe"
}

$sxs = Invoke-Vmrun @('listDirectoryInGuest', $Vmx, 'C:\Windows\WinSxS') -AllowFail
if ($sxs.Code -ne 0) { throw "vmrun listDirectoryInGuest failed (credentials? tools?): $($sxs.Out)" }
$cc = $sxs.Out -split "`n" | ForEach-Object { $_.Trim() } |
      Where-Object { $_ -match '^amd64_microsoft\.windows\.common-controls_6595b64144ccf1df_6\.0\.' } |
      Sort-Object | Select-Object -Last 1
if ($cc) { $files['comctl32_v6'] = "C:\Windows\WinSxS\$cc\comctl32.dll" } else { Write-Warning 'comctl32 v6 not found in WinSxS' }

$failed = @()
foreach ($mod in $files.Keys) {
    $guest = $files[$mod]
    $dir = Join-Path $OutDir $mod
    $dest = Join-Path $dir (Split-Path $guest -Leaf)
    if ((Test-Path $dir) -and -not $Force) { Write-Host "skip  $mod (folder exists)"; continue }
    New-Item -ItemType Directory -Force $dir | Out-Null
    $r = Invoke-Vmrun @('copyFileFromGuestToHost', $Vmx, $guest, $dest) -AllowFail
    if ($r.Code -eq 0) { Write-Host "ok    $mod  <- $guest" }
    else { Write-Warning "FAIL  $mod <- $guest : $($r.Out)"; $failed += $mod }
}

$lines = foreach ($mod in $files.Keys) {
    $f = Get-Item (Join-Path (Join-Path $OutDir $mod) (Split-Path $files[$mod] -Leaf)) -ErrorAction SilentlyContinue
    if (-not $f) { continue }
    $v = $f.VersionInfo
    $ver = '{0}.{1}.{2}.{3}' -f $v.FileMajorPart, $v.FileMinorPart, $v.FileBuildPart, $v.FilePrivatePart
    $hash = (Get-FileHash $f.FullName -Algorithm SHA256).Hash
    '{0,-40} {1,-20} {2,10}  {3}' -f ($f.FullName.Substring($OutDir.Length + 1)), $ver, $f.Length, $hash
}
$lines | Set-Content -Encoding utf8 (Join-Path $OutDir 'VERSIONS_win7.txt')
$lines | ForEach-Object { Write-Host $_ }
if ($failed) { throw "Failed to copy: $($failed -join ', ')" }
