#include "CBaseObject.h"

// 0x7FF72FA2CF0 CBaseObject::CBaseObject
CBaseObject::CBaseObject()
    : m_cRef(1)
{
}

// 0x7FF72FA2D18 CBaseObject::~CBaseObject
CBaseObject::~CBaseObject()
{
}

// 0x7FF72FA7B30 CBaseObject::`vector deleting destructor' (the free half; folded as CTimeline<uint>)
void __cdecl CBaseObject::operator delete(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}

// 0x7FF72FA2CB0 CBaseObject::AddRef
DWORD CBaseObject::AddRef()
{
    return ++m_cRef;
}

// 0x7FF72FA2C50 CBaseObject::Release
// Not atomic: callers are serialized by CDesktopManager::s_csDwmInstance.
DWORD CBaseObject::Release()
{
    DWORD cRef = --m_cRef;
    if (cRef == 0)
        delete this;
    return cRef;
}
