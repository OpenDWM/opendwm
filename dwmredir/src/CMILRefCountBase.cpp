#include "CMILRefCountBase.h"

// 0x7FF719824DC CMILRefCountBase::CMILRefCountBase
CMILRefCountBase::CMILRefCountBase() : m_cRef(0)
{
}

// 0x7FF71981DC8 CMILRefCountBase::~CMILRefCountBase
CMILRefCountBase::~CMILRefCountBase()
{
}

// 0x7FF71981A30 CMILRefCountBase::AddRef
ULONG CMILRefCountBase::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 0x7FF71981A50 CMILRefCountBase::Release
ULONG CMILRefCountBase::Release()
{
    ULONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
        delete this;
    return cRef;
}
