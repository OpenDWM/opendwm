#include "CThumbnailVisual.h"
#include "CDesktopManager.h"
#include "CDrawGeometryInstruction.h"
#include "CResource.h"
#include "CThumbnailData.h"
#include "CWindowList.h"
#include "Globals.h"
#include "ResourceHelper.h"

// 0x7FF72FC29F4 CThumbnailVisual::CThumbnailVisual
CThumbnailVisual::CThumbnailVisual()
{
    m_fVisible = true;
}

// 0x7FF72FC20AC CThumbnailVisual::~CThumbnailVisual
CThumbnailVisual::~CThumbnailVisual()
{
    ReleaseInterface(m_pSWR);
    ReleaseInterface(m_pBrush);
    ReleaseInterface(m_pSourceRect);
    ReleaseInterface(m_pDestRect);
    ReleaseInterface(m_pRenderSize);
    ReleaseInterface(m_pGeometry);
}

// 0x7FF72FC2A30 CThumbnailVisual::Initialize
HRESULT CThumbnailVisual::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CVisual::Initialize(pChannel);
    if (FAILED(hr))
        MilTrace(hr, 0x2E);
    return hr;
}

// 0x7FF72FC2A54 CThumbnailVisual::SetThumbnailData
void CThumbnailVisual::SetThumbnailData(CThumbnailData *pData)
{
    m_pData = pData;
}

// 0x7FF72FAB650 CTopLevelWindow3D::OnSWRInvalidated (the binary shares this body with CTopLevelWindow3D)
void CThumbnailVisual::OnSWRInvalidated(const CSecondaryWindowRepresentation *pSWR)
{
    UNREFERENCED_PARAMETER(pSWR);
    SetDirtyFlags(THUMBNAIL_DIRTY_SWR);
}

// 0x7FF72FC2A64 CThumbnailVisual::OnRootVisualChanged
void CThumbnailVisual::OnRootVisualChanged(const CSecondaryWindowRepresentation *pSWR)
{
    UNREFERENCED_PARAMETER(pSWR);
    ReleaseInterface(m_pBrush);
    SetDirtyFlags(THUMBNAIL_DIRTY_BRUSH);
}

// 0x7FF72FC2AA0 CThumbnailVisual::OnSizeChanged
// With DWM_TNP_RECTDESTINATION set, a registration that asked for it tells the destination window.
// PORT10: a shared thumbnail (docs/dcomp-plan.md D5a) tells it as 10240's does (udwm 0x1800131B0): only once the visual
// has its representation, so not for the size the representation first computes while it is made. 10240's shell answers
// the message by asking the size again (DwmpQueryWindowThumbnailSourceSize) and making the thumbnail anew, so a message
// for every new thumbnail had Alt+Tab unregister each one as soon as it was made, and show empty slots.
void CThumbnailVisual::OnSizeChanged(const CSecondaryWindowRepresentation *pSWR)
{
    UNREFERENCED_PARAMETER(pSWR);
    SetDirtyFlags(THUMBNAIL_DIRTY_SOURCERECT);
    if (m_pData->m_fShared && !m_pSWR)
        return;
    if (m_pData->m_fNotify && (m_pData->m_flagsSet & DWM_TNP_RECTDESTINATION))
        PostMessageW(m_pData->m_pDestWindow->m_hwnd, WM_DWMTHUMBNAILSIZECHANGED, m_pData->m_id.LowPart, 0);
}

// 0x7FF72FD9B70 CThumbnailVisual::OnSourceWindowClientMarginsChanged
void CThumbnailVisual::OnSourceWindowClientMarginsChanged()
{
    if (m_pData->m_fSourceClientAreaOnly)
        SetDirtyFlags(THUMBNAIL_DIRTY_SOURCERECT);
}

// 0x7FF72FD9B98 CThumbnailVisual::DoHitTest
// Thumbnails are not hit-tested.
bool CThumbnailVisual::DoHitTest(const POINT &pt, CVisual **ppHit, UINT *pTag)
{
    UNREFERENCED_PARAMETER(pt);
    *ppHit = nullptr;
    *pTag = 0;
    return false;
}

// 0x7FF72FC2C4C CThumbnailVisual::UpdateProperties
// flags: the DWM_TNP_* properties that changed (CThumbnailData::UpdateProperties).
HRESULT CThumbnailVisual::UpdateProperties(ULONG flags)
{
    HRESULT hr = S_OK;
    if (flags & DWM_TNP_RECTDESTINATION)
    {
        RECT rc;
        memcpy(&rc, &m_pData->m_rcDestination, sizeof(rc));
        POINT pt = { rc.left, rc.top };
        SetOffset(&pt);
        SIZE size;
        size.cx = rc.right - rc.left < 0 ? 0 : rc.right - rc.left;
        size.cy = rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top;
        hr = SetSize(&size);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x50);
            return hr;
        }
        SetDirtyFlags(THUMBNAIL_DIRTY_DESTRECT);
    }
    if (flags & DWM_TNP_RECTSOURCE)
        SetDirtyFlags(THUMBNAIL_DIRTY_SOURCERECT);
    if (flags & DWM_TNP_SOURCECLIENTAREAONLY)
    {
        ReleaseInterface(m_pBrush);
        ReleaseInterface(m_pSWR);
        SetDirtyFlags(THUMBNAIL_DIRTY_BRUSH);
    }
    if (flags & DWM_TNP_OPACITY)
        SetOpacity((double)m_pData->m_opacity / 255.0);
    if (flags & DWM_TNP_VISIBLE)
    {
        m_fVisible = m_pData->m_fVisible != 0;
        SetDirtyFlags(THUMBNAIL_DIRTY_BRUSH);
    }
    if (m_fVisible && !m_instructions.GetCount())
        SetDirtyFlags(THUMBNAIL_DIRTY_BRUSH);
    return hr;
}

// 0x7FF72FC2EDC CThumbnailVisual::UpdateSourceRect
// DWM_TNP_RECTSOURCE, else the whole window inside its margins. The shell window's coordinates are moved to the
// virtual screen's origin unless the registration came from inside dwm.
HRESULT CThumbnailVisual::UpdateSourceRect()
{
    HRESULT hr = S_OK;
    if (!m_pSourceRect)
        return hr;

    MILCMD_RECTRESOURCE cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.Type = MilCmdRectResource;
    if (m_pData->m_flagsSet & DWM_TNP_RECTSOURCE)
    {
        RECT rc;
        memcpy(&rc, &m_pData->m_rcSource, sizeof(rc));
        cmd.Value.X = (double)rc.left;
        cmd.Value.Y = (double)rc.top;
        cmd.Value.Width = (double)(rc.right - rc.left < 0 ? 0 : rc.right - rc.left);
        cmd.Value.Height = (double)(rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top);
    }
    else if (m_pSWR)
    {
        RECT rc = m_pSWR->GetRelativeWindowRect();
        if (!m_pData->m_fSourceFlag
            && m_pData->m_pSourceWindow->m_hwnd == CDesktopManager::s_pDesktopManagerInstance->m_pWindowList->m_hwndShell)
        {
            int dy = -GetSystemMetrics(SM_YVIRTUALSCREEN);
            OffsetRect(&rc, -GetSystemMetrics(SM_XVIRTUALSCREEN), dy);
        }
        cmd.Value.X = (double)rc.left;
        cmd.Value.Y = (double)rc.top;
        cmd.Value.Width = (double)(rc.right - rc.left < 0 ? 0 : rc.right - rc.left);
        cmd.Value.Height = (double)(rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top);
    }
    hr = m_pSourceRect->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x19E);
    return hr;
}

// 0x7FF72FC3380 CThumbnailVisual::ValidateVisual
// The destination rectangle is updated after the base validation, which sets the size.
HRESULT CThumbnailVisual::ValidateVisual()
{
    HRESULT hr = S_OK;
    if (m_dirtyFlags & THUMBNAIL_DIRTY_BRUSH)
    {
        hr = EnsureVisualBrush();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x89);
            return hr;
        }
        m_dirtyFlags &= ~THUMBNAIL_DIRTY_BRUSH;
    }
    if (m_dirtyFlags & THUMBNAIL_DIRTY_SWR)
    {
        if (m_pSWR)
        {
            hr = m_pSWR->Validate();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x95);
                return hr;
            }
        }
        m_dirtyFlags &= ~THUMBNAIL_DIRTY_SWR;
    }
    if (m_dirtyFlags & THUMBNAIL_DIRTY_SOURCERECT)
    {
        hr = UpdateSourceRect();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x9D);
            return hr;
        }
        m_dirtyFlags &= ~THUMBNAIL_DIRTY_SOURCERECT;
    }
    hr = CVisual::ValidateVisual();
    if (FAILED(hr))
    {
        MilTrace(hr, 0xA2);
        return hr;
    }
    if (m_dirtyFlags & THUMBNAIL_DIRTY_DESTRECT)
    {
        hr = UpdateDestinationRect();
        if (FAILED(hr))
            MilTrace(hr, 0xAB);
        else
            m_dirtyFlags &= ~THUMBNAIL_DIRTY_DESTRECT;
    }
    return hr;
}

// 0x7FF72FC3440 CThumbnailVisual::UpdateDestinationRect
// The brush fills the visual's size; the geometry is the visual clipped to the destination window's client area.
// PORT10: a shared thumbnail is not in its destination window, and its geometry is the whole visual, as 10240's
// (0x180013BB4, for a CDCompThumbnailData): the application's tree clips it.
HRESULT CThumbnailVisual::UpdateDestinationRect()
{
    HRESULT hr = S_OK;
    if (!m_pGeometry || !m_pDestRect || !m_pRenderSize)
        return hr;

    int cx = m_size.cx;
    int cy = m_size.cy;
    MilPointAndSizeL rcVisual = { 0, 0, cx, cy };
    MilPointAndSizeL rcClient = { 0, 0, 0, 0 };
    CWindowData *pDest = m_pData->m_pDestWindow;
    if (m_pData->m_fShared)
        rcClient = rcVisual;
    else if (pDest)
    {
        rcClient.X = -m_offset.x;
        rcClient.Y = -m_offset.y;
        int width = pDest->m_rcWindow.right - pDest->m_rcWindow.left;
        if (width < 0)
            width = 0;
        width = width - pDest->m_margClientRaw.cxRightWidth - pDest->m_margClientRaw.cxLeftWidth;
        rcClient.Width = width > 0 ? width : 0;
        int height = pDest->m_rcWindow.bottom - pDest->m_rcWindow.top;
        if (height < 0)
            height = 0;
        height = height - pDest->m_margClientRaw.cyBottomHeight - pDest->m_margClientRaw.cyTopHeight;
        rcClient.Height = height > 0 ? height : 0;
    }
    MilPointAndSizeL rcVisible;
    IntersectRectT(&rcVisible, &rcVisual, &rcClient);

    MILCMD_RECTRESOURCE rect;
    memset(&rect, 0, sizeof(rect));
    rect.Type = MilCmdRectResource;
    rect.Value.Width = (double)cx;
    rect.Value.Height = (double)cy;
    hr = m_pDestRect->Send(&rect, sizeof(rect));
    if (FAILED(hr))
    {
        MilTrace(hr, 0xE4);
        return hr;
    }

    CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
    MILCMD_SIZERESOURCE size;
    memset(&size, 0, sizeof(size));
    size.Type = MilCmdSizeResource;
    int cxMax = pDesk->m_pDesktopRenderTarget ? (int)pDesk->m_cxMaxTexture : 0;
    size.Value.Width = (double)(cx < cxMax ? cx : cxMax);
    int cyMax = pDesk->m_pDesktopRenderTarget ? (int)pDesk->m_cyMaxTexture : 0;
    size.Value.Height = (double)(cy < cyMax ? cy : cyMax);
    hr = m_pRenderSize->Send(&size, sizeof(size));
    if (FAILED(hr))
    {
        MilTrace(hr, 0xEC);
        return hr;
    }

    hr = ResourceHelper::CreateRectangleGeometry(rcVisible.X, rcVisible.Y, rcVisible.Width, rcVisible.Height,
                                                 &m_pGeometry);
    if (FAILED(hr))
        MilTrace(hr, 0xF6);
    return hr;
}

// 0x7FF72FC3710 CThumbnailVisual::EnsureVisualBrush
// A hidden thumbnail drops its instruction and its SWR; a visible one draws the SWR brush into its geometry.
HRESULT CThumbnailVisual::EnsureVisualBrush()
{
    HRESULT hr = S_OK;
    if (!m_fVisible)
    {
        hr = ClearInstructions();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x16B);
            return hr;
        }
        ReleaseInterface(m_pSWR);
        return hr;
    }

    hr = EnsureSecondaryWindowRepresentation(nullptr);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x13A);
        return hr;
    }
    if (!m_pBrush)
    {
        hr = m_pSWR->GetBrush(MilStretch::Uniform, &m_pSourceRect, &m_pDestRect, nullptr, &m_pRenderSize, &m_pBrush);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x145);
            return hr;
        }
        SetDirtyFlags(THUMBNAIL_DIRTY_SOURCERECT);
        SetDirtyFlags(THUMBNAIL_DIRTY_DESTRECT);
        hr = ClearInstructions();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x152);
            return hr;
        }
    }
    if (!m_instructions.GetCount() && m_pBrush)
    {
        if (!m_pGeometry)
        {
            hr = CResource::Create(TYPE_RECTANGLEGEOMETRY, GetChannel(), &m_pGeometry);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x15D);
                return hr;
            }
        }
        CDrawGeometryInstruction *pInstruction = nullptr;
        hr = CDrawGeometryInstruction::Create(m_pBrush, m_pGeometry, &pInstruction);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x164);
        }
        else
        {
            hr = AddInstruction(pInstruction);
            if (FAILED(hr))
                MilTrace(hr, 0x166);
        }
        if (pInstruction)
            pInstruction->Release();
    }
    return hr;
}

// 0x7FF72FC385C CThumbnailVisual::EnsureSecondaryWindowRepresentation
// A registration from inside dwm (fSourceFlag) always shows the live window, unresized.
HRESULT CThumbnailVisual::EnsureSecondaryWindowRepresentation(CSecondaryWindowRepresentation **ppSWR)
{
    HRESULT hr = S_OK;
    if (!m_pSWR)
    {
        UINT flags = SWRUsage::NotifyRootVisual;
        if (m_pData->m_fSourceFlag)
            flags |= SWRUsage::ForceLive | SWRUsage::NoDesktopResize;
        if (m_pData->m_fSourceClientAreaOnly)
            flags |= SWRUsage::ClientAreaOnly;
        hr = CSecondaryWindowRepresentation::Create(flags, this, m_pData->m_pSourceWindow, &m_pSWR);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x11E);
            return hr;
        }
    }
    if (ppSWR)
        *ppSWR = m_pSWR;
    return hr;
}
