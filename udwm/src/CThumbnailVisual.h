#pragma once

#include "CSecondaryWindowRepresentation.h"
#include "CVisual.h"

class CResource;
class CThumbnailData;

// The message a thumbnail's destination window gets when the source size changes (wParam = the thumbnail id's
// low DWORD). Undocumented; the name is a guess.
const UINT WM_DWMTHUMBNAILSIZECHANGED = 0x327;

// CThumbnailVisual::m_dirtyFlags bits (above CVisual's).
enum : DWORD
{
    THUMBNAIL_DIRTY_SWR = 0x80,             // validate the SWR
    THUMBNAIL_DIRTY_BRUSH = 0x1000,         // the brush and the drawing instruction
    THUMBNAIL_DIRTY_SOURCERECT = 0x2000,
    THUMBNAIL_DIRTY_DESTRECT = 0x4000,
};

// docs/CThumbnailVisual.md: the visual that draws one DwmRegisterThumbnail thumbnail: a rectangle filled with an
// SWR brush of the source window, clipped to the destination window's client area.
class CThumbnailVisual : public CVisual, public ISecondaryWindowRepresentationChangedListener
{
public:
    void SetThumbnailData(CThumbnailData *pData);
    HRESULT UpdateProperties(ULONG flags);
    HRESULT EnsureSecondaryWindowRepresentation(CSecondaryWindowRepresentation **ppSWR);
    void OnSourceWindowClientMarginsChanged();

    // CVisual
    HRESULT ValidateVisual() override;                                          // 3
    bool DoHitTest(const POINT &pt, CVisual **ppHit, UINT *pTag) override;     // 11

    // ISecondaryWindowRepresentationChangedListener
    void OnSWRInvalidated(const CSecondaryWindowRepresentation *pSWR) override;
    void OnSizeChanged(const CSecondaryWindowRepresentation *pSWR) override;
    void OnRootVisualChanged(const CSecondaryWindowRepresentation *pSWR) override;

    CThumbnailVisual();

protected:
    ~CThumbnailVisual() override;
    HRESULT Initialize(MIL_CHANNEL__ *const pChannel) override;                 // 1
    friend class CThumbnailData;

private:
    HRESULT UpdateSourceRect();
    HRESULT UpdateDestinationRect();
    HRESULT EnsureVisualBrush();

public:
    CThumbnailData *m_pData;            // +0xE8 not referenced
    CSecondaryWindowRepresentation *m_pSWR;  // +0xF0
    CResource *m_pBrush;                // +0xF8 the SWR's brush
    CResource *m_pSourceRect;           // +0x100 the part of the source window shown
    CResource *m_pDestRect;             // +0x108 the brush's destination: (0, 0, cx, cy)
    CResource *m_pRenderSize;           // +0x110 the cached image's size (clamped to the max texture size)
    CResource *m_pGeometry;             // +0x118 TYPE_RECTANGLEGEOMETRY: the visible part
    bool m_fVisible;                    // +0x120 DWM_TNP_VISIBLE (initially true)
};
static_assert(offsetof(CThumbnailVisual, m_pData) == 0xE8, "CThumbnailVisual layout");
static_assert(offsetof(CThumbnailVisual, m_pSourceRect) == 0x100, "CThumbnailVisual layout");
static_assert(offsetof(CThumbnailVisual, m_fVisible) == 0x120, "CThumbnailVisual layout");
static_assert(sizeof(CThumbnailVisual) == 0x128, "CThumbnailVisual layout");
