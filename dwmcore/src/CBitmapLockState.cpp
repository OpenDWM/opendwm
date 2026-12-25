// docs/CBitmapLockState.md

#include "CBitmapLockState.h"
#include "Instrumentation.h"

// 0x7FF4E0C5448 CBitmapLockState::LockRead
// Adds a reader unless a writer holds the lock (the count would turn negative): WINCODEC_ERR_ALREADYLOCKED.
HRESULT CBitmapLockState::LockRead()
{
    for (;;)
    {
        LONG cReaders = m_state & 0x7FFFFFFF;
        if (cReaders + 1 < 0)
            break;
        if (cReaders == InterlockedCompareExchange(&m_state, cReaders + 1, cReaders))
            return S_OK;
    }
    DoStackCapture(WINCODEC_ERR_ALREADYLOCKED, 1290);
    return WINCODEC_ERR_ALREADYLOCKED;
}

// 0x7FF4E0C5628 CBitmapLockState::UnlockRead
void CBitmapLockState::UnlockRead()
{
    InterlockedAdd(&m_state, -1);
}

// 0x7FF4E10E01C CBitmapLockState::LockWrite
HRESULT CBitmapLockState::LockWrite()
{
    if (InterlockedCompareExchange(&m_state, (LONG)0x80000000, 0))
    {
        DoStackCapture(WINCODEC_ERR_ALREADYLOCKED, 1326);
        return WINCODEC_ERR_ALREADYLOCKED;
    }
    return S_OK;
}

// 0x7FF4E10D500 CBitmapLockState::UnlockWrite
void CBitmapLockState::UnlockWrite()
{
    m_state = 0;
}

// 0x7FF4E0DC984 CBitmapLockState::CheckNoLocks
// WINCODEC_ERR_WRONGSTATE while any lock is held (the destructor ignores the result).
HRESULT CBitmapLockState::CheckNoLocks()
{
    return m_state != 0 ? WINCODEC_ERR_WRONGSTATE : S_OK;
}
