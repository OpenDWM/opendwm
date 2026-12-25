#include "CCountedObject.h"

// 0x100003F00 CCountedObject::CCountedObject
CCountedObject::CCountedObject() : m_cRef(1), m_fDestroying(FALSE)
{
}

// 0x100008150 CCountedObject::~CCountedObject
CCountedObject::~CCountedObject()
{
}

// 0x10000A0A8 CCountedObject::AddRef
void CCountedObject::AddRef()
{
    InterlockedIncrement(&m_cRef);
}

// 0x10000A0D8 CCountedObject::GetCount
LONG CCountedObject::GetCount() const
{
    return m_cRef;
}

// 0x10000A460 CCountedObject::Release
void CCountedObject::Release()
{
    if (InternalRelease() == 0)
        delete this;
}

// 0x10000A47C CCountedObject::InternalRelease
LONG CCountedObject::InternalRelease()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
        m_fDestroying = TRUE;
    return cRef;
}
