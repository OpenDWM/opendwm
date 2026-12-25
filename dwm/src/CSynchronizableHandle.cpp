#include "CSynchronizableHandle.h"

#include "Instrumentation.h"

// 0x100001C40 CSynchronizableHandle::CSynchronizableHandle
CSynchronizableHandle::CSynchronizableHandle(HANDLE h) : m_h(h)
{
}

// 0x100001B00 CSynchronizableHandle::~CSynchronizableHandle
CSynchronizableHandle::~CSynchronizableHandle()
{
    Close();
}

// 0x100001B10 CSynchronizableHandle::Close
void CSynchronizableHandle::Close()
{
    if (m_h)
    {
        CloseHandle(m_h);
        m_h = nullptr;
    }
}

// 0x100001BC4 CSynchronizableHandle::Wait
// The original has INFINITE built in, which is what every caller passes.
HRESULT CSynchronizableHandle::Wait(DWORD dwMilliseconds)
{
    return ProcessWaitResult(WaitForSingleObject(m_h, dwMilliseconds));
}

// 0x100001BEC CSynchronizableHandle::ProcessWaitResult
// An abandoned mutex is a success code (0x10000080), and WAIT_FAILED with no last error is S_OK.
HRESULT CSynchronizableHandle::ProcessWaitResult(DWORD dwResult)
{
    HRESULT hr = S_OK;
    switch (dwResult)
    {
    case WAIT_ABANDONED:
        hr = 0x10000080;
        break;
    case WAIT_TIMEOUT:
        hr = HRESULT_FROM_WIN32(WAIT_TIMEOUT);
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x38);
        break;
    case WAIT_FAILED:
        hr = HRESULT_FROM_WIN32(GetLastError());
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x34);
        break;
    }
    return hr;
}

// 0x1000105D4 CSynchronizableHandle::SignalAndWait
HRESULT CSynchronizableHandle::SignalAndWait(HANDLE hObjectToSignal, DWORD dwMilliseconds)
{
    if (!hObjectToSignal)
    {
        HRESULT hr = E_HANDLE;
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x50);
        return hr;
    }
    return ProcessWaitResult(SignalObjectAndWait(hObjectToSignal, m_h, dwMilliseconds, FALSE));
}
