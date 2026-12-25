#pragma once

// docs/CBaseRenderTarget.md: what every drawing target has: its size, device transform, surface and clip rectangles,
// and the list of invalid rectangles that decides whether a present is needed.

#include "IMILRenderTarget.h"
#include "CMILMatrix.h"
#include "WPF.h"

// The clip of a drawing call (CContextState +0x14C): the rectangle counts unless fUnclipped.
class CAliasedClip
{
public:
    BOOL m_fUnclipped;      // +0x00
    MilRectF m_rc;          // +0x04
};
static_assert(sizeof(CAliasedClip) == 0x14, "CAliasedClip layout");

bool IntersectCAliasedClipWithSurfaceRect(const CAliasedClip *pClip, const CMILSurfaceRect &rcSurface,
                                          CMILSurfaceRect *prcResult);

class CBaseRenderTarget : public IRenderTargetInternal, public IRenderTargetCreator
{
public:
    DECLARE_PROCESS_HEAP_DELETE
    // Vtable 0x7FF4E17B270.
    void GetBounds(MilRectF *prcBounds) override;                                       // +0x40
    const CMILMatrix *GetDeviceTransform() const override { return &m_deviceTransform; }    // +0x60 0x7FF4E174210
    DWORD GetType() const override { return 1024; }                                     // +0xD0 0x7FF4E0B6524
    virtual ~CBaseRenderTarget();                                                       // +0x100

protected:
    CBaseRenderTarget();

    HRESULT Init();
    HRESULT HrFindInterface(REFIID riid, void **ppv);
    bool UpdateCurrentClip(const CAliasedClip &clip);
    bool ShouldPresent(const POINT *pptOffset, const RECT *prcSource, CMilRectL *prcFiltered, bool fForce,
                       CMILSurfaceRect *prcDest, CMILSurfaceRect *prcSourceOut);
    HRESULT InvalidateRect(const CMILSurfaceRect *prc);
    void ClearInvalidatedRects();

    // The invalid list is a RGNDATA: Present hands it to DXGI as it is.
    struct InvalidBlock
    {
        DWORD dwSize;           // +0x00 32
        DWORD iType;            // +0x04 RDH_RECTANGLES
        DWORD nCount;           // +0x08
        DWORD nRgnSize;         // +0x0C set by Present
        RECT rcBound;           // +0x10
        RECT rgRects[1];        // +0x20
    };

public:
    UINT m_uWidth;                      // +0x10
    UINT m_uHeight;                     // +0x14
    CMILMatrix m_deviceTransform;       // +0x18 the desktop's DPI scale for the HW targets
    CMILSurfaceRect m_rcSurface;        // +0x58 narrowed by layers and 3-D
    CMILSurfaceRect m_rcCurrentClip;    // +0x68 UpdateCurrentClip's result
    float m_rOpacityCutoff;             // +0x78 the smallest opacity the colour space can show
    UINT m_cInvalidCapacity;            // +0x7C
    InvalidBlock *m_pInvalid;           // +0x80
    bool m_fInvalidAll;                 // +0x88 an empty rectangle was invalidated
};
