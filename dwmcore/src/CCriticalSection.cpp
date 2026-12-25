// docs/CCriticalSection.md

#include "CCriticalSection.h"
#include "Instrumentation.h"

// 0x7FF4E0FA5A0 CCriticalSection::Init
HRESULT CCriticalSection::Init()
{
    HRESULT hr = S_OK;
    SetLastError(0);
    if (InitializeCriticalSectionAndSpinCount(&m_cs, 0))
    {
        m_fInitialized = true;
    }
    else
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 68);
    }
    return hr;
}
