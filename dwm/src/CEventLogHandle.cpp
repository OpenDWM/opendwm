#include "CEventLogHandle.h"

// 0x100007B00 CEventLogHandle::CEventLogHandle
CEventLogHandle::CEventLogHandle() : m_h(nullptr)
{
}

// 0x100007DB0 CEventLogHandle::~CEventLogHandle
CEventLogHandle::~CEventLogHandle()
{
    if (m_h)
    {
        DeregisterEventSource(m_h);
        m_h = nullptr;
    }
}

// 0x100007B10 CEventLogHandle::RegisterSource
// The original has L"Desktop Window Manager" built in, its only caller's argument. Failures are not instrumented.
HRESULT CEventLogHandle::RegisterSource(const WCHAR *pszSourceName)
{
    m_h = RegisterEventSourceW(nullptr, pszSourceName);
    return m_h ? S_OK : HRESULT_FROM_WIN32(GetLastError());
}

// 0x100007B50 CEventLogHandle::Report
HRESULT CEventLogHandle::Report(WORD wType, DWORD dwEventId, WORD cStrings, const WCHAR **rgpszStrings)
{
    if (ReportEventW(m_h, wType, 0, dwEventId, nullptr, cStrings, 0, rgpszStrings, nullptr))
        return S_OK;
    return HRESULT_FROM_WIN32(GetLastError());
}
