// docs/CEventHandle.md

#include "CEventHandle.h"

#include "Instrumentation.h"

// 0x7FF70F62F70 CEventHandle::Create
// The original has FALSE, FALSE and "DwmStartupEvent" built in, its only caller's arguments (DwmpStartupViaUserInit).
// A failure that left no error code is MILERR_WIN32ERROR (line 0x72).
HRESULT CEventHandle::Create(BOOL fManualReset, BOOL fInitialState, const WCHAR *pszName)
{
    SetLastError(0);
    m_h = CreateEventW(nullptr, fManualReset, fInitialState, pszName);
    if (m_h)
        return S_OK;

    HRESULT hr = HrFromLastError();
    MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x72);
    return hr;
}
