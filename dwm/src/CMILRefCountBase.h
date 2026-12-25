#pragma once

// docs/CMILRefCountBase.md: the second base of CPortMessage. Starts with no reference. The vtable has AddRef, Release
// and the deleting destructor, in that order, which is part of IPortMessage's contract with dwmredir.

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
