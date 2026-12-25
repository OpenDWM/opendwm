#pragma once

#include "WPF.h"

// docs/CBaseObject.md: intrusive, non-atomic reference-counted root of the udwm object model.
class CBaseObject
{
public:
    CBaseObject();
    virtual ~CBaseObject();

    DWORD AddRef();
    DWORD Release();

    // Every object lives on the process heap; the deleting destructor frees it there.
    static void __cdecl operator delete(void *pv);

protected:
    DWORD m_cRef;   // +0x08, starts at 1 (the creator's reference)
};
static_assert(sizeof(CBaseObject) == 0x10, "CBaseObject layout");

// Releases *pp if set and clears it.
template <typename T>
inline void ReleaseInterface(T *&p)
{
    if (p)
    {
        p->Release();
        p = nullptr;
    }
}

// Replaces *pp with p, taking a reference on the new value and releasing the old one.
template <typename T>
inline void ReplaceInterface(T *&pp, T *p)
{
    if (pp)
        pp->Release();
    pp = p;
    if (p)
        p->AddRef();
}
