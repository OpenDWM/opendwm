#pragma once

// docs/CMILPoolResource.md: a refcounted resource that, at its last Release, goes back to the pool that issued it
// instead of being deleted (when it has one).

#include "CMILRefCountBase.h"

class CMILPoolResource;

// The pool side (WPF's names). Slot 0 is the only one CMILPoolResource calls; the D3D layer calls slot 1 when a
// resource's device goes away (CD3DResourceManager, CD3DDeviceManager).
class IMILPoolManager
{
public:
    virtual void UnusedNotification(CMILPoolResource *pUnused) = 0;     // +0x00
    virtual void UnusableNotification(CMILPoolResource *pUnusable) = 0; // +0x08
};

class CMILPoolResource : public CMILRefCountBase
{
public:
    explicit CMILPoolResource(IMILPoolManager *pManager) : m_pManager(pManager) {}
    ~CMILPoolResource() override {}

    // Vtable 0x7FF4E175F90.
    ULONG Release() override;

    ULONG GetRefCount() const;

protected:
    IMILPoolManager *m_pManager;    // +0x10 not AddRef'd; NULL: no pool
};
static_assert(sizeof(CMILPoolResource) == 0x18, "CMILPoolResource layout");
