# Host side helpers of the scripts that drive a VM, dot-sourced: . tools\vm.ps1 <name>. Reads .config\<name>.conf
# (.config\example.conf) and defines $vmx, Invoke-Vmrun and V. tools/vm.sh is the same for bash.
param([string]$ConfigName)

$vmrun = "${env:ProgramFiles(x86)}\VMware\VMware Workstation\vmrun.exe"
if (-not (Test-Path $vmrun)) { throw "vmrun not found at $vmrun" }
$vmConfigFile = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot "..\.config\$ConfigName.conf"))
if (-not (Test-Path $vmConfigFile)) { throw "$vmConfigFile not found: copy .config\example.conf to it and fill it in" }
$vmConfig = @{}
foreach ($line in Get-Content -Encoding UTF8 $vmConfigFile) {
    if ($line -match '^\s*(\w+)\s*=\s*(.*?)\s*$') { $vmConfig[$Matches[1]] = $Matches[2] }
}
foreach ($key in 'vmx', 'user') { if (-not $vmConfig[$key]) { throw "$vmConfigFile sets no $key" } }
$vmx = $vmConfig['vmx']
# Windows PowerShell drops empty-string arguments to native programs: a blank password goes as a literal "".
$vmLogin = '-T', 'ws', '-gu', $vmConfig['user'], '-gp', $(if ($vmConfig['password']) { $vmConfig['password'] } else { '""' })

# vmrun with the guest login. Returns the exit code and the output; throws on a failure unless -AllowFail.
function Invoke-Vmrun([string[]]$VmArgs, [switch]$AllowFail) {
    $out = & $vmrun @vmLogin @VmArgs 2>&1
    $r = @{ Code = $LASTEXITCODE; Out = ($out -join "`n") }
    if ($r.Code -ne 0 -and -not $AllowFail) { throw "vmrun $($VmArgs[0]): $($r.Out)" }
    return $r
}
# The same, returning the output only.
function V([string[]]$a, [switch]$AllowFail) { return (Invoke-Vmrun $a -AllowFail:$AllowFail).Out }
