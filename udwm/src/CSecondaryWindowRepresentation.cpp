#include "CSecondaryWindowRepresentation.h"
#include "CCachedVisualImageBrushResource.h"
#include "CCanvas.h"
#include "CDesktopManager.h"
#include "CDrawVisualTreeInstruction.h"
#include "CLivePreview.h"
#include "CResource.h"
#include "CTopLevelWindow.h"
#include "CVisual.h"
#include "CWindowIconic.h"
#include "D2DMath.h"
#include "Globals.h"
#include <math.h>

#pragma pack(push, 4)

// Opcode 127 header, followed by the four arrays (each may be empty).
struct MILCMD_MESHGEOMETRY3D
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT cbPositions;           // MilPoint3F
    UINT cbTextureCoordinates;  // MilPoint2D (doubles)
    UINT cbTriangleIndices;     // UINT
    UINT cbBlendColors;         // one ARGB DWORD per position
};
static_assert(sizeof(MILCMD_MESHGEOMETRY3D) == 0x18, "MILCMD_MESHGEOMETRY3D");

// Opcode 126.
struct MILCMD_GEOMETRYMODEL3D
{
    UINT Type;
    HMIL_RESOURCE Handle;
    HMIL_RESOURCE hTransform;
    HMIL_RESOURCE hGeometry;
    HMIL_RESOURCE hBrush;
};
static_assert(sizeof(MILCMD_GEOMETRYMODEL3D) == 0x14, "MILCMD_GEOMETRYMODEL3D");

// Opcode 124 header, followed by the children's handles.
struct MILCMD_MODEL3DGROUP
{
    UINT Type;
    HMIL_RESOURCE Handle;
    HMIL_RESOURCE hTransform;
    UINT cbChildren;
};
static_assert(sizeof(MILCMD_MODEL3DGROUP) == 0x10, "MILCMD_MODEL3DGROUP");

// Opcode 130.
struct MILCMD_MATRIXTRANSFORM3D
{
    UINT Type;
    HMIL_RESOURCE Handle;
    D2DMatrix Matrix;
};
static_assert(sizeof(MILCMD_MATRIXTRANSFORM3D) == 0x48, "MILCMD_MATRIXTRANSFORM3D");

#pragma pack(pop)

// 0x7FF72FE4368: the zero margins of a window drawn without a frame (the desktop window, a client area).
static const MARGINS c_marZero = { 0, 0, 0, 0 };

// The relative change test of SetOpacity / OnSourceConstantAlphaUpdated: |(value - stored) / stored| in single
// precision, dividing by 1 when the stored value is 0.
static bool ChangedSignificantly(double stored, double value)
{
    float flStored = (float)stored;
    float divisor = flStored == 0.0f ? CLivePreview::ms_opacityGlassSheet : flStored;
    return fabsf(((float)value - flStored) / divisor) >= c_flTimelineEpsilon;
}

// 0x7FF72FAD7F8 CSecondaryWindowRepresentation::CSecondaryWindowRepresentation
CSecondaryWindowRepresentation::CSecondaryWindowRepresentation()
{
    m_rep.m_pWindowData = nullptr;
    m_rep.m_type = WindowRepresentationNone;
    m_opacity = 1.0;
    m_sourceAlpha = 1.0;
}

// 0x7FF72FAD8B0 CSecondaryWindowRepresentation::Create
HRESULT CSecondaryWindowRepresentation::Create(UINT flags, ISecondaryWindowRepresentationChangedListener *pListener,
                                               CWindowData *pWindowData, CSecondaryWindowRepresentation **ppSWR)
{
    CSecondaryWindowRepresentation *pSWR = HeapNew<CSecondaryWindowRepresentation>();
    if (!pSWR)
    {
        MilTrace(E_OUTOFMEMORY, 0x58);
        return E_OUTOFMEMORY;
    }
    HRESULT hr = pSWR->Initialize(flags, pListener, pWindowData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x5A);
        pSWR->Release();
        return hr;
    }
    *ppSWR = pSWR;
    return hr;
}

// 0x7FF72FAD948 CSecondaryWindowRepresentation::Initialize
HRESULT CSecondaryWindowRepresentation::Initialize(UINT flags, ISecondaryWindowRepresentationChangedListener *pListener,
                                                   CWindowData *pWindowData)
{
    m_flags = flags;
    m_pWindowData = pWindowData;
    m_pListener = pListener;
    HRESULT hr;
    if (flags & SWRUsage::OwnedWindow)
    {
        hr = EnsureOwnedWindowVisual();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x7A);
            return hr;
        }
    }
    hr = m_pWindowData->AddSecondaryWindowRepresentationToPrimary(this);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x7D);
        return hr;
    }
    hr = OnRepresentationUpdated();
    if (FAILED(hr))
        MilTrace(hr, 0x84);
    return hr;
}

// 0x7FF72FACE2C CSecondaryWindowRepresentation::~CSecondaryWindowRepresentation
CSecondaryWindowRepresentation::~CSecondaryWindowRepresentation()
{
    ReleaseAllResources();
    if (m_pModel3DGroup)
        m_pModel3DGroup->Release();
    if (m_pTransform3D)
        m_pTransform3D->Release();
    if (m_pOpacity)
        m_pOpacity->Release();
    for (UINT i = m_owned.GetCount(); i; )
        RemoveOwnedWindowRepresentation(--i);
    m_pWindowData->RemoveSecondaryWindowRepresentation(this);
    if (m_pRootVisual)
        m_pRootVisual->Release();
}

// 0x7FF72FAE0F4 CSecondaryWindowRepresentation::GetChannel
MIL_CHANNEL__ *CSecondaryWindowRepresentation::GetChannel()
{
    return CDesktopManager::s_pDesktopManagerInstance->m_pChannel;
}

// 0x7FF72FAB558 CSecondaryWindowRepresentation::SetDirtyFlags
// A new bit is reported to the listener (a parent SWR then marks its children dirty).
void CSecondaryWindowRepresentation::SetDirtyFlags(DWORD flags)
{
    if ((flags & m_dirty) != flags)
    {
        m_dirty |= flags;
        m_pListener->OnSWRInvalidated(this);
    }
}

// 0x7FF72FC4668 CSecondaryWindowRepresentation::OnSWRInvalidated
void CSecondaryWindowRepresentation::OnSWRInvalidated(const CSecondaryWindowRepresentation *pSWR)
{
    UNREFERENCED_PARAMETER(pSWR);
    SetDirtyFlags(SWR_DIRTY_CHILDREN);
}

// PORT10: not in the original. A transition's snapshot (an exit's, CTransitionScheduler::WindowTransition) is drawn as
// it was when it was taken: its application may empty its content at once, as the Action Center does when it closes.
// 10240 renders the image of its CTransitionWindowSnapshot at once and keeps it (CTransitionWindowSnapshot::
// _EnsureCVIResource 0x1800112F8, command 0x9A; dwmcore CCachedVisualImage::Snapshot).
bool CSecondaryWindowRepresentation::IsTransitionSnapshot() const
{
    return m_rep.m_type == WindowRepresentationSnapshot && m_rep.m_pWindowData &&
           (m_rep.m_pWindowData->m_transitionFlags & WDT_SNAPSHOT);
}

// 0x7FF72FAB480 CSecondaryWindowRepresentation::ReleaseAllResources
void CSecondaryWindowRepresentation::ReleaseAllResources()
{
    for (int i = 0; i < PartCount; i++)
        ReleaseResources(i);
}

// 0x7FF72FAB4B4 CSecondaryWindowRepresentation::ReleaseResources
void CSecondaryWindowRepresentation::ReleaseResources(int part)
{
    Part &p = m_parts[part];
    ReleaseInterface(p.pBrush);
    ReleaseInterface(p.pSourceRect);
    ReleaseInterface(p.pModel);
    ReleaseInterface(p.pMesh);
    ReleaseInterface(p.pSnapshotImage);
    ReleaseInterface(p.pRenderSize);
    p.fValid = false;
}

// 0x7FF72FAB58C CSecondaryWindowRepresentation::Validate
HRESULT CSecondaryWindowRepresentation::Validate()
{
    HRESULT hr = S_OK;
    if (m_dirty & SWR_DIRTY_ROOTVISUAL)
    {
        if (m_pRootVisual)
        {
            hr = UpdateOwnedWindowVisualTreeRootVisual();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x232);
                return hr;
            }
        }
        m_dirty &= ~SWR_DIRTY_ROOTVISUAL;
    }
    if (m_dirty & SWR_DIRTY_MODEL)
    {
        hr = UpdateModel3D();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x23A);
            return hr;
        }
        m_dirty &= ~SWR_DIRTY_MODEL;
    }
    if (m_dirty & SWR_DIRTY_ALPHA)
    {
        hr = UpdateAlpha();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x241);
            return hr;
        }
        m_dirty &= ~SWR_DIRTY_ALPHA;
    }
    if (m_pRootVisual)
    {
        hr = m_pRootVisual->RenderRecursive();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x24A);
            return hr;
        }
    }
    m_dirty &= ~SWR_DIRTY_RENDER;
    if (m_dirty & SWR_DIRTY_CHILDREN)
    {
        for (UINT i = 0; i < m_owned.GetCount(); i++)
        {
            hr = m_owned[i]->Validate();
            if (FAILED(hr))
            {
                MilTrace(hr, 0x256);
                return hr;
            }
        }
        m_dirty &= ~SWR_DIRTY_CHILDREN;
    }
    return hr;
}

// 0x7FF72FAB620 CSecondaryWindowRepresentation::GetRelativeWindowRect
// The window inside its margins, in window coordinates.
RECT CSecondaryWindowRepresentation::GetRelativeWindowRect() const
{
    RECT rc;
    rc.left = m_margins.cxLeftWidth;
    rc.top = m_margins.cyTopHeight;
    rc.right = m_size.cx - m_margins.cxRightWidth;
    rc.bottom = m_size.cy - m_margins.cyBottomHeight;
    return rc;
}

// 0x7FF72FD99C8 CSecondaryWindowRepresentation::GetSourceOffset
POINT CSecondaryWindowRepresentation::GetSourceOffset() const
{
    CWindowData *pRepresentation = m_rep.GetRepresentationWindowData();
    POINT pt = { pRepresentation->m_rcVisual.left, pRepresentation->m_rcVisual.top };
    return pt;
}

// 0x7FF72FD99F4 CSecondaryWindowRepresentation::GetThumbnailType
// An iconic representation reports what the CWindowIconic shows (IconicRepresentationType 1 / 2).
THUMBNAIL_TYPE CSecondaryWindowRepresentation::GetThumbnailType() const
{
    switch (m_rep.m_type)
    {
    case WindowRepresentationLive:
        return THUMBNAIL_TYPE_LIVE;
    case WindowRepresentationSnapshot:
        return THUMBNAIL_TYPE_SNAPSHOT;
    case WindowRepresentationIconic:
        switch (m_rep.m_pWindowData->m_pIconic->m_representationType)
        {
        case IconicRepresentationWaiting:
            return THUMBNAIL_TYPE_ICONIC_PENDING;
        case IconicRepresentationBitmap:
            return THUMBNAIL_TYPE_ICONIC_BITMAP;
        }
        break;
    default:
        break;
    }
    return THUMBNAIL_TYPE_ICON;
}

// 0x7FF72FABB90 CSecondaryWindowRepresentation::UpdateAlpha
HRESULT CSecondaryWindowRepresentation::UpdateAlpha()
{
    HRESULT hr = S_OK;
    if (m_flags & SWRUsage::Model3D)
    {
        if (m_pOpacity)
        {
            MILCMD_DOUBLERESOURCE cmd = {};
            cmd.Type = MilCmdDoubleResource;
            cmd.Value = m_sourceAlpha * m_opacity;
            hr = m_pOpacity->Send(&cmd, sizeof(cmd));
            if (FAILED(hr))
                MilTrace(hr, 0x2F7);
        }
    }
    else if ((m_flags & SWRUsage::OwnedWindow) && m_pRootVisual)
    {
        m_pRootVisual->SetOpacity(m_sourceAlpha * m_opacity);
    }
    return hr;
}

// 0x7FF72FABC10 CSecondaryWindowRepresentation::SetTransform3D
HRESULT CSecondaryWindowRepresentation::SetTransform3D(const D2DMatrix &matrix)
{
    HRESULT hr = S_OK;
    if (m_pTransform3D)
    {
        MILCMD_MATRIXTRANSFORM3D cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.Type = MilCmdMatrixTransform3D;
        cmd.Matrix = matrix;
        hr = m_pTransform3D->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 0x317);
    }
    return hr;
}

// 0x7FF72FAC5B8 CSecondaryWindowRepresentation::SetOpacity
HRESULT CSecondaryWindowRepresentation::SetOpacity(double opacity)
{
    if (ChangedSignificantly(m_opacity, opacity))
    {
        m_opacity = opacity;
        SetDirtyFlags(SWR_DIRTY_ALPHA);
    }
    return S_OK;
}

// 0x7FF72FADA44 CSecondaryWindowRepresentation::OnSourceConstantAlphaUpdated
HRESULT CSecondaryWindowRepresentation::OnSourceConstantAlphaUpdated()
{
    double alpha = (double)m_rep.GetRepresentationWindowData()->m_bSourceAlpha / 255.0;
    if (ChangedSignificantly(m_sourceAlpha, alpha))
    {
        m_sourceAlpha = alpha;
        SetDirtyFlags(SWR_DIRTY_ALPHA);
    }
    return S_OK;
}

// 0x7FF72FAC7A8 CSecondaryWindowRepresentation::GetModel3D
// The first call creates the model group with its transform and opacity; the parts follow on Validate.
HRESULT CSecondaryWindowRepresentation::GetModel3D(CResource **ppModel)
{
    HRESULT hr = S_OK;
    if (!m_pModel3DGroup)
    {
        hr = CResource::Create(TYPE_MODEL3DGROUP, GetChannel(), &m_pModel3DGroup);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x32C);
            return hr;
        }
        hr = CResource::Create(TYPE_MATRIXTRANSFORM3D, GetChannel(), &m_pTransform3D);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x32D);
            return hr;
        }
        hr = CResource::Create(TYPE_DOUBLERESOURCE, GetChannel(), &m_pOpacity);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x32E);
            return hr;
        }
        SetDirtyFlags(SWR_DIRTY_MODEL);
        SetDirtyFlags(SWR_DIRTY_ALPHA);
    }
    *ppModel = m_pModel3DGroup;
    if (m_pModel3DGroup)
        m_pModel3DGroup->AddRef();
    return hr;
}

// 0x7FF72FAD4F4 CSecondaryWindowRepresentation::OnRepresentationUpdated
// Picks the ideal representation again. A change moves the SWR to the new record and drops the parts.
HRESULT CSecondaryWindowRepresentation::OnRepresentationUpdated()
{
    HRESULT hr = S_OK;
    CWindowRepresentation old = m_rep;
    bool fWasGdiClientBrush = m_fGdiClientBrush;
    m_pWindowData->GetIdealWindowRepresentation((m_flags & SWRUsage::ForceLive) != 0, &m_rep);

    bool fChanged = false;
    if (old.m_pWindowData != m_rep.m_pWindowData || old.m_type != m_rep.m_type)
    {
        ReleaseAllResources();
        fChanged = true;
        hr = m_pWindowData->ChangeSecondaryWindowRepresentation(this, &old);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x15A);
            return hr;
        }
        hr = OnSourceConstantAlphaUpdated();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x15B);
            return hr;
        }
    }

    bool fGdiClientBrush = m_rep.GetRepresentationWindowData()->IsSimpleClientArea() && !m_pRootVisual;
    m_fGdiClientBrush = fGdiClientBrush;
    if (!fChanged)
    {
        if (!fWasGdiClientBrush && !fGdiClientBrush)
            return hr;
        ReleaseInterface(m_parts[PartClient].pBrush);
    }

    if (m_flags & SWRUsage::Model3D)
        SetDirtyFlags(SWR_DIRTY_MODEL);
    if (m_flags & SWRUsage::NotifyRootVisual)
        m_pListener->OnRootVisualChanged(this);
    SetDirtyFlags(SWR_DIRTY_ROOTVISUAL);
    CTopLevelWindow *pTopLevel = m_rep.GetRepresentationWindowData()->m_pTopLevel;
    if (pTopLevel)
        pTopLevel->PropagateDirtyChildren();
    OnMarginsOrSizeUpdated();
    return hr;
}

// 0x7FF72FAD648 CSecondaryWindowRepresentation::OnMarginsOrSizeUpdated
// The size and margins of the mirrored window; the listener hears about a change.
void CSecondaryWindowRepresentation::OnMarginsOrSizeUpdated()
{
    CWindowData *pRepresentation = m_rep.GetRepresentationWindowData();
    CTopLevelWindow *pTopLevel = pRepresentation->m_pTopLevel;
    if (!pTopLevel)
        return;

    SIZE size;
    const MARGINS *pMargins;
    MARGINS margins;
    RECT rc;
    if (!(m_flags & SWRUsage::NoDesktopResize) && CDesktopManager::AdjustDesktopWindowSize(pRepresentation->m_hwnd, &rc))
    {
        size.cx = rc.right - rc.left < 0 ? 0 : rc.right - rc.left;
        size.cy = rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top;
        pMargins = &c_marZero;
    }
    else
    {
        const RECT &rcVisual = pRepresentation->m_rcVisual;
        size.cx = rcVisual.right - rcVisual.left < 0 ? 0 : rcVisual.right - rcVisual.left;
        size.cy = rcVisual.bottom - rcVisual.top < 0 ? 0 : rcVisual.bottom - rcVisual.top;
        if (m_flags & SWRUsage::ClientAreaOnly)
        {
            if (m_pRootVisual)
            {
                pMargins = (const MARGINS *)pRepresentation->m_margClientScaled;
            }
            else
            {
                const RECT &rcWindow = pRepresentation->m_rcWindow;
                const MARGINS &client = pRepresentation->m_margClientRaw;
                int cx = rcWindow.right - rcWindow.left < 0 ? 0 : rcWindow.right - rcWindow.left;
                int cy = rcWindow.bottom - rcWindow.top < 0 ? 0 : rcWindow.bottom - rcWindow.top;
                size.cx = cx - (client.cxLeftWidth + client.cxRightWidth);
                size.cy = cy - (client.cyTopHeight + client.cyBottomHeight);
                pMargins = &c_marZero;
            }
        }
        else if (!(m_flags & SWRUsage::WithoutShadow))
        {
            pMargins = &pTopLevel->m_marOutside;
        }
        else
        {
            margins.cxLeftWidth = pTopLevel->m_marOutside.cxLeftWidth - pTopLevel->m_partSizes[0];
            margins.cxRightWidth = pTopLevel->m_marOutside.cxRightWidth - pTopLevel->m_partSizes[1];
            margins.cyTopHeight = pTopLevel->m_marOutside.cyTopHeight - pTopLevel->m_partSizes[2];
            margins.cyBottomHeight = pTopLevel->m_marOutside.cyBottomHeight - pTopLevel->m_partSizes[3];
            pMargins = &margins;
        }
    }

    if (size.cx != m_size.cx || size.cy != m_size.cy || memcmp(&m_margins, pMargins, sizeof(MARGINS))
        || memcmp(&m_marGlass, &pTopLevel->m_marGlass, sizeof(MARGINS)))
    {
        m_size = size;
        m_margins = *pMargins;
        m_marGlass = pTopLevel->m_marGlass;
        m_pListener->OnSizeChanged(this);
        if (m_flags & SWRUsage::Model3D)
            SetDirtyFlags(SWR_DIRTY_MODEL);
    }
}

// 0x7FF72FC40B0 CSecondaryWindowRepresentation::OnWindowOffsetUpdated
// Owned windows' visuals sit at their offset from the owner.
void CSecondaryWindowRepresentation::OnWindowOffsetUpdated()
{
    for (UINT i = 0; i < m_owned.GetCount(); i++)
    {
        CSecondaryWindowRepresentation *pChild = m_owned[i];
        if (pChild->m_pRootVisual)
        {
            POINT pt = pChild->m_pWindowData->GetOffsetToOwner();
            pChild->m_pRootVisual->SetOffset(&pt);
        }
    }
    if (m_pRootVisual)
    {
        POINT pt = m_pWindowData->GetOffsetToOwner();
        m_pRootVisual->SetOffset(&pt);
        if (m_pRootVisual->GetDirtyFlags())
            SetDirtyFlags(SWR_DIRTY_RENDER);
    }
}

// 0x7FF72FADC70 CSecondaryWindowRepresentation::GetBrush
// An image brush over a cached image of the window's visual. Each optional resource is created when its slot
// is empty: the source rect and render size of the cached image, the brush's destination rect and opacity.
// PORT10: ppImage (not in the original) also gives the cached image, for a snapshot command.
HRESULT CSecondaryWindowRepresentation::GetBrush(MilStretch::Enum stretch, CResource **ppSourceRect,
                                                 CResource **ppDestRect, CResource **ppOpacity,
                                                 CResource **ppRenderSize, CResource **ppBrush,
                                                 CResource **ppImage)
{
    HRESULT hr = S_OK;
    CResource *pSourceRect = nullptr;
    CResource *pDestRect = nullptr;
    CResource *pOpacity = nullptr;
    CResource *pRenderSize = nullptr;
    CResource *pImage = nullptr;
    CCachedVisualImageBrushResource *pBrush = nullptr;

    if (ppSourceRect)
    {
        pSourceRect = *ppSourceRect;
        if (pSourceRect)
        {
            pSourceRect->AddRef();
        }
        else
        {
            hr = CResource::Create(TYPE_RECTRESOURCE, GetChannel(), &pSourceRect);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x374);
                goto Cleanup;
            }
        }
    }
    if (ppDestRect)
    {
        pDestRect = *ppDestRect;
        if (pDestRect)
        {
            pDestRect->AddRef();
        }
        else
        {
            hr = CResource::Create(TYPE_RECTRESOURCE, GetChannel(), &pDestRect);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x37E);
                goto Cleanup;
            }
        }
    }
    if (ppOpacity)
    {
        pOpacity = *ppOpacity;
        if (pOpacity)
        {
            pOpacity->AddRef();
        }
        else
        {
            hr = CResource::Create(TYPE_DOUBLERESOURCE, GetChannel(), &pOpacity);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x388);
                goto Cleanup;
            }
        }
    }
    if (ppRenderSize)
    {
        pRenderSize = *ppRenderSize;
        if (pRenderSize)
        {
            pRenderSize->AddRef();
        }
        else
        {
            hr = CResource::Create(TYPE_SIZERESOURCE, GetChannel(), &pRenderSize);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x392);
                goto Cleanup;
            }
        }
    }

    hr = CResource::Create(TYPE_CACHEDVISUALIMAGE, GetChannel(), &pImage);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x396);
        goto Cleanup;
    }
    {
        MILCMD_CACHEDVISUALIMAGE cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.Type = MilCmdCachedVisualImage;
        cmd.hRenderSizeAnimations = GetHandle(pRenderSize);
        if (pSourceRect)
        {
            cmd.hViewBoxAnimations = pSourceRect->GetHandle();
        }
        else
        {
            cmd.ViewBox.Width = 1.0;
            cmd.ViewBox.Height = 1.0;
            cmd.ViewBoxUnits = 1;
        }

        // The mirrored visual: the owned-window root, else the window's content (or its client area).
        CVisual *pVisual = m_pRootVisual;
        if (!pVisual)
        {
            CTopLevelWindow *pTopLevel = m_rep.GetRepresentationWindowData()->m_pTopLevel;
            if (pTopLevel)
                pVisual = (m_flags & SWRUsage::ClientAreaOnly) ? (CVisual *)pTopLevel->m_pNCParent
                                                               : (CVisual *)pTopLevel->m_pContentVisual;
        }
        cmd.hVisual = pVisual ? GetHandle(pVisual->GetVisualResource()) : 0;
        hr = pImage->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x3C2);
            goto Cleanup;
        }
    }

    hr = CCachedVisualImageBrushResource::Create(TYPE_IMAGEBRUSH, GetChannel(), &pBrush);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x3C5);
        goto Cleanup;
    }
    {
        MILCMD_IMAGEBRUSH cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.Type = MilCmdImageBrush;
        cmd.Opacity = 1.0;
        cmd.hOpacityAnimations = GetHandle(pOpacity);
        if (pDestRect)
        {
            cmd.hViewportAnimations = pDestRect->GetHandle();
        }
        else
        {
            cmd.Viewport.Width = 1.0;
            cmd.Viewport.Height = 1.0;
            cmd.ViewportUnits = BrushMappingModeRelativeToBoundingBox;
        }
        cmd.Viewbox.Width = 1.0;
        cmd.Viewbox.Height = 1.0;
        cmd.ViewboxUnits = BrushMappingModeRelativeToBoundingBox;
        cmd.Stretch = stretch;
        cmd.hImageSource = pImage->GetHandle();
        hr = pBrush->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x3F5);
            goto Cleanup;
        }
    }

    ReplaceInterface(*ppBrush, (CResource *)pBrush);
    if (ppSourceRect)
        ReplaceInterface(*ppSourceRect, pSourceRect);
    if (ppDestRect)
        ReplaceInterface(*ppDestRect, pDestRect);
    if (ppOpacity)
        ReplaceInterface(*ppOpacity, pOpacity);
    if (ppRenderSize)
        ReplaceInterface(*ppRenderSize, pRenderSize);
    if (ppImage)
        ReplaceInterface(*ppImage, pImage);

Cleanup:
    if (pBrush)
        pBrush->Release();
    if (pSourceRect)
        pSourceRect->Release();
    if (pDestRect)
        pDestRect->Release();
    if (pRenderSize)
        pRenderSize->Release();
    if (pOpacity)
        pOpacity->Release();
    if (pImage)
        pImage->Release();
    return hr;
}

// 0x7FF72FAE108 CSecondaryWindowRepresentation::EnsureBrush
// A simple client area is drawn from the GDI surface; every other part from the cached image of the window.
HRESULT CSecondaryWindowRepresentation::EnsureBrush(int part)
{
    HRESULT hr = S_OK;
    Part &p = m_parts[part];
    if (part == PartClient && m_fGdiClientBrush)
    {
        hr = m_rep.GetRepresentationWindowData()->CreateOrUpdateGDIClientAreaBrush(m_pOpacity, &p.pBrush);
        if (FAILED(hr))
            MilTrace(hr, 0x467);
    }
    else if (!p.pBrush)
    {
        // PORT10: a transition snapshot's image waits for its part's size (UpdatePart).
        hr = GetBrush(MilStretch::Fill, &p.pSourceRect, nullptr, m_pOpacity ? &m_pOpacity : nullptr, &p.pRenderSize,
                      &p.pBrush, IsTransitionSnapshot() ? &p.pSnapshotImage : nullptr);
        if (FAILED(hr))
            MilTrace(hr, 0x472);
    }
    return hr;
}

// 0x7FF72FAE1E0 CSecondaryWindowRepresentation::UpdateModel3D
// Splits the window into five nine-grid parts between the outside margins and the inner margins (the glass
// margins when the client part is the GDI surface, else the same margins, which leaves only the client part).
HRESULT CSecondaryWindowRepresentation::UpdateModel3D()
{
    HRESULT hr = S_OK;
    if (!m_pModel3DGroup || !m_rep.GetRepresentationWindowData()->m_pTopLevel)
        return hr;

    const MARGINS &inner = m_fGdiClientBrush ? m_marGlass : m_margins;
    int xs[4] = { m_margins.cxLeftWidth, inner.cxLeftWidth, m_size.cx - inner.cxRightWidth,
                  m_size.cx - m_margins.cxRightWidth };
    int ys[4] = { m_margins.cyTopHeight, inner.cyTopHeight, m_size.cy - inner.cyBottomHeight,
                  m_size.cy - m_margins.cyBottomHeight };
    static const NineGridCell cells[PartCount] = {
        { 0, 3, 0, 1 },     // top
        { 0, 1, 1, 2 },     // left
        { 2, 3, 1, 2 },     // right
        { 0, 3, 2, 3 },     // bottom
        { 1, 2, 1, 2 },     // client
    };

    bool fPartsChanged = false;
    for (int i = 0; i < PartCount; i++)
    {
        MilPointAndSizeL rc;
        GetNineGridRect(cells[i], xs, ys, &rc);
        Part &p = m_parts[i];
        bool fWasValid = p.fValid;
        p.fValid = rc.Width > 0 && rc.Height > 0;
        if (p.fValid)
        {
            hr = UpdatePart(i, rc);
            if (FAILED(hr))
            {
                MilTrace(hr, 0x2AE);
                return hr;
            }
        }
        else
        {
            ReleaseResources(i);
        }
        if (fWasValid != p.fValid)
            fPartsChanged = true;
    }
    if (fPartsChanged)
    {
        hr = UpdateModel3DGroup();
        if (FAILED(hr))
            MilTrace(hr, 0x2C1);
    }
    return hr;
}

// 0x7FF72FAE3BC CSecondaryWindowRepresentation::UpdatePart
HRESULT CSecondaryWindowRepresentation::UpdatePart(int part, const MilPointAndSizeL &rc)
{
    HRESULT hr = EnsureBrush(part);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x44B);
        return hr;
    }
    hr = UpdateModel(part, rc);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x44D);
        return hr;
    }
    hr = UpdateViewBoxRect(part, rc);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x44F);
        return hr;
    }
    // PORT10: a transition snapshot's new image, now that it has its rectangle and size, is rendered and kept
    // (IsTransitionSnapshot).
    Part &p = m_parts[part];
    if (p.pSnapshotImage)
    {
        UINT cmd[2] = { MilCmdCachedVisualImageSnapshot, 0 };
        hr = p.pSnapshotImage->Send(cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 40301);
        ReleaseInterface(p.pSnapshotImage);
    }
    return hr;
}

// 0x7FF72FAE440 CSecondaryWindowRepresentation::UpdateViewBoxRect
// The part's rectangle of the cached image, rendered at most at the maximum texture size (0 without a desktop
// render target).
HRESULT CSecondaryWindowRepresentation::UpdateViewBoxRect(int part, const MilPointAndSizeL &rc)
{
    HRESULT hr = S_OK;
    Part &p = m_parts[part];
    if (p.pSourceRect)
    {
        MILCMD_RECTRESOURCE cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.Type = MilCmdRectResource;
        cmd.Value.X = (double)rc.X;
        cmd.Value.Y = (double)rc.Y;
        cmd.Value.Width = (double)rc.Width;
        cmd.Value.Height = (double)rc.Height;
        hr = p.pSourceRect->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x5C7);
            return hr;
        }
    }
    if (p.pRenderSize)
    {
        CDesktopManager *pDesk = CDesktopManager::s_pDesktopManagerInstance;
        MILCMD_SIZERESOURCE cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.Type = MilCmdSizeResource;
        UINT cx = pDesk->m_pDesktopRenderTarget ? pDesk->m_cxMaxTexture : 0;
        if ((UINT)rc.Width < cx)
            cx = rc.Width;
        cmd.Value.Width = (double)(int)cx;
        UINT cy = pDesk->m_pDesktopRenderTarget ? pDesk->m_cyMaxTexture : 0;
        if ((UINT)rc.Height < cy)
            cy = rc.Height;
        cmd.Value.Height = (double)(int)cy;
        hr = p.pRenderSize->Send(&cmd, sizeof(cmd));
        if (FAILED(hr))
            MilTrace(hr, 0x5D0);
    }
    return hr;
}

// 0x7FF72FAE598 CSecondaryWindowRepresentation::UpdateModel
// The part's mesh, in units of the window inside its margins (0..1). A 2D part is one quad. A 3D part (Flip3D) is
// a 4x4 grid: the quad plus a 2-pixel transparent border (blend colour 0) on the sides that face outwards, which
// feathers the edges; its texture coordinates are in pixels, with two extra copies of the first vertex that only
// span the texture bounds (0, 0)..(cx, cy).
HRESULT CSecondaryWindowRepresentation::UpdateModel(int part, const MilPointAndSizeL &rc)
{
    HRESULT hr = S_OK;
    UINT line;
    Part &p = m_parts[part];
    if (!p.pMesh)
    {
        hr = CResource::Create(TYPE_MESHGEOMETRY3D, GetChannel(), &p.pMesh);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x48A);
            return hr;
        }
    }

    RECT rel = GetRelativeWindowRect();
    float cx = (float)rc.Width;
    float cy = (float)rc.Height;
    int relWidth = rel.right - rel.left < 0 ? 0 : rel.right - rel.left;
    int relHeight = rel.bottom - rel.top < 0 ? 0 : rel.bottom - rel.top;
    float width = (float)relWidth;
    float height = (float)relHeight;
    float v0 = (float)(rc.Y - rel.top) / height;
    float u0 = (float)(rc.X - rel.left) / width;
    float v1 = cy / height + v0;
    float u1 = cx / width + u0;

    CResource *pMesh = p.pMesh;
    MILCMD_MESHGEOMETRY3D header;
    memset(&header, 0, sizeof(header));
    header.Type = MilCmdMeshGeometry3D;
    if (m_flags & SWRUsage::Mesh3D)
    {
        float featherLeft = part != PartRight ? 2.0f / width : 0.0f;
        float featherRight = part != PartLeft ? 2.0f / width : 0.0f;
        float featherTop = part == PartTop || part == PartClient ? 2.0f / height : 0.0f;
        float featherBottom = part == PartBottom || part == PartClient ? 2.0f / height : 0.0f;
        float xs[4] = { u0 - featherLeft, u0, u1, featherRight + u1 };
        float ys[4] = { v0 - featherTop, v0, v1, featherBottom + v1 };

        MilPoint3F positions[18];
        MilPoint2D texture[18];
        DWORD colors[18];
        for (int row = 0; row < 4; row++)
        {
            for (int col = 0; col < 4; col++)
            {
                int i = row * 4 + col;
                positions[i].X = xs[col];
                positions[i].Y = ys[row];
                positions[i].Z = 0.0f;
                texture[i].X = col < 2 ? 0.5 : (double)(cx - 0.5f);
                texture[i].Y = row < 2 ? 0.5 : (double)(cy - 0.5f);
                colors[i] = (row == 1 || row == 2) && (col == 1 || col == 2) ? 0xFFFFFFFF : 0;
            }
        }
        positions[16] = positions[0];
        positions[17] = positions[0];
        texture[16].X = 0.0;
        texture[16].Y = 0.0;
        texture[17].X = (double)cx;
        texture[17].Y = (double)cy;
        colors[16] = 0;
        colors[17] = 0;
        static const UINT indices[42] = {
            1, 5, 4,    5, 1, 2,    2, 6, 5,    7, 6, 2,
            8, 4, 5,    5, 9, 8,    9, 5, 6,    6, 10, 9,   10, 6, 7,   7, 11, 10,
            9, 13, 8,   13, 9, 10,  10, 14, 13, 10, 11, 14,
        };

        header.cbPositions = sizeof(positions);
        header.cbTextureCoordinates = sizeof(texture);
        header.cbTriangleIndices = sizeof(indices);
        header.cbBlendColors = sizeof(colors);
        static_assert(sizeof(positions) + sizeof(texture) + sizeof(indices) + sizeof(colors) == 0x2E8, "mesh");
        hr = pMesh->BeginCommand(&header, sizeof(header), 0x2E8);
        if (FAILED(hr))
        {
            line = 1359;
            goto Fail;
        }
        hr = pMesh->AppendCommandData(positions, sizeof(positions));
        if (FAILED(hr))
        {
            line = 1361;
            goto Fail;
        }
        hr = pMesh->AppendCommandData(texture, sizeof(texture));
        if (FAILED(hr))
        {
            line = 1362;
            goto Fail;
        }
        hr = pMesh->AppendCommandData((void *)indices, sizeof(indices));
        if (FAILED(hr))
        {
            line = 1363;
            goto Fail;
        }
        hr = pMesh->AppendCommandData(colors, sizeof(colors));
        if (FAILED(hr))
        {
            line = 1364;
            goto Fail;
        }
        hr = pMesh->EndCommand();
        if (FAILED(hr))
        {
            line = 1365;
            goto Fail;
        }
    }
    else
    {
        MilPoint3F positions[4] = { { u0, v1, 0.0f }, { u0, v0, 0.0f }, { u1, v0, 0.0f }, { u1, v1, 0.0f } };
        MilPoint2D texture[4] = { { 0.0, 1.0 }, { 0.0, 0.0 }, { 1.0, 0.0 }, { 1.0, 1.0 } };
        UINT indices[6] = { 0, 1, 2, 2, 3, 0 };

        header.cbPositions = sizeof(positions);
        header.cbTextureCoordinates = sizeof(texture);
        header.cbTriangleIndices = sizeof(indices);
        static_assert(sizeof(positions) + sizeof(texture) + sizeof(indices) == 0x88, "mesh");
        hr = pMesh->BeginCommand(&header, sizeof(header), 0x88);
        if (FAILED(hr))
        {
            line = 1415;
            goto Fail;
        }
        hr = pMesh->AppendCommandData(positions, sizeof(positions));
        if (FAILED(hr))
        {
            line = 1417;
            goto Fail;
        }
        hr = pMesh->AppendCommandData(texture, sizeof(texture));
        if (FAILED(hr))
        {
            line = 1418;
            goto Fail;
        }
        hr = pMesh->AppendCommandData(indices, sizeof(indices));
        if (FAILED(hr))
        {
            line = 1419;
            goto Fail;
        }
        hr = pMesh->EndCommand();
        if (FAILED(hr))
        {
            line = 1420;
            goto Fail;
        }
    }

    if (!p.pModel)
    {
        hr = CResource::Create(TYPE_GEOMETRYMODEL3D, GetChannel(), &p.pModel);
        if (FAILED(hr))
        {
            line = 1428;
            goto Fail;
        }
    }
    hr = UpdateGeometryModel(part);
    if (FAILED(hr))
    {
        line = 1434;
        goto Fail;
    }
    return hr;

Fail:
    MilTrace(hr, line);
    return hr;
}

// 0x7FF72FAE934 CSecondaryWindowRepresentation::UpdateGeometryModel
HRESULT CSecondaryWindowRepresentation::UpdateGeometryModel(int part)
{
    Part &p = m_parts[part];
    MILCMD_GEOMETRYMODEL3D cmd;
    memset(&cmd, 0, sizeof(cmd));
    cmd.Type = MilCmdGeometryModel3D;
    cmd.hGeometry = p.pMesh->GetHandle();
    cmd.hBrush = GetHandle(p.pBrush);
    HRESULT hr = p.pModel->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x5B1);
    return hr;
}

// 0x7FF72FAEA10 CSecondaryWindowRepresentation::UpdateModel3DGroup
// The group's children: the shared ambient light (with SWRUsage::AmbientLight), then the valid parts' models.
HRESULT CSecondaryWindowRepresentation::UpdateModel3DGroup()
{
    HRESULT hr = S_OK;
    CResource *pLight = nullptr;
    UINT rgInline[6];
    DynArrayImpl<0> handles(rgInline, ARRAYSIZE(rgInline));

    if (m_flags & SWRUsage::AmbientLight)
    {
        hr = CDesktopManager::GetSharedAmbientLight(&pLight);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x428);
            goto Cleanup;
        }
        HMIL_RESOURCE hLight = pLight->GetHandle();
        if (handles.m_cCount + 1 < handles.m_cCount)
        {
            MilTrace(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 0xB0);
        }
        else
        {
            // The original does not stop when this append fails.
            HRESULT hrAdd = handles.AddMultipleAndSet(sizeof(HMIL_RESOURCE), 1, &hLight);
            if (FAILED(hrAdd))
                MilTrace(hrAdd, 0xBB);
        }
    }

    for (int i = 0; i < PartCount; i++)
    {
        if (!m_parts[i].pModel)
            continue;
        HMIL_RESOURCE hModel = m_parts[i].pModel->GetHandle();
        if (handles.m_cCount + 1 < handles.m_cCount)
        {
            hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            MilTrace(hr, 0xB0);
        }
        else
        {
            hr = handles.AddMultipleAndSet(sizeof(HMIL_RESOURCE), 1, &hModel);
            if (FAILED(hr))
                MilTrace(hr, 0xBB);
        }
        if (FAILED(hr))
        {
            MilTrace(hr, 0x431);
            goto Cleanup;
        }
    }

    {
        MILCMD_MODEL3DGROUP cmd;
        memset(&cmd, 0, sizeof(cmd));
        cmd.Type = MilCmdModel3DGroup;
        cmd.hTransform = GetHandle(m_pTransform3D);
        cmd.cbChildren = handles.m_cCount * sizeof(HMIL_RESOURCE);
        hr = m_pModel3DGroup->SendWithData(&cmd, sizeof(cmd), handles.m_pData, cmd.cbChildren);
        if (FAILED(hr))
            MilTrace(hr, 0x43A);
    }

Cleanup:
    if (pLight)
        pLight->Release();
    return hr;
}

// 0x7FF72FA6274 CSecondaryWindowRepresentation::OnEligibleOwnedWindowAddedOrRemoved
// An owned window's SWR is a child of this one; its root visual becomes a child of this root visual.
HRESULT CSecondaryWindowRepresentation::OnEligibleOwnedWindowAddedOrRemoved(CWindowData *pWindowData, bool fAdded)
{
    HRESULT hr = S_OK;
    if (!fAdded)
    {
        for (UINT i = 0; i < m_owned.GetCount(); i++)
        {
            if (m_owned[i]->m_pWindowData == pWindowData)
            {
                RemoveOwnedWindowRepresentation(i);
                break;
            }
        }
        return hr;
    }

    CSecondaryWindowRepresentation *pChild = nullptr;
    hr = Create(SWRUsage::OwnedWindow, this, pWindowData, &pChild);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1E5);
        goto Cleanup;
    }
    if (m_owned.GetCount() + 1 < m_owned.GetCount())
    {
        hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
        MilTrace(hr, 0xB0);
    }
    else
    {
        hr = m_owned.Add(pChild);
        if (FAILED(hr))
            MilTrace(hr, 0xBB);
    }
    if (FAILED(hr))
    {
        MilTrace(hr, 0x1E7);
        goto Cleanup;
    }
    pChild->AddRef();
    hr = EnsureOwnedWindowVisual();
    if (FAILED(hr))
    {
        MilTrace(hr, 490);
        goto Cleanup;
    }
    hr = m_pRootVisual->AddChild(pChild->m_pRootVisual, true);
    if (FAILED(hr))
        MilTrace(hr, 493);

Cleanup:
    if (pChild)
        pChild->Release();
    return hr;
}

// 0x7FF72FC43A8 CSecondaryWindowRepresentation::RemoveOwnedWindowRepresentation
// The root visual goes with the last owned window.
void CSecondaryWindowRepresentation::RemoveOwnedWindowRepresentation(UINT index)
{
    CSecondaryWindowRepresentation *pChild = m_owned[index];
    if (pChild->m_pRootVisual)
        m_pRootVisual->RemoveChild(pChild->m_pRootVisual);
    if (index >= m_owned.GetCount())
    {
        MilTrace(E_INVALIDARG, 0x17D);
    }
    else
    {
        for (UINT i = index; i + 1 < m_owned.GetCount(); i++)
            m_owned[i] = m_owned[i + 1];
        m_owned.m_cCount--;
    }
    pChild->Release();
    if (!m_owned.GetCount())
        ReleaseInterface(m_pRootVisual);
}

// 0x7FF72FC4830 CSecondaryWindowRepresentation::EnsureOwnedWindowVisual
HRESULT CSecondaryWindowRepresentation::EnsureOwnedWindowVisual()
{
    HRESULT hr = S_OK;
    if (!m_pRootVisual)
    {
        hr = CVisual::Create(CDesktopManager::s_pDesktopManagerInstance->m_pChannel, &m_pRootVisual);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x94);
            return hr;
        }
        SetDirtyFlags(SWR_DIRTY_ROOTVISUAL);
        SetDirtyFlags(SWR_DIRTY_ALPHA);
        OnWindowOffsetUpdated();
    }
    return hr;
}

// 0x7FF72FC46E0 CSecondaryWindowRepresentation::UpdateOwnedWindowVisualTreeRootVisual
// The root visual draws the mirrored window's content visual (by reference, not a copy).
HRESULT CSecondaryWindowRepresentation::UpdateOwnedWindowVisualTreeRootVisual()
{
    HRESULT hr = S_OK;
    CTopLevelWindow *pTopLevel = m_rep.GetRepresentationWindowData()->m_pTopLevel;
    if (pTopLevel)
    {
        CDrawVisualTreeInstruction *pInstruction = nullptr;
        hr = CDrawVisualTreeInstruction::Create(pTopLevel->m_pContentVisual, &pInstruction);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xBA);
        }
        else
        {
            m_pRootVisual->ClearInstructions();
            hr = m_pRootVisual->AddInstruction(pInstruction);
            if (FAILED(hr))
                MilTrace(hr, 0xBE);
        }
        if (pInstruction)
            pInstruction->Release();
    }
    return hr;
}
