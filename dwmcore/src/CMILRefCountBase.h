#pragma once

// docs/CMILRefCountBase.md: the plain (non-COM) refcount base. The count starts at 0; the creator AddRefs.

#include "WPF.h"

class CMILRefCountBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CMILRefCountBase() : m_cRef(0) {}

    // Vtable 0x7FF4E175F78.
    virtual ULONG AddRef();                 // +0x00
    virtual ULONG Release();                // +0x08
    virtual ~CMILRefCountBase() {}          // +0x10

protected:
    volatile LONG m_cRef;                   // +0x08
};
static_assert(sizeof(CMILRefCountBase) == 0x10, "CMILRefCountBase layout");
