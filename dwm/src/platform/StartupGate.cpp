// PORT10: see StartupGate.h.

#include <windows.h>

#include "platform/StartupGate.h"
#include "platform/Platform.h"

namespace
{
// 10240's dwm.exe waits without a limit. A bring-up that hung here would hold winlogon too, so this one gives up after a
// while and enters the loop as Windows 7's does.
const DWORD c_msMaxWait = 10000;

// Manual reset. Created before WinMain, so it exists before the port thread can finish a ProcessModeChange.
HANDLE s_hDecided = CreateEventW(nullptr, TRUE, FALSE, nullptr);
}

void StartupGate::ModeDecided()
{
    if (s_hDecided)
        SetEvent(s_hDecided);
}

void StartupGate::WaitForFirstModeDecision()
{
    if (Platform::IsWin7() || !s_hDecided)
        return;
    WaitForSingleObject(s_hDecided, c_msMaxWait);
}

void StartupGate::ResetForTests()
{
    if (s_hDecided)
        ResetEvent(s_hDecided);
}
