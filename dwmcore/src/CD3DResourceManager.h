#pragma once

// docs/CD3DResourceManager.md: the video-memory bookkeeping of one device (embedded in CD3DDeviceLevel1 at +0x14C0).
// Resources live in four lists: not evictable; the LRU of the previous frames; the resources used in the current
// frame; and those used in the current use context. When a D3D call runs out of memory, FreeSomeVideoMemory frees
// something and the call is retried.

#include "CD3DResource.h"
#include <d3d10_1.h>

class CD3DDeviceLevel1;
class CD3DTexture;

class CD3DResourceManager : public IMILPoolManager
{
public:
    // How DestroyResources treats resources that ask for a delayed release.
    enum DestroyResourcesStyle
    {
        DestroyResourcesStyle_HonorDelayedRelease = 0,
        DestroyResourcesStyle_All = 1,
    };

    CD3DResourceManager();
    ~CD3DResourceManager();

    void Init(CD3DDeviceLevel1 *pDevice);

    // Vtable 0x7FF4E17E7B0.
    void UnusedNotification(CMILPoolResource *pUnused) override;        // +0x00
    void UnusableNotification(CMILPoolResource *pUnusable) override;    // +0x08

    void RegisterResource(CD3DResource *pResource);
    void Use(const CD3DResource &resource);
    void ExitUseContext();
    void SetAsNotEvictable(CD3DResource *pResource);
    void InvalidateAndDestroyResource(CD3DResource *pResource);

    void EndFrame();
    UINT DestroyReleasedResourcesFromLastFrame();
    UINT DestroyResources(DestroyResourcesStyle style);
    bool FreeSomeVideoMemory(HRESULT hr);
    void TryReleaseNonResidentVideoMemoryResources();
    void DestroyAllResources();

    // OpenDWM: a texture of this description that nothing uses any more, with its reference, or nullptr. Its contents are
    // the last user's. Textures with m_fRecyclable come back here when their last reference goes.
    CD3DTexture *TakeRecycledTexture(const D3D10_TEXTURE2D_DESC &desc);
    bool ReleaseAllRecycled();      // true when there were any
    bool HasRecycled() const { return m_pRecycledList != nullptr; }

    CD3DDeviceLevel1 *GetDevice() const { return m_pDevice; }
    UINT GetUseContextDepth() const { return m_uUseContextDepth; }
    UINT EnterUseContext() { return ++m_uUseContextDepth; }
    UINT GetVideoMemoryUsage() const { return m_cbVideoMemory; }

private:
    friend struct DeviceTestAccess;     // tests/DeviceTests.cpp

    UINT DestroyListOfReleasedResources(SLIST_ENTRY *pList);
    void TryReleaseNonResidentVideoMemoryResourcesInList(LIST_ENTRY *pList);
    bool AreActiveResources();
    UINT DestroySomeActiveResources();
    UINT DestroyListOfResources(LIST_ENTRY *pList);
    void DestroyResource(CD3DResource *pResource);
    void AddToVideoMemoryUsage(UINT cb);
    void SubtractFromVideoMemoryUsage(UINT cb);
    CD3DResource *FindLRUResourceInAPreviousFrame() const;
    CD3DResource *FindMRUResourceInCurrentFrame() const;
    bool Recycle(CD3DResource *pResource);
    static CD3DTexture *UnlinkRecycled(SLIST_ENTRY **ppLink);
    static void ReleaseRecycled(SLIST_ENTRY **ppLink);

    static CD3DResource *FromLink(LIST_ENTRY *pLink)
    {
        return CONTAINING_RECORD(pLink, CD3DResource, m_link);
    }
    static CD3DResource *FromSListEntry(SLIST_ENTRY *pEntry)
    {
        return CONTAINING_RECORD(pEntry, CD3DResource, m_slistEntry);
    }

public:
    UINT m_uUseContextDepth;            // +0x08 (CD3DUseContextGuard)
    SLIST_HEADER m_unusedList;          // +0x10 resources whose last reference went (any thread)
    SLIST_ENTRY *m_pReleasedList;       // +0x20 unused resources that asked for a delayed release, freed next frame
    LIST_ENTRY m_nonEvictable;          // +0x28
    LIST_ENTRY m_previousFrames;        // +0x38 least recently used first
    LIST_ENTRY m_currentFrame;          // +0x48
    LIST_ENTRY m_useContext;            // +0x58
    UINT m_cbVideoMemory;               // +0x68
    UINT m_cbVideoMemoryPeak;           // +0x6C
    CD3DDeviceLevel1 *m_pDevice;        // +0x70
    SLIST_ENTRY *m_pRecycledList;       // +0x78 OpenDWM: textures for TakeRecycledTexture, each with a reference
};
static_assert(offsetof(CD3DResourceManager, m_unusedList) == 0x10, "CD3DResourceManager layout");
static_assert(offsetof(CD3DResourceManager, m_nonEvictable) == 0x28, "CD3DResourceManager layout");
static_assert(offsetof(CD3DResourceManager, m_useContext) == 0x58, "CD3DResourceManager layout");
static_assert(offsetof(CD3DResourceManager, m_pDevice) == 0x70, "CD3DResourceManager layout");
static_assert(sizeof(CD3DResourceManager) == 0x80, "CD3DResourceManager layout");
