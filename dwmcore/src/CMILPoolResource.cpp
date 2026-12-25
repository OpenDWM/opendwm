// docs/CMILPoolResource.md

#include "CMILPoolResource.h"

// 0x7FF4E0DD280 CMILPoolResource::CMILPoolResource (inline in the header)
// 0x7FF4E0DDE10 CMILPoolResource::~CMILPoolResource (inline in the header)
// 0x7FF4E17255C CMILPoolResource::`scalar deleting destructor'

// 0x7FF4E0B4000 CMILPoolResource::GetRefCount
ULONG CMILPoolResource::GetRefCount() const
{
    return m_cRef;
}

// 0x7FF4E0B4710 CMILPoolResource::Release
ULONG CMILPoolResource::Release()
{
    ULONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
    {
        if (m_pManager)
            m_pManager->UnusedNotification(this);
        else
            delete this;
    }
    return cRef;
}
