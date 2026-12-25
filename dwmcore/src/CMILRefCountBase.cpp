// docs/CMILRefCountBase.md

#include "CMILRefCountBase.h"

// 0x7FF4E0BA358 CMILRefCountBase::CMILRefCountBase (inline in the header)
// 0x7FF4E0B475C CMILRefCountBase::~CMILRefCountBase (inline in the header)
// 0x7FF4E117A10 CMILRefCountBase::`vector deleting destructor' (folded name CHwColorComponentSource)

// 0x7FF4E0B103C CMILRefCountBase::AddRef
ULONG CMILRefCountBase::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 0x7FF4E0B1050 CMILRefCountBase::Release
ULONG CMILRefCountBase::Release()
{
    ULONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
        delete this;
    return cRef;
}
