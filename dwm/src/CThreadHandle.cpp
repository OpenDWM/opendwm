#include "CThreadHandle.h"

#include "Instrumentation.h"

// 0x100010778 CThreadHandle::Create
// The original has CTaskDialog::RawThreadProc built in, its only caller's argument.
HRESULT CThreadHandle::Create(DWORD (*pfnThreadProc)(void *), void *pvParameter)
{
    if (!pfnThreadProc)
    {
        HRESULT hr = E_INVALIDARG;
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x13D);
        return hr;
    }

    SetLastError(0);
    m_h = CreateThread(nullptr, 0, reinterpret_cast<LPTHREAD_START_ROUTINE>(pfnThreadProc), pvParameter, 0, nullptr);
    if (m_h)
        return S_OK;

    HRESULT hr = HrFromLastError();
    MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x141);
    return hr;
}
