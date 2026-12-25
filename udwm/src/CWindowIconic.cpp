#include "CWindowIconic.h"
#include "CBitmapSource.h"
#include "CCanvas.h"
#include "CClientArea.h"
#include "CDesktopManager.h"
#include "CIconicBitmapRegistry.h"
#include "CImage.h"
#include "CRectangleInstruction.h"
#include "CTimeline.h"
#include "CTopLevelWindow.h"
#include "CWindowData.h"
#include "CWindowSnapshot.h"
#include "Globals.h"
#include "platform/FrameMetrics.h"
#include <commctrl.h>

// 0x7FF72FBA3C4 / 0x7FF72FE1264: constructed and destroyed with the DLL.
CBitmapSourceArray CWindowIconic::s_rgpBitmapPendingImages;

// The spinner's period (seconds).
static const double c_spinnerDuration = 0.54;

// 0x7FF72FE4520 / 0x7FF72FE4530: the gradient behind an icon or the spinner (white to grey).
static const D3DCOLORVALUE c_crGradientStart = { 1.0f, 1.0f, 1.0f, 1.0f };
static const D3DCOLORVALUE c_crGradientEnd = { 0.6f, 0.6f, 0.6f, 1.0f };

static MIL_CHANNEL__ *Channel()
{
    return CDesktopManager::s_pDesktopManagerInstance->m_pChannel;
}

// 0x7FF72FB9A38 CWindowIconic::EnsureThemeStatics
HRESULT CWindowIconic::EnsureThemeStatics()
{
    HRESULT hr = CTopLevelWindow::CreateBitmapsFromAtlasImageStrip(
        CDesktopManager::s_pDesktopManagerInstance->m_hThemeDWM, 68, 18, nullptr, s_rgpBitmapPendingImages);
    if (FAILED(hr))
        MilTrace(hr, 0x31A);
    return hr;
}

// 0x7FF72FB5E64 CWindowIconic::CleanupThemeStatics
void CWindowIconic::CleanupThemeStatics()
{
    s_rgpBitmapPendingImages.ReleaseContents(true);
}

// 0x7FF72FDB2B8 CWindowIconic::CWindowIconic
CWindowIconic::CWindowIconic()
{
}

// 0x7FF72FDB338 CWindowIconic::~CWindowIconic
CWindowIconic::~CWindowIconic()
{
    CleanupAnimationResources();
    if (m_pTopLevel)
        m_pTopLevel->Release();
    if (m_pCanvas)
        m_pCanvas->Release();
    if (m_pClientArea)
        m_pClientArea->Release();
    if (m_pCentralImage)
        m_pCentralImage->Release();
    if (m_pBitmap)
        m_pBitmap->Release();
    if (m_pIconicData)
    {
        if (m_pIconicData->m_pTopLevel)
            m_pIconicData->m_pTopLevel->Release();
        FreeWindowData(m_pIconicData);
        m_pIconicData = nullptr;
    }
}

// 0x7FF72FDB440 CWindowIconic::Create
// On failure the registry forgets the window's iconic state.
HRESULT CWindowIconic::Create(CWindowData *pWindowData, CWindowIconic **ppIconic, bool fLivePreview)
{
    CWindowIconic *pIconic = HeapNew<CWindowIconic>();
    if (!pIconic)
    {
        MilTrace(E_OUTOFMEMORY, 0x3D);
        return E_OUTOFMEMORY;
    }
    pIconic->m_fLivePreview = fLivePreview;
    HRESULT hr = pIconic->Initialize(pWindowData);
    if (SUCCEEDED(hr))
    {
        *ppIconic = pIconic;
        return hr;
    }
    MilTrace(hr, 0x41);
    CDesktopManager::s_pDesktopManagerInstance->m_pIconicRegistry->IconicRepresentationDestroyed(pWindowData);
    pIconic->Release();
    return hr;
}

// 0x7FF72FDB51C CWindowIconic::Initialize
// The tree: frame (m_pTopLevel) -> client area -> canvas (gradient) -> image.
HRESULT CWindowIconic::Initialize(CWindowData *pWindowData)
{
    HRESULT hr;
    UINT line;
    IconicRepresentationType type;
    m_pSourceWindow = pWindowData;
    m_representationType = IconicRepresentationInvalid;
    m_pIconicData = HeapNew<CWindowData>();
    if (!m_pIconicData)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0x5E);
        return hr;
    }

    hr = CTopLevelWindow::Create(Channel(), &m_pTopLevel);
    if (FAILED(hr))
    {
        line = 99;
        goto Fail;
    }
    m_pIconicData->m_pTopLevel = m_pTopLevel;
    m_pTopLevel->AddRef();
    m_pIconicData->m_pIconic = this;
    m_pTopLevel->SetWindowData(m_pIconicData);
    m_pTopLevel->m_flags |= CTLW_ICONIC;
    m_pIconicData->m_hwnd = m_pSourceWindow->m_hwnd;
    m_pIconicData->m_hSprite = m_pSourceWindow->m_hSprite;
    m_pIconicData->m_flags1 |= WD1_DXCONTENT;

    hr = CCanvas::Create(Channel(), &m_pCanvas);
    if (FAILED(hr))
    {
        line = 127;
        goto Fail;
    }
    hr = CImage::Create(Channel(), &m_pCentralImage);
    if (FAILED(hr))
    {
        line = 128;
        goto Fail;
    }
    hr = m_pCanvas->AddChild(m_pCentralImage, true);
    if (FAILED(hr))
    {
        line = 129;
        goto Fail;
    }
    hr = CClientArea::Create(Channel(), 0u, &m_pClientArea);
    if (FAILED(hr))
    {
        line = 130;
        goto Fail;
    }
    hr = m_pClientArea->AddChild(m_pCanvas, true);
    if (FAILED(hr))
    {
        line = 131;
        goto Fail;
    }
    // The frame's client node is the client area's visual.
    m_pIconicData->m_hClientNode = GetHandle(m_pClientArea->GetVisualResource());

    CDesktopManager::s_pDesktopManagerInstance->m_pIconicRegistry->RegisterIconicRepresentation(this, &type);
    hr = SetRepresentationType(type, false);
    if (FAILED(hr))
    {
        line = 139;
        goto Fail;
    }
    hr = OnColorizationUpdated(false);
    if (FAILED(hr))
    {
        line = 140;
        goto Fail;
    }
    hr = OnAlphaUpdated(false);
    if (FAILED(hr))
    {
        line = 141;
        goto Fail;
    }
    hr = OnTitleUpdated(false);
    if (FAILED(hr))
    {
        line = 142;
        goto Fail;
    }
    hr = OnIconUpdated(false);
    if (FAILED(hr))
    {
        line = 143;
        goto Fail;
    }
    if (!m_fLivePreview)
    {
        hr = SetBitmap(m_pSourceWindow->m_pIconicBitmap, (m_pSourceWindow->m_flags2 & WD2_ICONIC_DISPLAYFRAME) != 0,
                       false);
        if (FAILED(hr))
        {
            line = 146;
            goto Fail;
        }
    }
    hr = LoadCentralImage();
    if (FAILED(hr))
    {
        line = 148;
        goto Fail;
    }
    hr = OnWindowStyleUpdated(false);
    if (FAILED(hr))
    {
        line = 149;
        goto Fail;
    }
    hr = UpdateSizeOrMargins(false);
    if (FAILED(hr))
    {
        line = 150;
        goto Fail;
    }
    if (m_fLivePreview)
        m_pTopLevel->ShowWindow(true);
    return hr;

Fail:
    MilTrace(hr, line);
    return hr;
}

// 0x7FF72FDB860 CWindowIconic::LoadCentralImage
// The image shows the window icon (32 x 32 IDI_APPLICATION without one), the current spinner frame, or the app's
// bitmap, at its own size.
HRESULT CWindowIconic::LoadCentralImage()
{
    HRESULT hr = S_OK;
    HICON hIcon = nullptr;
    bool fDestroyIcon = false;
    CBitmapSource *pBitmap = nullptr;

    switch (m_representationType)
    {
    case IconicRepresentationIcon:
        hIcon = (HICON)(ULONG_PTR)m_pIconicData->m_qwIconB;
        if (!hIcon)
            hIcon = (HICON)(ULONG_PTR)m_pIconicData->m_qwIconA;
        if (!hIcon)
        {
            LoadIconWithScaleDown(nullptr, IDI_APPLICATION, 32, 32, &hIcon);
            fDestroyIcon = true;
        }
        if (!hIcon)
            break;
        hr = CBitmapSource::Create(hIcon, Channel(), &pBitmap);
        if (FAILED(hr))
            MilTrace(hr, 0xC6);
        break;

    case IconicRepresentationWaiting:
    {
        // Not in the original: no frames (the theme lacks the strip) would read past the empty array.
        UINT cFrames = m_rgpFrames.GetCount();
        if (!cFrames)
            break;
        UINT index = m_pFrameTimeline->GetCurrentValue();
        if (index > cFrames - 1)
            index = cFrames - 1;
        pBitmap = m_rgpFrames[index];
        if (pBitmap)
            pBitmap->AddRef();
        break;
    }

    case IconicRepresentationBitmap:
        pBitmap = m_pBitmap;
        if (pBitmap)
            pBitmap->AddRef();
        break;

    default:
        return hr;
    }

    if (pBitmap && SUCCEEDED(hr))
    {
        SIZE size = { pBitmap->m_cx, pBitmap->m_cy };
        hr = m_pCentralImage->SetSize(&size);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xDE);
        }
        else
        {
            hr = m_pCentralImage->SetBitmapSource(pBitmap);
            if (FAILED(hr))
                MilTrace(hr, 0xDF);
        }
    }
    if (pBitmap)
        pBitmap->Release();
    if (fDestroyIcon)
        DestroyIcon(hIcon);
    return hr;
}

// 0x7FF72FDB9E8 CWindowIconic::UpdateClientArea
// The canvas fills the client area; an icon or spinner frame is centred on the gradient, a bitmap fills it.
HRESULT CWindowIconic::UpdateClientArea()
{
    const RECT &rcWindow = m_pIconicData->m_rcWindow;
    const MARGINS &client = m_pIconicData->m_margClientRaw;
    int cx = rcWindow.right - rcWindow.left;
    if (cx < 0)
        cx = 0;
    cx = cx - client.cxRightWidth - client.cxLeftWidth;
    if (cx < 0)
        cx = 0;
    int cy = rcWindow.bottom - rcWindow.top;
    if (cy < 0)
        cy = 0;
    cy = cy - client.cyBottomHeight - client.cyTopHeight;
    if (cy < 0)
        cy = 0;
    SIZE size = { cx, cy };
    HRESULT hr = m_pCanvas->SetSize(&size);
    if (FAILED(hr))
    {
        MilTrace(hr, 0xF9);
        return hr;
    }
    m_pCanvas->ClearInstructions();

    // PORT10: an immersive window's colour instead of the gradient, its logo centred on it (10240's
    // CImmersiveWindowIconic::_UpdateSolidFill 0x180071D14).
    bool fImmersive = HasImmersiveColor();
    if (((int)m_representationType >= 0 && (int)m_representationType <= IconicRepresentationWaiting)
        || (fImmersive && m_representationType == IconicRepresentationBitmap))
    {
        MilPointAndSizeD rect = { 0.0, 0.0, (double)cx, (double)cy };
        CRectangleInstruction *pRectangle = nullptr;
        hr = CRectangleInstruction::Create(Channel(), &pRectangle);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x107);
        }
        else
        {
            if (fImmersive)
            {
                COLORREF cr = m_pSourceWindow->m_crImmersiveIconic;
                D3DCOLORVALUE color = { GetRValue(cr) / 255.0f, GetGValue(cr) / 255.0f, GetBValue(cr) / 255.0f, 1.0f };
                hr = pRectangle->SetSolidFill(color, 1.0, nullptr);
            }
            else
            {
                hr = pRectangle->SetLinearGradientFill(false, c_crGradientStart, c_crGradientEnd, 1.0, nullptr);
            }
            if (FAILED(hr))
            {
                MilTrace(hr, 0x108);
            }
            else
            {
                pRectangle->SetRect(&rect);
                hr = m_pCanvas->AddInstruction(pRectangle);
                if (FAILED(hr))
                {
                    MilTrace(hr, 0x10B);
                }
                else
                {
                    // The original reads the height from an uninitialized stack slot without a bitmap.
                    CBitmapSource *pImageBitmap = m_pCentralImage->m_pBitmap;
                    int cxImage = pImageBitmap ? pImageBitmap->m_cx : 0;
                    int cyImage = pImageBitmap ? pImageBitmap->m_cy : 0;
                    m_pCentralImage->SetInsetFromParentLeft((cx - cxImage) / 2);
                    m_pCentralImage->SetInsetFromParentTop((cy - cyImage) / 2);
                }
            }
        }
        if (pRectangle)
            pRectangle->Release();
    }
    else if (m_representationType == IconicRepresentationBitmap)
    {
        m_pCentralImage->SetInsetFromParentLeft(0);
        m_pCentralImage->SetInsetFromParentTop(0);
    }
    return hr;
}

// 0x7FF72FDBBFC CWindowIconic::UpdateCloneSize
// The copy is laid out unscaled (DPI aware, scale 1) with the given rectangle and frame margins.
void CWindowIconic::UpdateCloneSize(const RECT &rc, const MARGINS &margins)
{
    CWindowData *pData = m_pIconicData;
    memcpy(pData->m_margClientScaled, &margins, sizeof(MARGINS));
    memcpy(&pData->m_margClientRaw, pData->m_margClientScaled, sizeof(MARGINS));
    pData->m_rcVisual = rc;
    pData->m_rcWindow = pData->m_rcVisual;
    pData->m_scaleY = 1.0f;
    pData->m_scaleX = 1.0f;
    pData->m_scaleXAligned = pData->m_scaleX;
    pData->m_scaleYAligned = pData->m_scaleY;
    pData->m_flags0 |= WD0_DPIAWARE;
}

// 0x7FF72FDBC7C CWindowIconic::UpdateSizeOrMargins
// A thumbnail iconic is the client size (the app's bitmap, or the ideal iconic thumbnail size) plus the frame of
// its style, at the window's position; the live-preview one covers the window's restore rectangle.
HRESULT CWindowIconic::UpdateSizeOrMargins(bool fNotify)
{
    HRESULT hr = S_OK;
    RECT rc = m_pSourceWindow->m_rcVisual;
    RECT rcOld = m_pIconicData->m_rcVisual;
    MARGINS marOld;
    memcpy(&marOld, m_pIconicData->m_margClientScaled, sizeof(marOld));
    RECT rcFrame = { 0, 0, 0, 0 };
    m_pIconicData->m_dpi.dpiFrame = m_pSourceWindow->m_dpi.dpiFrame;    // PORT10: the copy's frame; it is never scaled
    FrameMetrics::AdjustWindowRect(&rcFrame, m_pIconicData->m_dwStyle, 0, m_pIconicData->m_dpi.dpiFrame);
    MARGINS margins = { -rcFrame.left, rcFrame.right, -rcFrame.top, rcFrame.bottom };

    if (m_fLivePreview)
    {
        hr = GetWindowRectForLivePreview(&rc);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x161);
            return hr;
        }
    }
    else
    {
        SIZE ideal;
        DwmGetIdealIconicThumbnailSize(&ideal);
        SIZE size = ideal;
        // PORT10: an immersive window's logo is centred on its colour at the ideal size, as an icon is.
        if (m_representationType == IconicRepresentationBitmap && m_pBitmap && !HasImmersiveColor())
        {
            size.cx = m_pBitmap->m_cx;
            size.cy = m_pBitmap->m_cy;
        }
        rc.right = -rcFrame.left + rcFrame.right + rc.left + size.cx;
        rc.bottom = -rcFrame.top + rcFrame.bottom + rc.top + size.cy;
    }
    UpdateCloneSize(rc, margins);

    int cxOld = rcOld.right - rcOld.left < 0 ? 0 : rcOld.right - rcOld.left;
    int cxNew = rc.right - rc.left < 0 ? 0 : rc.right - rc.left;
    int cyOld = rcOld.bottom - rcOld.top < 0 ? 0 : rcOld.bottom - rcOld.top;
    int cyNew = rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top;
    bool fSizeChanged = cxOld != cxNew || cyOld != cyNew;
    bool fMoved = rcOld.left != rc.left || rcOld.top != rc.top;
    bool fMarginsChanged = memcmp(&margins, &marOld, sizeof(MARGINS)) != 0;

    if (fSizeChanged)
    {
        hr = m_pTopLevel->OnWindowSizeUpdated();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x16E);
            return hr;
        }
    }
    if (fMarginsChanged)
        m_pTopLevel->OnClientMarginsUpdated();
    if (fMoved)
        m_pTopLevel->OnOffsetUpdated();
    if (fSizeChanged || fMarginsChanged)
    {
        hr = UpdateClientArea();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x17D);
            return hr;
        }
        hr = m_pTopLevel->RenderRecursive();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x17E);
            return hr;
        }
        hr = m_pCanvas->RenderRecursive();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x17F);
            return hr;
        }
        if (fNotify)
            m_pSourceWindow->NotifySWROfMarginOrSizeChange(true, true);
    }
    return hr;
}

// 0x7FF72FDBF0C CWindowIconic::GetWindowRectForLivePreview
// The window's restore rectangle (its snapshot's, if it has one; an MDI child's owner's). An app bitmap is placed
// at the offset the app gave (in client coordinates of the window), with this frame around it.
HRESULT CWindowIconic::GetWindowRectForLivePreview(RECT *prc)
{
    HRESULT hr = S_OK;
    CWindowData *pWindow = nullptr;
    if (m_pSourceWindow->m_flags2 & WD2_HAS_ICONIC_BITMAP)
        pWindow = m_pSourceWindow->GetMDIOwner();
    if (!pWindow)
        pWindow = m_pSourceWindow;
    if (pWindow->m_pSnapshot)
    {
        pWindow = pWindow->m_pSnapshot->m_pData;
        *prc = pWindow->m_rcVisual;
    }
    else
    {
        hr = pWindow->GetWindowRestoreRect(prc, true);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1AE);
            return hr;
        }
    }
    if (m_representationType == IconicRepresentationBitmap && m_pBitmap)
    {
        POINT pt = CDesktopManager::s_pDesktopManagerInstance->m_pIconicRegistry->m_ptLivePreviewOffset;
        prc->left += (int)((float)pt.x * pWindow->m_scaleX + (float)pWindow->m_margClientScaled[0]);
        prc->top += (int)((float)pt.y * pWindow->m_scaleY + (float)pWindow->m_margClientScaled[2]);
        prc->right = prc->left + m_pBitmap->m_cx;
        prc->bottom = prc->top + m_pBitmap->m_cy;
        FrameMetrics::AdjustWindowRect(prc, m_pIconicData->m_dwStyle, 0, m_pSourceWindow->m_dpi.dpiFrame);
    }
    return hr;
}

// 0x7FF72FDC050 CWindowIconic::OnWindowSizeUpdated
HRESULT CWindowIconic::OnWindowSizeUpdated()
{
    return UpdateSizeOrMargins(false);
}

// 0x7FF72FDC060 CWindowIconic::OnColorizationUpdated
HRESULT CWindowIconic::OnColorizationUpdated(bool fRender)
{
    HRESULT hr = S_OK;
    m_pIconicData->m_flags1 = (BYTE)((m_pIconicData->m_flags1 & 0x7F) | (m_pSourceWindow->m_flags1 & 0x80));
    m_pTopLevel->OnColorizationUpdated();
    if (fRender)
    {
        hr = m_pTopLevel->RenderRecursive();
        if (FAILED(hr))
            MilTrace(hr, 0x1E4);
    }
    return hr;
}

// 0x7FF72FDC0DC CWindowIconic::OnWindowStyleUpdated
// The copy has the window's styles, always with a caption and its buttons (except around a bitmap without
// DWM_SIT_DISPLAYFRAME), never minimized, and maximized when the window restores to maximized.
HRESULT CWindowIconic::OnWindowStyleUpdated(bool fRender)
{
    HRESULT hr = S_OK;
    CWindowData *pData = m_pIconicData;
    pData->m_dwStyle = m_pSourceWindow->m_dwStyle;
    pData->m_dwExStyle = m_pSourceWindow->m_dwExStyle;
    pData->m_dwClsStyle = m_pSourceWindow->m_dwClsStyle;
    pData->m_flags0 |= WD0_NCRENDERING;
    pData->m_dwThemeAttributes = m_pSourceWindow->m_dwThemeAttributes;
    pData->m_flags0 = (BYTE)((pData->m_flags0 & ~WD0_FOREGROUND) | (m_pSourceWindow->m_flags0 & WD0_FOREGROUND));
    pData->m_flags1 = (BYTE)((pData->m_flags1 & ~WD1_IN_FLIP3D) | (m_pSourceWindow->m_flags1 & WD1_IN_FLIP3D));
    const DWORD c_captionStyles = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    pData->m_dwStyle &= ~c_captionStyles;
    if (m_representationType != IconicRepresentationBitmap || m_fDisplayFrame)
        pData->m_dwStyle |= c_captionStyles;
    pData->m_dwStyle &= ~WS_MINIMIZE;
    if (WasMaximized())
        pData->m_dwStyle |= WS_MAXIMIZE;
    m_pTopLevel->OnWindowStyleUpdated();
    if (fRender)
    {
        hr = m_pTopLevel->RenderRecursive();
        if (FAILED(hr))
            MilTrace(hr, 0x20F);
    }
    return hr;
}

// 0x7FF72FDC208 CWindowIconic::OnIconUpdated
HRESULT CWindowIconic::OnIconUpdated(bool fRender)
{
    HRESULT hr = S_OK;
    m_pIconicData->m_qwIconA = m_pSourceWindow->m_qwIconA;
    m_pIconicData->m_qwIconB = m_pSourceWindow->m_qwIconB;
    if (fRender && m_representationType == IconicRepresentationIcon)
    {
        hr = LoadCentralImage();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x223);
            return hr;
        }
        hr = UpdateClientArea();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x226);
            return hr;
        }
        hr = m_pCanvas->RenderRecursive();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x227);
            return hr;
        }
    }
    m_pTopLevel->OnIconUpdated();
    if (fRender)
    {
        hr = m_pTopLevel->RenderRecursive();
        if (FAILED(hr))
            MilTrace(hr, 0x22E);
    }
    return hr;
}

// 0x7FF72FDC2E4 CWindowIconic::SetBitmap
HRESULT CWindowIconic::SetBitmap(CBitmapSource *pBitmap, bool fDisplayFrame, bool fUpdate)
{
    HRESULT hr = S_OK;
    if (m_pBitmap)
        m_pBitmap->Release();
    m_pBitmap = pBitmap;
    if (pBitmap)
        pBitmap->AddRef();
    bool fFrameChanged = m_fDisplayFrame != fDisplayFrame;
    m_fDisplayFrame = fDisplayFrame;
    if (fUpdate && m_representationType == IconicRepresentationBitmap)
    {
        hr = LoadCentralImage();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x244);
            return hr;
        }
        if (fFrameChanged)
        {
            hr = OnWindowStyleUpdated(false);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x248);
                return hr;
            }
        }
        hr = UpdateSizeOrMargins(true);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x24D);
            return hr;
        }
        hr = m_pCanvas->RenderRecursive();
        if (FAILED(hr))
            MilTrace(hr, 0x24E);
    }
    return hr;
}

// 0x7FF72FDC3DC CWindowIconic::OnTitleUpdated
HRESULT CWindowIconic::OnTitleUpdated(bool fRender)
{
    HRESULT hr = S_OK;
    const WCHAR *pszTitle = m_pSourceWindow->m_pszTitle;
    int cch = 0;
    if (!pszTitle)
    {
        hr = E_INVALIDARG;
    }
    else
    {
        // StringCchLengthW(pszTitle, STRSAFE_MAX_CCH)
        size_t cchRemaining = 0x7FFFFFFF;
        const WCHAR *pch = pszTitle;
        while (cchRemaining && *pch)
        {
            pch++;
            cchRemaining--;
        }
        if (cchRemaining)
            cch = (int)(0x7FFFFFFF - cchRemaining);
        else
            hr = E_INVALIDARG;
    }
    if (FAILED(hr))
    {
        MilTrace(hr, 0x260);
        return hr;
    }
    hr = m_pIconicData->SetTitle(pszTitle, cch);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x262);
        return hr;
    }
    m_pTopLevel->OnTitleUpdated();
    if (fRender)
    {
        hr = m_pTopLevel->RenderRecursive();
        if (FAILED(hr))
            MilTrace(hr, 0x268);
    }
    return hr;
}

// 0x7FF72FDC4C0 CWindowIconic::OnSettingsUpdated
// The bool is not used: the frame is always rendered.
HRESULT CWindowIconic::OnSettingsUpdated(ULONG flags, bool fRender)
{
    UNREFERENCED_PARAMETER(fRender);
    m_pTopLevel->OnSettingsUpdated(flags);
    HRESULT hr = m_pTopLevel->RenderRecursive();
    if (FAILED(hr))
        MilTrace(hr, 0x27C);
    return hr;
}

// 0x7FF72FDC508 CWindowIconic::OnAlphaUpdated
HRESULT CWindowIconic::OnAlphaUpdated(bool fRender)
{
    HRESULT hr = S_OK;
    m_pIconicData->m_bSourceAlpha = m_pSourceWindow->m_bSourceAlpha;
    m_pTopLevel->OnSourceConstantAlphaUpdated();
    if (fRender)
    {
        hr = m_pTopLevel->RenderRecursive();
        if (FAILED(hr))
            MilTrace(hr, 0x290);
    }
    return hr;
}

// 0x7FF72FDC570 CWindowIconic::OnRepresentationTypeUpdated
HRESULT CWindowIconic::OnRepresentationTypeUpdated()
{
    IconicRepresentationType type;
    CDesktopManager::s_pDesktopManagerInstance->m_pIconicRegistry->RegisterIconicRepresentation(this, &type);
    HRESULT hr = SetRepresentationType(type, true);
    if (FAILED(hr))
        MilTrace(hr, 0x2A2);
    return hr;
}

// 0x7FF72FDC5CC CWindowIconic::SetRepresentationType
// Waiting starts the spinner (the frames, a 0.54 s timeline over them, and the frame's clock registration).
HRESULT CWindowIconic::SetRepresentationType(IconicRepresentationType type, bool fUpdate)
{
    HRESULT hr = S_OK;
    UINT line;
    IconicRepresentationType old = m_representationType;
    m_representationType = type;
    if (type == old)
        return hr;

    if (type == IconicRepresentationWaiting)
    {
        hr = m_rgpFrames.CopyAndAddRef(s_rgpBitmapPendingImages);
        if (FAILED(hr))
        {
            line = 697;
            goto Fail;
        }
        m_pFrameTimeline = HeapNew<CTimeline<unsigned int>>(c_spinnerDuration, 0u, m_rgpFrames.GetCount(), 0);
        if (!m_pFrameTimeline)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 0x2BB);
            return hr;
        }
        m_pTopLevel->StartIconicAnimation();
    }
    else if (old == IconicRepresentationWaiting)
    {
        CleanupAnimationResources();
    }

    if (fUpdate)
    {
        hr = OnWindowStyleUpdated(false);
        if (FAILED(hr))
        {
            line = 710;
            goto Fail;
        }
        hr = LoadCentralImage();
        if (FAILED(hr))
        {
            line = 711;
            goto Fail;
        }
        hr = UpdateSizeOrMargins(true);
        if (FAILED(hr))
        {
            line = 712;
            goto Fail;
        }
        hr = UpdateClientArea();
        if (FAILED(hr))
        {
            line = 713;
            goto Fail;
        }
        hr = m_pTopLevel->RenderRecursive();
        if (FAILED(hr))
        {
            line = 716;
            goto Fail;
        }
        hr = m_pCanvas->RenderRecursive();
        if (FAILED(hr))
        {
            line = 717;
            goto Fail;
        }
    }
    return hr;

Fail:
    MilTrace(hr, line);
    return hr;
}

// PORT10: not in the original. The source window is immersive and has its colour (CIconicBitmapRegistry): the live
// preview keeps Windows 7's look.
bool CWindowIconic::HasImmersiveColor() const
{
    return !m_fLivePreview && (m_pSourceWindow->m_flags4 & WD4_IMMERSIVE_ICONIC_COLOR);
}

// PORT10: not in the original. The shell gave the window's colour (CWindowList::SetIconicBitmapBackgroundColor).
HRESULT CWindowIconic::OnImmersiveColorUpdated()
{
    HRESULT hr = UpdateSizeOrMargins(true);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4F20);
        return hr;
    }
    hr = UpdateClientArea();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x4F21);
        return hr;
    }
    hr = m_pCanvas->RenderRecursive();
    if (FAILED(hr))
        MilTrace(hr, 0x4F22);
    return hr;
}

// 0x7FF72FDC75C CWindowIconic::WasMaximized
// Whether the window (an MDI child's owner) restores to maximized.
bool CWindowIconic::WasMaximized()
{
    CWindowData *pWindow = nullptr;
    if (m_pSourceWindow->m_flags2 & WD2_HAS_ICONIC_BITMAP)
        pWindow = m_pSourceWindow->GetMDIOwner();
    if (!pWindow)
        pWindow = m_pIconicData;
    WINDOWPLACEMENT placement;
    placement.length = sizeof(placement);
    if (GetWindowPlacement(pWindow->m_hwnd, &placement))
        return (placement.flags & WPF_RESTORETOMAXIMIZED) != 0;
    return false;
}

// 0x7FF72FDC7B8 CWindowIconic::CleanupAnimationResources
void CWindowIconic::CleanupAnimationResources()
{
    if (m_pTopLevel)    // not in the original: NULL when Initialize failed early
        m_pTopLevel->StopIconicAnimation();
    m_rgpFrames.ReleaseContents(true);
    ReleaseInterface(m_pFrameTimeline);
}

// 0x7FF72FDC7F4 CWindowIconic::OnGlobalTimeUpdated
// The spinner's clock tick (through the frame's registration): the next frame, and the timeline repeats.
HRESULT CWindowIconic::OnGlobalTimeUpdated()
{
    if (!m_pFrameTimeline)  // not in the original, which is only called while waiting
        return S_OK;
    UINT cFrames = m_rgpFrames.GetCount();
    if (cFrames)
    {
        UINT index = m_pFrameTimeline->GetCurrentValue();
        if (index > cFrames - 1)
            index = cFrames - 1;
        if (m_rgpFrames[index] != m_pCentralImage->m_pBitmap)
        {
            LoadCentralImage();
            m_pCanvas->RenderRecursive();
        }
    }
    if (m_pFrameTimeline->IsFinished())
        m_pFrameTimeline->Restart(c_spinnerDuration);
    return S_OK;
}
