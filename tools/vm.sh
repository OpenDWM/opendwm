# Host side helpers, sourced: g runs one guest command line elevated through C:\dwm_test\step.cmd, put and get copy files. vmrun quotes each argument, so every guest command goes through a one-line .cmd.
# The VM is the one of .config/<name>.conf (.config/example.conf): win7, unless the caller sets VM. tools/vm.ps1 is the same for PowerShell.
export MSYS2_ARG_CONV_EXCL="*"
V='C:\Program Files (x86)\VMware\VMware Workstation\vmrun.exe'
CONF="$(dirname "${BASH_SOURCE[0]}")/../.config/${VM:-win7}.conf"
[ -f "$CONF" ] || { echo "$CONF not found: copy .config/example.conf to it and fill it in" >&2; exit 2; }
conf() { sed -n -e '1s/^\xEF\xBB\xBF//' -e 's/[[:space:]]*$//' -e "s/^[[:space:]]*$1[[:space:]]*=[[:space:]]*//p" "$CONF" | tail -1; }
X=$(conf vmx); GUEST_USER=$(conf user); GUEST_PASSWORD=$(conf password)
[ -n "$X" ] && [ -n "$GUEST_USER" ] || { echo "$CONF sets no vmx or no user" >&2; exit 2; }
A=(-T ws -gu "$GUEST_USER" -gp "$GUEST_PASSWORD")
STEP="${TEMP:-/tmp}/step.cmd"
g() { printf '@echo off\r\n%s\r\n' "$1" > "$STEP"; "$V" "${A[@]}" CopyFileFromHostToGuest "$X" "$(cygpath -w "$STEP")" 'C:\dwm_test\step.cmd'; "$V" "${A[@]}" runProgramInGuest "$X" 'C:\dwm_test\step.cmd'; }
put() { "$V" "${A[@]}" CopyFileFromHostToGuest "$X" "$(cygpath -w "$1")" "$2"; }
get() { "$V" "${A[@]}" CopyFileFromGuestToHost "$X" "$1" "$(cygpath -w "$2")"; }
procs() { "$V" "${A[@]}" listProcessesInGuest "$X"; }
shot() { "$V" "${A[@]}" captureScreen "$X" "$(cygpath -w "$1")"; }
running() { local on=$("$V" list) name=${X##*[\\/]}; [[ ${on,,} == *"${name,,}"* ]]; }   # whether the VM is powered on (no grep -iF: Git Bash's crashes)
