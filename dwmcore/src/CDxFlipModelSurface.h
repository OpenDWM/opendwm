#pragma once

// docs/CDxFlipModelSurface.md: the swap chain of a flip-model window (type 0x39). dwmcore opens the chain's buffers by their
// shared handles; the present history tokens queue here, and each frame applies the next one.

#include "CDeviceDependentResource.h"
#include "CFrameInfo.h"
#include "CMilSlaveBitmap.h"
#include "DisplayId.h"

class CBitmapOfDeviceBitmaps;
class CDisplaySet;
class CWindowNode;

// D3DKMT_FLIPMODEL_PRESENTHISTORYTOKEN as this kernel fills it: the token without its header's type and size.
#pragma pack(push, 4)
struct DWM_FLIPMODEL_TOKEN
{
    UINT presentId;             // +0x00
    UINT reserved04;
    UINT64 hSwapChain;          // +0x08
    UINT bufferIndex;           // +0x10
    UINT reserved14;
    UINT64 presentLimitId;      // +0x18 the name of the present limit semaphore
    UINT flipInterval;          // +0x20
    UINT flags;                 // +0x24 bit 1: restricted to the surface's display
    UINT cDirtyRects;           // +0x28
    RECT rgDirtyRects[1];       // +0x2C
};
#pragma pack(pop)
static_assert(offsetof(DWM_FLIPMODEL_TOKEN, rgDirtyRects) == 0x2C, "DWM_FLIPMODEL_TOKEN layout");

class CDxFlipModelSurface : public CMilSlaveBitmap, public CDeviceDependentResource
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    struct Buffer
    {
        CBitmapOfDeviceBitmaps *pBitmap;    // +0x00 a reference
        void *hShared;                      // +0x08
        HANDLE hEvent;                      // +0x10 set when the buffer is free again
        UINT cFlipsDone;                    // +0x18 frames this buffer stayed on
        UINT cFlips;                        // +0x1C the flip interval
        bool fEventPending;                 // +0x20 skipped: the event is owed
        UINT flags;                         // +0x24 of the last token
    };
    static_assert(sizeof(Buffer) == 40, "CDxFlipModelSurface::Buffer layout");

    explicit CDxFlipModelSurface(CComposition *pComposition);
    ~CDxFlipModelSurface() override;

    // Vtables {for CMilSlaveResource} 0x7FF4E177760, {for CDeviceDependentResource} 0x7FF4E180AA0.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                                       // +0x30
    HRESULT GetBounds(CContentBounder *pBounder, CMilRectF *prcBounds) override;                // +0x60

    // CDeviceDependentResource
    void ReleaseDeviceResources() override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_DXFLIPMODELSURFACE *pCmd);

    void ApplyUpdates();
    HRESULT AddTokenForRenderContent();
    HRESULT ProcessPresentHistoryToken(const DWM_FLIPMODEL_TOKEN *pToken, UINT cbToken);
    bool CheckForNoPendingUpdates();
    HRESULT EnsureBitmapObjects();
    HRESULT EnsureTextures();
    HRESULT RecreateTextures();
    static HRESULT OpenPresentLimitSemaphore(UINT64 id, HANDLE *phSemaphore);

    bool IsReady() const { return m_fHasContent && m_fTexturesEnsured; }
    void MarkOutdated()
    {
        if (!m_fOutdated)
        {
            m_fOutdated = true;
            m_cAppliesWhenOutdated = m_cApplies;
        }
    }
    HRESULT AddWindowNode(CWindowNode *pNode);
    void RemoveWindowNode(CWindowNode *pNode) { m_windowNodes.Remove(pNode); }

private:
    void PropagateVisualTreeUpdates(const DWM_FLIPMODEL_TOKEN *pToken);
    void Reset(bool fNotifyDwm);
    void ReleaseBinding(bool fNotifyDwm);
    void EnsureAssociatedDisplayId(const CDisplaySet *pDisplaySet);
    void SetDisplayRestriction(UINT index, bool fRestrict);

public:
    CComposition *m_pCompositionRef;        // +0x78 a reference
    UINT64 m_hSwapChain;                    // +0x80
    LUID m_luidAdapter;                     // +0x88
    UINT m_sharedAccess;                    // +0x90 CheckSharedResourceAccess's argument
    HMONITOR m_hMonitor;                    // +0x98
    HANDLE m_hPresentLimit;                 // +0xA0
    DynArray<Buffer, 0> m_buffers;          // +0xA8
    UINT m_iCurrent;                        // +0xC8
    bool m_fBitmapsCreated;                 // +0xCC
    bool m_fTexturesEnsured;                // +0xCD
    bool m_fInSurfaceManager;               // +0xCE
    bool m_fHasContent;                     // +0xCF a token was applied
    bool m_fOutdated;                       // +0xD0 a newer surface replaced it
    DisplayId m_idDisplay;                  // +0xD4
    UINT m_cApplies;                        // +0xD8
    UINT m_cAppliesWhenOutdated;            // +0xDC
    ConfirmPresentHistoryToken m_token;     // +0xE0 its link is in the frame's list while a token waits
    DynArray<CWindowNode *, 0> m_windowNodes;   // +0x108 no references
    DynArray<DWM_FLIPMODEL_TOKEN *, 0> m_tokens;    // +0x128 waiting, GpFree'd
};
static_assert(offsetof(CDxFlipModelSurface, m_pCompositionRef) == 0x78, "CDxFlipModelSurface layout");
static_assert(offsetof(CDxFlipModelSurface, m_hSwapChain) == 0x80, "CDxFlipModelSurface layout");
static_assert(offsetof(CDxFlipModelSurface, m_hMonitor) == 0x98, "CDxFlipModelSurface layout");
static_assert(offsetof(CDxFlipModelSurface, m_buffers) == 0xA8, "CDxFlipModelSurface layout");
static_assert(offsetof(CDxFlipModelSurface, m_iCurrent) == 0xC8, "CDxFlipModelSurface layout");
static_assert(offsetof(CDxFlipModelSurface, m_fHasContent) == 0xCF, "CDxFlipModelSurface layout");
static_assert(offsetof(CDxFlipModelSurface, m_idDisplay) == 0xD4, "CDxFlipModelSurface layout");
static_assert(offsetof(CDxFlipModelSurface, m_token) == 0xE0, "CDxFlipModelSurface layout");
static_assert(offsetof(CDxFlipModelSurface, m_windowNodes) == 0x108, "CDxFlipModelSurface layout");
static_assert(offsetof(CDxFlipModelSurface, m_tokens) == 0x128, "CDxFlipModelSurface layout");
static_assert(sizeof(CDxFlipModelSurface) == 0x148, "CDxFlipModelSurface layout");
