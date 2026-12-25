#pragma once

// docs/CMILRefCountBase.md: the second base of CMilWindowContext and the base of CDataWrapper. Starts with no reference.
// The vtable has AddRef, Release and the deleting destructor, in that order: dwmcore and the MROW readers call them by slot.

#include "WPF.h"

class CMILRefCountBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CMILRefCountBase();

    virtual ULONG AddRef();
    virtual ULONG Release();
    virtual ~CMILRefCountBase();

private:
    volatile LONG m_cRef;   // +0x08
};
static_assert(sizeof(CMILRefCountBase) == 0x10, "CMILRefCountBase layout");
