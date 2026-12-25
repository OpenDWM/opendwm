#pragma once

// docs/CD3DGlyphBank.md: the glyph textures of a device (embedded in CD3DDeviceLevel1 at +0x1540; its constructor is
// inlined there): a list of R8 tanks (up to 10, each the width of the device's maximum texture width up to 2048 and
// up to 256 rows) that the alpha maps of persistent runs are packed into, a one-off tank for the others, the glyph
// painters' scratch memory and the upload buffer.

#include "CGlyphPainterMemory.h"

class CD3DDeviceLevel1;
class CD3DResourceManager;
class CD3DGlyphTank;

class CD3DGlyphBank
{
public:
    CD3DGlyphBank();
    ~CD3DGlyphBank();

    HRESULT Init(CD3DDeviceLevel1 *pDevice, CD3DResourceManager *pManager);
    void CollectGarbage();
    HRESULT AllocRect(UINT uWidth, UINT uHeight, BOOL fPersistent, CD3DGlyphTank **ppTank, POINT *pptLocation);
    HRESULT RectFillAlpha(CD3DGlyphTank *pTank, const POINT &ptLocation, const BYTE *pAlpha, const RECT &rcAlpha,
                          const RECT &rcSubGlyph);

    UINT GetMaxTankHeight() const { return m_uMaxTankHeight; }
    UINT GetSubGlyphWidthLimit() const { return m_uSubGlyphWidthLimit; }
    CGlyphPainterMemory *GetPainterMemory() { return &m_painterMemory; }

private:
    HRESULT CreateTank(UINT uHeight, BOOL fPersistent);
    void ReleaseStubs();
    void ReleaseLazyTanks();

public:
    CD3DDeviceLevel1 *m_pDevice;            // +0x00
    CD3DResourceManager *m_pManager;        // +0x08 the tanks' pool manager
    CD3DGlyphTank *m_pTanks;                // +0x10 the persistent tanks, newest first (linked through m_pNext)
    CD3DGlyphTank *m_pOneOffTank;           // +0x18 the tank of runs drawn once (replaced when too small)
    UINT m_uTankWidth;                      // +0x20 the device's maximum texture width, at most 2048
    UINT m_uMaxTankHeight;                  // +0x24 the device's maximum texture height, at most 256
    UINT m_uSubGlyphWidthLimit;             // +0x28 the tank width rounded down to a multiple of 3
    CGlyphPainterMemory m_painterMemory;    // +0x30 the glyph painters' scratch memory
    UINT m_cbUploadBuffer;                  // +0x70
    BYTE *m_pUploadBuffer;                  // +0x78 RectFillAlpha's staging (EnsureBufferSize)
};
static_assert(offsetof(CD3DGlyphBank, m_uTankWidth) == 0x20, "CD3DGlyphBank layout");
static_assert(offsetof(CD3DGlyphBank, m_painterMemory) == 0x30, "CD3DGlyphBank layout");
static_assert(offsetof(CD3DGlyphBank, m_pUploadBuffer) == 0x78, "CD3DGlyphBank layout");
static_assert(sizeof(CD3DGlyphBank) == 0x80, "CD3DGlyphBank layout");
