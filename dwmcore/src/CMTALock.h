#pragma once

// docs/CMTALock.md: a lock that is only real when constructed on a multithreaded (or neutral) apartment thread; on
// single-threaded apartment threads Enter and Leave do nothing.

#include "CCriticalSection.h"
#include "WPF.h"

class CMTALock
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CMTALock();
    virtual ~CMTALock();        // vtable 0x7FF4E17ADD0: the deleting destructor only

    void Enter();
    void Leave();

protected:
    static BOOL IsSTApartment();

    CCriticalSection m_lock;    // +0x08 (flag at +0x30)
};
static_assert(sizeof(CMTALock) == 0x38, "CMTALock layout");
