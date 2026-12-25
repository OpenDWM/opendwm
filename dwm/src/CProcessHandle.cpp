#include "CProcessHandle.h"

#include "Instrumentation.h"

// 0x1000106A0 CProcessHandle::CProcessHandle
// The original has NULL built in, which is what every caller passes.
CProcessHandle::CProcessHandle(HANDLE h) : CSynchronizableHandle(h)
{
}

// 0x1000106C0 CProcessHandle::Open
// The original has PROCESS_QUERY_LIMITED_INFORMATION built in, its only caller's argument.
HRESULT CProcessHandle::Open(DWORD dwProcessId, DWORD dwDesiredAccess)
{
    static const LONG s_rgExpected[] = {E_ACCESSDENIED, E_INVALIDARG};

    SetLastError(0);
    m_h = OpenProcess(dwDesiredAccess, FALSE, dwProcessId);
    if (m_h)
        return S_OK;

    HRESULT hr = HrFromLastError();
    MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x12C);
    return hr;
}
