<#
.SYNOPSIS
  Copies the Phase 0 binaries (docs/win10-plan.md) out of the Windows 10 10240 VM into shared/dll/win10_10240/.

.DESCRIPTION
  Uses VMware Workstation's vmrun (guest operations need VMware Tools running in the guest and a guest login).
  Each binary lands in shared/dll/win10_10240/<module>/<file>, mirroring the Win7 layout in shared/dll/<module>/.
  Existing files are left alone unless -Force. Missing optional files (gdi32full, win32u) are reported, not fatal.
  Writes VERSIONS.txt (file version + SHA-256 of every binary) at the end.

  The VM and its guest account: .config\10240.conf (.config\example.conf).

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File tools\win10\fetch_10240.ps1
#>
param(
    [string]$OutDir = (Join-Path $PSScriptRoot '..\..\shared\dll\win10_10240'),
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot '..\vm.ps1') 10240
$OutDir = [IO.Path]::GetFullPath($OutDir)

# module folder -> guest path. Optional entries may not exist on 10240.
$sys = 'C:\Windows\System32'
$files = [ordered]@{
    'user32'     = "$sys\user32.dll"
    'gdi32'      = "$sys\gdi32.dll"
    'gdi32full'  = "$sys\gdi32full.dll"     # optional (split out after 10240?)
    'win32u'     = "$sys\win32u.dll"        # optional (introduced after 10240?)
    'kernel32'   = "$sys\kernel32.dll"
    'kernelbase' = "$sys\KernelBase.dll"
    'ntdll'      = "$sys\ntdll.dll"
    'advapi32'   = "$sys\advapi32.dll"
    'uxtheme'    = "$sys\uxtheme.dll"
    'dwmapi'     = "$sys\dwmapi.dll"
    'dwm'        = "$sys\dwm.exe"
    'dwmghost'   = "$sys\dwmghost.dll"      # hung windows' ghosts and their dialog's protocol
    'udwm'       = "$sys\uDWM.dll"
    'dwmcore'    = "$sys\dwmcore.dll"
    'dwmredir'   = "$sys\dwmredir.dll"
    'dcomp'      = "$sys\dcomp.dll"
    'coremessaging' = "$sys\CoreMessaging.dll"  # the applications' notifications (docs/dcomp-plan.md D3)
    'd3d9'       = "$sys\d3d9.dll"
    'd3d10_1'    = "$sys\d3d10_1.dll"
    'd3d10_1core' = "$sys\d3d10_1core.dll"  # the D3D10.1 device (docs/dcomp-plan.md, Qd1)
    'd3d11'      = "$sys\d3d11.dll"
    'dxgi'       = "$sys\dxgi.dll"
    'setupapi'   = "$sys\setupapi.dll"      # dwmcore's remote display adapter (docs/rdp-plan.md step 6)
    'msvcrt'     = "$sys\msvcrt.dll"
    'shlwapi'    = "$sys\shlwapi.dll"
    'winsta'     = "$sys\winsta.dll"
    'oleaut32'   = "$sys\oleaut32.dll"
    # The rest of what the five modules import (Phase 2 import audit, tools/win10/audit_imports.py)
    'imm32'      = "$sys\imm32.dll"
    'shell32'    = "$sys\shell32.dll"
    'ole32'      = "$sys\ole32.dll"
    'oleacc'     = "$sys\oleacc.dll"
    'avrt'       = "$sys\avrt.dll"
    'slc'        = "$sys\slc.dll"
    'windowscodecs' = "$sys\WindowsCodecs.dll"
    'combase'    = "$sys\combase.dll"
    'winlogon'   = "$sys\winlogon.exe"
    'dwminit'    = "$sys\dwminit.dll"       # behind ext-ms-win-composition-init: winlogon's DWM launch/restart
    'apisetschema' = "$sys\apisetschema.dll" # API set -> host DLL map
    'win32k'     = "$sys\win32k.sys"
    'win32kbase' = "$sys\win32kbase.sys"
    'win32kfull' = "$sys\win32kfull.sys"
    'dxgkrnl'    = "$sys\drivers\dxgkrnl.sys"
    'magnification' = "$sys\Magnification.dll"  # the magnifier API (docs/magnifier-plan.md)
    'magnify'    = "$sys\Magnify.exe"
    'rdsdwmdr'   = "$sys\rdsdwmdr.dll"      # dwmcore's indirect (Remote Desktop) output (docs/rdp-plan.md)
    'explorer'   = 'C:\Windows\explorer.exe' # the stock shell's dwmapi calls (docs/flip3d-policy-10240.md)
    'aero_msstyles' = 'C:\Windows\Resources\Themes\aero\aero.msstyles'
}
$optional = @('gdi32full', 'win32u')

# comctl32 v6 lives in WinSxS under a versioned folder name: find it.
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
    if ((Test-Path $dest) -and -not $Force) { Write-Host "skip  $mod (exists)"; continue }
    New-Item -ItemType Directory -Force $dir | Out-Null
    $r = Invoke-Vmrun @('copyFileFromGuestToHost', $Vmx, $guest, $dest) -AllowFail
    if ($r.Code -eq 0) { Write-Host "ok    $mod  <- $guest" }
    elseif ($optional -contains $mod) {
        Write-Host "none  $mod (optional, not on this build)"
        if (-not (Get-ChildItem $dir -ErrorAction SilentlyContinue)) { Remove-Item $dir }
    }
    else { Write-Warning "FAIL  $mod <- $guest : $($r.Out)"; $failed += $mod }
}

# Versions + hashes, so every fact in the docs can name the exact build it came from.
$lines = foreach ($f in Get-ChildItem $OutDir -Recurse -File -Include *.dll,*.exe,*.sys,*.msstyles | Sort-Object FullName) {
    $v = $f.VersionInfo
    $ver = '{0}.{1}.{2}.{3}' -f $v.FileMajorPart, $v.FileMinorPart, $v.FileBuildPart, $v.FilePrivatePart
    $hash = (Get-FileHash $f.FullName -Algorithm SHA256).Hash
    '{0,-40} {1,-20} {2,10}  {3}' -f ($f.FullName.Substring($OutDir.Length + 1)), $ver, $f.Length, $hash
}
$lines | Set-Content -Encoding utf8 (Join-Path $OutDir 'VERSIONS.txt')
$lines | ForEach-Object { Write-Host $_ }
if ($failed) { throw "Failed to copy: $($failed -join ', ')" }
