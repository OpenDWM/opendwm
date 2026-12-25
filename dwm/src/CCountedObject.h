#pragma once

// docs/CCountedObject.md: the base of the ghost classes. Starts with one reference, which the creator owns.

#include "WPF.h"

class CCountedObject
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    void AddRef();
    void Release();
    LONG GetCount() const;

protected:
    CCountedObject();
    virtual ~CCountedObject();

    LONG InternalRelease();

    volatile LONG m_cRef;   // +0x08
    BOOL m_fDestroying;     // +0x0C set by the release that reaches 0
};
static_assert(sizeof(CCountedObject) == 0x10, "CCountedObject layout");
