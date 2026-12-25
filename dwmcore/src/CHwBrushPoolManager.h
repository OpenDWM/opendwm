#pragma once

// docs/CHwBrushPoolManager.md: a pool of cacheable HW brushes of one kind. A brush whose last reference goes comes
// back here (UnusedNotification pushes it on a lock-free list, moved to the unused queue on the next allocation) and
// serves a later primitive. The manager is reference counted by its brushes in use (and one for the pool).

#include "CMILPoolResource.h"

class CD3DDeviceLevel1;
class CHwBrush;
class CHwBrushContext;
class CHwCacheablePoolBrush;
class CMILBrush;

class __declspec(align(16)) CHwBrushPoolManager : public IMILPoolManager
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    // Vtable 0x7FF4E17F998 (CHwLinearGradientBrushPoolManager 0x7FF4E17F9B8).
    void UnusedNotification(CMILPoolResource *pUnused) override;                                    // +0x00
    void UnusableNotification(CMILPoolResource *pUnusable) override;                                // +0x08
    virtual ~CHwBrushPoolManager();                                                                 // +0x10

    HRESULT AllocateHwBrush(CMILBrush *pBrush, const CHwBrushContext &context, CHwBrush **const ppHwBrush);
    void Release();
    void ReleaseUnusedBrushes();

protected:
    explicit CHwBrushPoolManager(CD3DDeviceLevel1 *pDevice);

    virtual HRESULT CreateHwBrush(CMILBrush *pBrush, const CHwBrushContext &context,
                                  CHwBrush **const ppHwBrush) = 0;                                  // +0x18
    void AddToList(CHwCacheablePoolBrush *pBrush);

private:
    void ConsolidateUnusedLists();
    void Remove(CHwCacheablePoolBrush *pBrush);
    void MarkAllBrushesInvalid();

public:
    SLIST_HEADER m_unusedPushed;                    // +0x10 brushes given back (UnusedNotification)
    LIST_ENTRY m_brushes;                           // +0x20 every brush made
    UINT m_cUnused;                                 // +0x30
    CHwCacheablePoolBrush *m_pUnusedHead;           // +0x38 the unused queue (linked through +0x40)
    CHwCacheablePoolBrush *m_pUnusedTail;           // +0x40
    volatile LONG m_cRef;                           // +0x48 brushes in use; -1 frees the manager
    CD3DDeviceLevel1 *m_pDevice;                    // +0x50
};
static_assert(offsetof(CHwBrushPoolManager, m_unusedPushed) == 0x10, "CHwBrushPoolManager layout");
static_assert(offsetof(CHwBrushPoolManager, m_cRef) == 0x48, "CHwBrushPoolManager layout");
static_assert(sizeof(CHwBrushPoolManager) == 0x60, "CHwBrushPoolManager layout");
