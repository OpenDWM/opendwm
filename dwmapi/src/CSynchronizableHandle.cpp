// docs/CSynchronizableHandle.md

#include "CSynchronizableHandle.h"

#include "Instrumentation.h"

// 0x7FF70F62F60 CSynchronizableHandle::CSynchronizableHandle
// The original stores NULL whatever the argument, which is what every caller passes.
CSynchronizableHandle::CSynchronizableHandle(HANDLE h) : m_h(h)
{
}

// 0x7FF70F630C0 CSynchronizableHandle::~CSynchronizableHandle
CSynchronizableHandle::~CSynchronizableHandle()
{
    Close();
}

// 0x7FF70F630C8 CSynchronizableHandle::Close
void CSynchronizableHandle::Close()
{
    if (m_h)
    {
        CloseHandle(m_h);
        m_h = nullptr;
    }
}

// 0x7FF70F630F0 CSynchronizableHandle::Wait
HRESULT CSynchronizableHandle::Wait(DWORD dwMilliseconds)
{
    return ProcessWaitResult(WaitForSingleObject(m_h, dwMilliseconds));
}

// 0x7FF70F63114 CSynchronizableHandle::ProcessWaitResult
// An abandoned mutex is a success code (0x10000080); a timeout is HRESULT_FROM_WIN32(WAIT_TIMEOUT) (line 0x38);
// WAIT_FAILED is the last error as an HRESULT, S_OK when there is none (line 0x34).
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
    {
        LONG error = (LONG)GetLastError();
        hr = error > 0 ? (HRESULT)((error & 0xFFFF) | 0x80070000) : error;
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x34);
        break;
    }
    }
    return hr;
}
