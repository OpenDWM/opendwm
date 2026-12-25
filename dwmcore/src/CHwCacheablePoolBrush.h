#pragma once

// docs/CHwCacheablePoolBrush.md: a HW brush that a CHwBrushPoolManager pools (the unused ones are reused) and the MIL
// brush can cache under the device's index. The three interfaces' reference counts are the pool resource's.

#include "CHwBrush.h"
#include "CMILCacheableResource.h"
#include "CMILPoolResource.h"

class CHwBrushContext;
class CMILBrush;

class CHwCacheablePoolBrush : public CMILCacheableResource, public CMILPoolResource, public CHwBrush
{
    friend class CHwBrushPoolManager;

public:
    // IMILCacheableResource (vtable 0x7FF4E17E750), CMILPoolResource (0x7FF4E1834D8) and IMILRefCount (0x7FF4E1834F0):
    // AddRef and Release are the pool resource's (0x7FF4E0D9D7C, 0x7FF4E15D07C, adjustor thunks elsewhere).
    // 0x7FF4E15CFE0 [thunk] Release`adjustor{8}', 0x7FF4E15D06C / 0x7FF4E15D08C [thunk] AddRef / Release`adjustor{32}'
    // (compiler-made)
    ULONG STDMETHODCALLTYPE AddRef() override { return CMILPoolResource::AddRef(); }
    ULONG STDMETHODCALLTYPE Release() override { return CMILPoolResource::Release(); }
    HRESULT CacheAddRef() override;
    bool IsValid() override = 0;                                                                // +0x20
    virtual HRESULT SetBrushAndContext(CMILBrush *pBrush, const CHwBrushContext &context) = 0;  // +0x28

protected:
    CHwCacheablePoolBrush(IMILPoolManager *pManager, CD3DDeviceLevel1 *pDevice);
    ~CHwCacheablePoolBrush() override;

public:
    void *m_pReserved38;                    // +0x38 not used
    CHwCacheablePoolBrush *m_pNextUnused;   // +0x40 the manager's unused list (also its SLIST entry)
    void *m_pReserved48;                    // +0x48 (the SLIST entry's second half)
    LIST_ENTRY m_link;                      // +0x50 the manager's list of its brushes
    BOOL m_fValid;                          // +0x60 cleared when the manager goes away
    UINT m_uReserved64;                     // +0x64 (CHwLinearGradientBrush: not used)
};
static_assert(offsetof(CHwCacheablePoolBrush, m_pNextUnused) == 0x40, "CHwCacheablePoolBrush layout");
static_assert(offsetof(CHwCacheablePoolBrush, m_link) == 0x50, "CHwCacheablePoolBrush layout");
static_assert(offsetof(CHwCacheablePoolBrush, m_fValid) == 0x60, "CHwCacheablePoolBrush layout");
