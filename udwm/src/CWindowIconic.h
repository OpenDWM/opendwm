#pragma once

#include "CBaseObject.h"
#include "CBitmapSourceArray.h"

class CBitmapSource;
class CCanvas;
class CClientArea;
class CImage;
class CTopLevelWindow;
class CWindowData;
template <typename T> class CTimeline;

// What an iconic representation shows (CIconicBitmapRegistry decides).
enum IconicRepresentationType : UINT
{
    IconicRepresentationIcon = 0,       // the window icon (IDI_APPLICATION without one)
    IconicRepresentationWaiting = 1,    // a spinner while the app is asked for its bitmap
    IconicRepresentationBitmap = 2,     // the app's bitmap (DwmSetIconicThumbnail / ...LivePreviewBitmap)
    IconicRepresentationInvalid = 3,    // set by Initialize so that the first SetRepresentationType applies
};

// docs/CWindowIconic.md: a window drawn without its content: a frame (a CTopLevelWindow over a private copy of the
// record) around the app's iconic bitmap, or the icon or a spinner on a gradient. Thumbnail iconics are sized to
// the ideal iconic thumbnail size; the live-preview one (Aero Peek) to the window's restore rectangle.
class CWindowIconic : public CBaseObject
{
public:
    static HRESULT Create(CWindowData *pWindowData, CWindowIconic **ppIconic, bool fLivePreview);
    static HRESULT EnsureThemeStatics();
    static void CleanupThemeStatics();

    HRESULT OnWindowSizeUpdated();
    HRESULT OnColorizationUpdated(bool fRender);
    HRESULT OnWindowStyleUpdated(bool fRender);
    HRESULT OnIconUpdated(bool fRender);
    HRESULT OnTitleUpdated(bool fRender);
    HRESULT OnSettingsUpdated(ULONG flags, bool fRender);
    HRESULT OnAlphaUpdated(bool fRender);
    HRESULT OnGlobalTimeUpdated();
    HRESULT OnRepresentationTypeUpdated();
    HRESULT SetRepresentationType(IconicRepresentationType type, bool fUpdate);
    HRESULT SetBitmap(CBitmapSource *pBitmap, bool fDisplayFrame, bool fUpdate);
    HRESULT OnImmersiveColorUpdated();      // PORT10
    void CleanupAnimationResources();

    static CBitmapSourceArray s_rgpBitmapPendingImages;     // 0x7FF72FEA220 the spinner's 18 frames

    CWindowIconic();

protected:
    ~CWindowIconic() override;

private:
    HRESULT Initialize(CWindowData *pWindowData);
    HRESULT LoadCentralImage();
    HRESULT UpdateClientArea();
    void UpdateCloneSize(const RECT &rc, const MARGINS &margins);
    HRESULT UpdateSizeOrMargins(bool fNotify);
    HRESULT GetWindowRectForLivePreview(RECT *prc);
    bool WasMaximized();
    bool HasImmersiveColor() const;         // PORT10

public:
    IconicRepresentationType m_representationType;  // +0x10
    bool m_fLivePreview;                // +0x14 the Aero Peek representation (CTopLevelWindow::GetLivePreviewVisual)
    bool m_fDisplayFrame;               // +0x15 DWM_SIT_DISPLAYFRAME of the bitmap
    CBitmapSource *m_pBitmap;           // +0x18 the app's bitmap (referenced)
    CBitmapSourceArray m_rgpFrames;     // +0x20 the spinner frames while waiting
    CTimeline<unsigned int> *m_pFrameTimeline;  // +0x40 frame index 0..18 over 0.54 s, repeated
    CWindowData *m_pSourceWindow;       // +0x48 not referenced
    CWindowData *m_pIconicData;         // +0x50 owned copy of the record, drawn by m_pTopLevel
    CTopLevelWindow *m_pTopLevel;       // +0x58 owned: the frame
    CImage *m_pCentralImage;            // +0x60 the bitmap, icon or spinner frame
    CCanvas *m_pCanvas;                 // +0x68 the gradient background; parent of the image
    CClientArea *m_pClientArea;         // +0x70 the frame's client area; parent of the canvas
};
static_assert(offsetof(CWindowIconic, m_pBitmap) == 0x18, "CWindowIconic layout");
static_assert(offsetof(CWindowIconic, m_rgpFrames) == 0x20, "CWindowIconic layout");
static_assert(offsetof(CWindowIconic, m_pSourceWindow) == 0x48, "CWindowIconic layout");
static_assert(offsetof(CWindowIconic, m_pIconicData) == 0x50, "CWindowIconic layout");
static_assert(offsetof(CWindowIconic, m_pClientArea) == 0x70, "CWindowIconic layout");
static_assert(sizeof(CWindowIconic) == 0x78, "CWindowIconic layout");
