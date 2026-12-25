#pragma once

// docs/CD3DResource.md: the base of every video-memory object of a device (surfaces, textures, the dynamic vertex and
// index buffers). Registered with the device's CD3DResourceManager, which keeps it in one of its lists and, when
// video memory runs out, destroys its D3D objects (the wrapper stays, IsValid false).

#include "CMILPoolResource.h"

class CD3DResourceManager;
class CD3DDeviceLevel1;

class CD3DResource : public CMILPoolResource
{
    friend class CD3DResourceManager;

public:
    // Vtable 0x7FF4E1759D0. Slots +0x00 AddRef, +0x08 Release (CMILPoolResource), +0x10 the deleting destructor.
    virtual bool IsValid() const;                                   // +0x18
    virtual bool RequiresDelayedRelease() const { return false; }   // +0x20 (folded: 0x7FF4E0B441C)
    virtual void ReleaseD3DResources() = 0;                         // +0x28
    virtual void CheckD3DResidencyAndDestroy() {}                   // +0x30 (folded no-op: 0x7FF4E0B44CC)

    void SetAsEvictable();
    void SetAsNotEvictable();
    void DestroyAndRelease();

protected:
    CD3DResource();
    ~CD3DResource() override;

    void Init(IMILPoolManager *pManager, UINT cbSize);
    void InvalidateAndDestroy();

    CD3DResourceManager &Manager() const;
    CD3DDeviceLevel1 &Device() const;

public:
    // The manager's links. A resource is in exactly one of the manager's four lists while registered; once its last
    // reference goes it waits on the manager's unused list (m_slistEntry) for the device thread to destroy it.
    LIST_ENTRY m_link;                  // +0x18
    void *m_pReserved28;                // +0x28 not used
    SLIST_ENTRY m_slistEntry;           // +0x30
    UINT m_uUseContext;                 // +0x40 the use-context depth it was last used in (0: not in a use context)
    bool m_fEvictable;                  // +0x44
    UINT m_cbSize;                      // +0x48 accounted video memory
    bool m_fValid;                      // +0x4C false once the D3D objects are destroyed
    bool m_fRecyclable;                 // +0x4D OpenDWM: a texture the manager keeps for TakeRecycledTexture
    BYTE m_cRecycledFrames;             // +0x4E OpenDWM: frames ended since the manager keeps it
};
static_assert(offsetof(CD3DResource, m_link) == 0x18, "CD3DResource layout");
static_assert(offsetof(CD3DResource, m_slistEntry) == 0x30, "CD3DResource layout");
static_assert(offsetof(CD3DResource, m_uUseContext) == 0x40, "CD3DResource layout");
static_assert(offsetof(CD3DResource, m_cbSize) == 0x48, "CD3DResource layout");
static_assert(offsetof(CD3DResource, m_fValid) == 0x4C, "CD3DResource layout");
static_assert(sizeof(CD3DResource) == 0x50, "CD3DResource layout");
