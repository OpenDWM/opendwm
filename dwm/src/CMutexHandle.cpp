#include "CMutexHandle.h"

#include "Instrumentation.h"

// 0x100001C28 CMutexHandle::CMutexHandle
CMutexHandle::CMutexHandle(HANDLE h) : CSynchronizableHandle(h)
{
}

// 0x100004408 CMutexHandle::Create
// The original has this, FALSE and NULL built in: CDwmAppHost::s_hMutexWait is the only mutex.
HRESULT CMutexHandle::Create(BOOL fInitialOwner, const WCHAR *pszName)
{
    SetLastError(0);
    m_h = CreateMutexW(nullptr, fInitialOwner, pszName);
    if (m_h)
        return S_OK;

    HRESULT hr = HrFromLastError();
    MilInstrumentationCheckHR(5, nullptr, 0, hr, 0xFD);
    return hr;
}

// 0x100001AC4 CMutexHandle::Release
HRESULT CMutexHandle::Release()
{
    SetLastError(0);
    if (ReleaseMutex(m_h))
        return S_OK;

    HRESULT hr = HrFromLastError();
    MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x10E);
    return hr;
}
