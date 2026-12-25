#include "CEventHandle.h"

#include "Instrumentation.h"

// 0x1000043C0 CEventHandle::Create
// The original has FALSE, FALSE and NULL built in, which is what every caller passes.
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

// 0x100005D80 CEventHandle::Open
// The original has "DwmStartupEvent" and EVENT_MODIFY_STATE built in, its only caller's arguments.
HRESULT CEventHandle::Open(const WCHAR *pszName, DWORD dwDesiredAccess)
{
    static const LONG s_rgExpected[] = {HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)};

    SetLastError(0);
    m_h = OpenEventW(dwDesiredAccess, FALSE, pszName);
    if (m_h)
        return S_OK;

    HRESULT hr = HrFromLastError();
    MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x88);
    return hr;
}

// 0x100010630 CEventHandle::Set
HRESULT CEventHandle::Set()
{
    SetLastError(0);
    if (SetEvent(m_h))
        return S_OK;

    HRESULT hr = HrFromLastError();
    MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x99);
    return hr;
}
