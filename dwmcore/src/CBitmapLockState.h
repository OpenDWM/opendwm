#pragma once

// docs/CBitmapLockState.md: the lock count of a bitmap: 0 free, n readers, or 0x80000000 one writer.

#include "dwmcore.h"

class CBitmapLockState
{
public:
    // 0x7FF4E0DCAE8 CBitmapLockState::CBitmapLockState
    CBitmapLockState() : m_state(0) {}

    HRESULT LockRead();
    void UnlockRead();
    HRESULT LockWrite();
    void UnlockWrite();
    HRESULT CheckNoLocks();

    volatile LONG m_state;      // +0x00
};
static_assert(sizeof(CBitmapLockState) == 4, "CBitmapLockState layout");
