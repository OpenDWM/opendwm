#include "CMILRefCountBase.h"

// 0x100001F4C CMILRefCountBase::CMILRefCountBase
CMILRefCountBase::CMILRefCountBase() : m_cRef(0)
{
}

// 0x100006A70 CMILRefCountBase::~CMILRefCountBase
CMILRefCountBase::~CMILRefCountBase()
{
}

// 0x100002050 CMILRefCountBase::AddRef
ULONG CMILRefCountBase::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 0x1000069DC CMILRefCountBase::Release
ULONG CMILRefCountBase::Release()
{
    ULONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
        delete this;
    return cRef;
}
