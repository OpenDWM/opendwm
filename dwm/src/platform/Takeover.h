#pragma once

// PORT10: takeover (docs/win10-plan.md, Phase 4): the portable dwm.exe on 10240, started by dwminit with the DWM-n token
// through a filtered IFEO Debugger value on System32's dwm.exe (tools/win10/dwmswitch.ps1), registered as the session's
// DWM. Everything here is for the 10240 backend only; Windows 7 and hosted mode never take these paths.

#include <windows.h>

namespace Takeover
{
// The portable binary on the 10240 backend, not hosted: the session's DWM.
bool IsTakeover();

// The session port's object name and security on 10240, as 10240's own DWM creates it (dwmredir
// CSessionPort::InitializePort, 10240 0x18000CC84): [\Sessions\<id>]\Windows\DwmApiPort, which 10240's dwmapi and
// dwminit connect to by name, with D:(A;;0x001F0001;;;SY)(A;;0x00020001;;;WD)(A;;0x00000001;;;AC). The DWM runs as
// DWM-n, so the default DACL would shut every user process out. *ppsd is freed with LocalFree.
HRESULT GetApiPortName(DWORD dwSessionId, WCHAR *pszName, DWORD cchName);
HRESULT CreateApiPortSecurity(PSECURITY_DESCRIPTOR *ppsd);

// The process that started hProcess (its InheritedFromUniqueProcessId), 0 if unknown.
DWORD ParentOf(HANDLE hProcess);

// Waits for every other dwm.exe of this session to end, at most 20 s in all, before this one creates the session
// port. A killed DWM keeps [\Sessions\<id>]\Windows\DwmApiPort until its handles are closed, after win32k has asked
// for the next DWM: the next one then failed with STATUS_OBJECT_NAME_COLLISION and dwminit started no other
// (docs/win10-plan.md section 6, 2026-11-21; the IFEO launcher's wait until 2026-12-12).
void WaitForPreviousDwm();

// winlogon, where dwminit runs: the process that started this one, or, when a debugger started it (vm_takeover.ps1
// -Debug: cdb is the IFEO Debugger), the debugger's parent. 0 if unknown.
DWORD Winlogon();

// Has pfn(pv, FALSE) run once, on a thread-pool thread, when a change to dwm.exe's Image File Execution Options leaves
// no Debugger value there (its own or a filter subkey's) that names this executable: OpenDWM is no longer the chosen
// DWM (dwmswitch system32, vm_takeover.ps1's revert, the value deleted by hand). Fails if the key cannot be opened or
// watched.
HRESULT WatchChoice(WAITORTIMERCALLBACK pfn, void *pv);
}
