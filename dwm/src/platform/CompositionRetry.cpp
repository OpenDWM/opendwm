// PORT10: see CompositionRetry.h.

#include <windows.h>

#include "platform/CompositionRetry.h"
#include "CDwmAppHost.h"
#include "platform/Hosted.h"
#include "platform/Platform.h"

namespace
{
const DWORD c_rgmsDelays[] = {500, 1000, 2000, 4000, 8000, 16000};

volatile LONG s_cAttempts;      // attempts scheduled since the last display change
PTP_TIMER s_pTimer;
INIT_ONCE s_initTimer = INIT_ONCE_STATIC_INIT;

VOID CALLBACK OnTimer(PTP_CALLBACK_INSTANCE, PVOID, PTP_TIMER)
{
    EnterCriticalSection(&CDwmAppHost::s_csRun);
    CDwmAppHost::s_fRenderThreadFailure = false;
    LeaveCriticalSection(&CDwmAppHost::s_csRun);
    HRESULT hr = CDwmAppHost::s_SessionPort.NotifyPolicyChange();
    Hosted::Log(L"composition: attempt %ld after a render-thread failure (0x%08X)", s_cAttempts, hr);
}

BOOL CALLBACK CreateTimer(PINIT_ONCE, PVOID, PVOID *)
{
    s_pTimer = CreateThreadpoolTimer(OnTimer, nullptr, nullptr);
    return s_pTimer != nullptr;     // on failure, the next render-thread failure tries again
}
}

void CompositionRetry::RenderThreadFailed()
{
    if (Platform::IsWin7())
        return;
    LONG iAttempt = InterlockedIncrement(&s_cAttempts) - 1;
    if (iAttempt >= (LONG)ARRAYSIZE(c_rgmsDelays))
    {
        Hosted::Log(L"composition: render-thread failure, no attempt left");
        return;
    }
    InitOnceExecuteOnce(&s_initTimer, CreateTimer, nullptr, nullptr);
    if (!s_pTimer)
        return;
    ULARGE_INTEGER due;
    due.QuadPart = (ULONGLONG)(-(LONGLONG)c_rgmsDelays[iAttempt] * 10000);
    FILETIME ftDue;
    ftDue.dwLowDateTime = due.LowPart;
    ftDue.dwHighDateTime = due.HighPart;
    SetThreadpoolTimer(s_pTimer, &ftDue, 0, 0);
}

void CompositionRetry::DisplayChanged()
{
    InterlockedExchange(&s_cAttempts, 0);
}

void CompositionRetry::ResetForTests()
{
    if (s_pTimer)
    {
        SetThreadpoolTimer(s_pTimer, nullptr, 0, 0);
        WaitForThreadpoolTimerCallbacks(s_pTimer, TRUE);
    }
    InterlockedExchange(&s_cAttempts, 0);
}
