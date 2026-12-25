#pragma once

// docs/CD3DGlyphTank.md: an R8 texture of the glyph bank that alpha maps are packed into, row by row (a shelf
// allocator: rectangles fill the current row left to right; a taller rectangle may grow the row when that wastes
// less than starting a new one). Freed rectangles are only counted, except the last one of the row; the bank drops a
// tank once half of what it handed out is freed.

#include "CD3DResource.h"

class CD3DSurface;

class CD3DGlyphTank : public CD3DResource
{
public:
    CD3DGlyphTank(CD3DSurface *pSurface, UINT uWidth, UINT uHeight, IMILPoolManager *pManager);

    HRESULT AllocRect(UINT uWidth, UINT uHeight, POINT *pptLocation);
    void FreeRect(UINT uWidth, UINT uHeight, POINT ptLocation);
    CD3DGlyphTank *StubifyForReuseAndRelease();

    // CD3DResource (vtable 0x7FF4E175998)
    void ReleaseD3DResources() override;

    ~CD3DGlyphTank() override;

private:
    void InitResource(IMILPoolManager *pManager);

public:
    CD3DGlyphTank *m_pNext;         // +0x50 the bank's list
    CD3DSurface *m_pSurface;        // +0x58 AddRef'd
    UINT m_uWidth;                  // +0x60
    UINT m_uHeight;                 // +0x64
    float m_rInvWidth;              // +0x68
    float m_rInvHeight;             // +0x6C
    UINT m_uRowX;                   // +0x70 the current row's filled width
    UINT m_uRowY;                   // +0x74 the current row's top
    UINT m_uRowHeight;              // +0x78 0: no current row
    UINT m_uAllocatedArea;          // +0x7C texels handed out
    volatile LONG m_uFreedArea;     // +0x80 texels freed (except the row's last rectangle)
    UINT m_uUsedThisPeriod;         // +0x84 texels drawn from since the last garbage collection
    UINT m_uUsedLastPeriod;         // +0x88
};
static_assert(offsetof(CD3DGlyphTank, m_pNext) == 0x50, "CD3DGlyphTank layout");
static_assert(offsetof(CD3DGlyphTank, m_uRowX) == 0x70, "CD3DGlyphTank layout");
static_assert(offsetof(CD3DGlyphTank, m_uUsedLastPeriod) == 0x88, "CD3DGlyphTank layout");
static_assert(sizeof(CD3DGlyphTank) == 0x90, "CD3DGlyphTank layout");
