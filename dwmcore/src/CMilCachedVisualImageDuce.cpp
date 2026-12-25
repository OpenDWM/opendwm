// docs/CMilCachedVisualImageDuce.md

#include "CMilCachedVisualImageDuce.h"
#include "CComposition.h"
#include "CDrawingContext.h"
#include "CPreComputeContext.h"
#include "CTileBrushUtils.h"
#include "IMILRenderTarget.h"
#include "PixelFormat.h"
#include "CMilSlaveHandleTable.h"
#include "CMilVisual.h"
#include "platform/Log.h"

// 0x7FF4E0E6B2C CMilCachedVisualImageDuce::CMilCachedVisualImageDuce
CMilCachedVisualImageDuce::CMilCachedVisualImageDuce(CComposition *pComposition)
    : CDeviceDependentResource(pComposition)
{
    m_fDirty = true;
    m_stretch = MilStretch::Uniform;
}

// 0x7FF4E0E65E8 CMilCachedVisualImageDuce::~CMilCachedVisualImageDuce
CMilCachedVisualImageDuce::~CMilCachedVisualImageDuce()
{
    CMilCachedVisualImageDuce::ReleaseDeviceResources();
    UnRegisterNotifiers();
}

// 0x7FF4E0E5F70 CMilCachedVisualImageDuce::IsOfType
bool CMilCachedVisualImageDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_CACHEDVISUALIMAGE || type == TYPE_IMAGESOURCE;
}

// 0x7FF4E0E5F90 CMilCachedVisualImageDuce::UnRegisterNotifiers
void CMilCachedVisualImageDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pVisual);
    UnRegisterNotifier(m_pViewBoxAnimations);
    UnRegisterNotifier(m_pRenderSizeAnimations);
}

// 0x7FF4E0E5FE0 CMilCachedVisualImageDuce::OnChanged
// A frozen image ignores its sources' changes.
BOOL CMilCachedVisualImageDuce::OnChanged(NotificationEventArgs::Flags flags)
{
    if (m_fFrozen)
        return FALSE;
    m_fDirty = true;
    return CMilSlaveResource::OnChanged(flags);
}

// 0x7FF4E0E6660 CMilCachedVisualImageDuce::ReleaseDeviceResources
void CMilCachedVisualImageDuce::ReleaseDeviceResources()
{
    if (m_pImage)
    {
        m_pImage->Release();
        m_pImage = nullptr;
    }
    m_fDirty = true;
    CDeviceDependentResource::ReleaseDeviceResources();
}

// 0x7FF4E0E6C10 CMilCachedVisualImageDuce::ProcessUpdate
HRESULT CMilCachedVisualImageDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_CACHEDVISUALIMAGE *pCmd)
{
    HRESULT hr = S_OK;
    MILCMD_CACHEDVISUALIMAGE cmd = *pCmd;

    UnRegisterNotifiers();

    m_viewBox = cmd.viewBox;
    if (cmd.hViewBoxAnimations)
    {
        m_pViewBoxAnimations =
            static_cast<CMilSlaveRect *>(pTable->GetResource(cmd.hViewBoxAnimations, TYPE_RECTRESOURCE));
        if (!m_pViewBoxAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 1370);
    }
    else
    {
        m_pViewBoxAnimations = nullptr;
    }

    m_renderSize = cmd.renderSize;
    if (cmd.hRenderSizeAnimations)
    {
        m_pRenderSizeAnimations =
            static_cast<CMilSlaveSize *>(pTable->GetResource(cmd.hRenderSizeAnimations, TYPE_SIZERESOURCE));
        if (!m_pRenderSizeAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 1390);
    }
    else
    {
        m_pRenderSizeAnimations = nullptr;
    }

    if (cmd.hVisual)
    {
        m_pVisual = static_cast<CMilVisual *>(pTable->GetResource(cmd.hVisual, TYPE_VISUAL));
        if (!m_pVisual)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 1410);
    }
    else
    {
        m_pVisual = nullptr;
    }

    m_viewBoxUnits = static_cast<MilBrushMappingMode::Enum>(cmd.viewBoxUnits);
    m_format = static_cast<DXGI_FORMAT>(cmd.format);
    m_fPremultiplied = cmd.fPremultiplied;
    m_colorSpace = static_cast<ColorSpace>(cmd.colorSpace);
    IFC(RegisterNotifiers(pTable), 1424);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0E6D40 CMilCachedVisualImageDuce::RegisterNotifiers
HRESULT CMilCachedVisualImageDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNotifier(m_pVisual), 1448);
    IFC(RegisterNotifier(m_pViewBoxAnimations), 1449);
    IFC(RegisterNotifier(m_pRenderSizeAnimations), 1450);
Cleanup:
    return hr;
}

// 0x7FF4E151760 CMilCachedVisualImageDuce::ProcessFreeze
HRESULT CMilCachedVisualImageDuce::ProcessFreeze(CMilSlaveHandleTable *pTable,
                                                 const MILCMD_CACHEDVISUALIMAGE_FREEZE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    m_fFrozen = true;
    return S_OK;
}

namespace
{
const UINT c_cMaxSnapshotsLogged = 20;
UINT s_cSnapshotsLogged;
}

// PORT10: not in the original (10240 dwmcore 0x180075024 CCachedVisualImage::Snapshot, command 0x9A). The image is
// rendered now, as the batch is processed, and kept: it follows no change of its sources, and later frames draw it as it
// was rendered, without the bounds and reuse checks that would render it again (a device loss, which releases it, still
// does). udwm sends it for the image of a transition's snapshot, whose application may empty its content at once (the
// Action Center's close: udwm docs/CTransitionScheduler.md). Without a render target it is only frozen, as 103 does,
// and rendered at its first draw; that is no failure of the batch.
HRESULT CMilCachedVisualImageDuce::ProcessSnapshot(CMilSlaveHandleTable *pTable,
                                                   const MILCMD_CACHEDVISUALIMAGE_SNAPSHOT *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    m_fFrozen = true;
    m_fSnapshot = true;
    m_fDirty = true;
    IMILBitmapSource *pSource = nullptr;
    HRESULT hr = GetBitmapSource(&pSource);
    if (pSource)
        pSource->Release();
    if (FAILED(hr))
        TraceHR(hr, 44137);
    if (s_cSnapshotsLogged < c_cMaxSnapshotsLogged)     // the first ones, in dwmcore's log (platform/Log.h)
    {
        ++s_cSnapshotsLogged;
        PlatformLog::Write(L"snapshot: %s (0x%08X)", m_pImage && !m_fDirty ? L"rendered" : L"not rendered", (UINT)hr);
    }
    return S_OK;
}

// 0x7FF4E0E9390 CMilCachedVisualImageDuce::HasContent
bool CMilCachedVisualImageDuce::HasContent()
{
    return m_pVisual != nullptr;
}

// 0x7FF4E155628 CMilCachedVisualImageDuce::Draw (the folded `return E_NOTIMPL`)
HRESULT CMilCachedVisualImageDuce::Draw(CDrawingContext *pContext, MilBitmapWrapMode::Enum wrapMode)
{
    UNREFERENCED_PARAMETER(pContext);
    UNREFERENCED_PARAMETER(wrapMode);
    return E_NOTIMPL;
}

// 0x7FF4E0E93A4 CMilCachedVisualImageDuce::GetResolution (the folded body of CBitmapColorKey::GetResolution)
HRESULT CMilCachedVisualImageDuce::GetResolution(double *pDpiX, double *pDpiY)
{
    *pDpiX = 96.0;
    *pDpiY = 96.0;
    return S_OK;
}

// 0x7FF4E151798 CMilCachedVisualImageDuce::GetPixelFormat
HRESULT STDMETHODCALLTYPE CMilCachedVisualImageDuce::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    *pFormat = m_format;
    return S_OK;
}

// 0x7FF4E15178C CMilCachedVisualImageDuce::HasPremultipliedAlpha
BOOL STDMETHODCALLTYPE CMilCachedVisualImageDuce::HasPremultipliedAlpha()
{
    return m_fPremultiplied;
}

// 0x7FF4E151780 CMilCachedVisualImageDuce::GetColorSpace
ColorSpace STDMETHODCALLTYPE CMilCachedVisualImageDuce::GetColorSpace()
{
    return m_colorSpace;
}

// 0x7FF4E151690 CMilCachedVisualImageDuce::SetClearColor
void CMilCachedVisualImageDuce::SetClearColor(D3DCOLORVALUE &color)
{
    m_fDirty = true;
    m_clearColor = color;
    NotifyOnChanged(NotificationEventArgs::None);
}

// 0x7FF4E1516B0 CMilCachedVisualImageDuce::SetWindowTargetDimensions
// The whole target: an absolute viewbox of the size and the same render size.
void CMilCachedVisualImageDuce::SetWindowTargetDimensions(float width, float height)
{
    m_viewBoxUnits = MilBrushMappingMode::Absolute;
    m_viewBox.X = 0.0;
    m_viewBox.Y = 0.0;
    m_viewBox.Width = width;
    m_viewBox.Height = height;
    m_renderSize.Width = width;
    m_renderSize.Height = height;
    NotifyOnChanged(NotificationEventArgs::None);
}

// 0x7FF4E1516FC CMilCachedVisualImageDuce::SetRootVisual
HRESULT CMilCachedVisualImageDuce::SetRootVisual(CMilVisual *pVisual)
{
    UnRegisterNotifier(m_pVisual);
    m_pVisual = pVisual;
    return TraceHR(RegisterNotifier(pVisual), 657);
}

// The format's colour space (the block repeated in GetBitmapSource).
static HRESULT ColorSpaceOfFormat(DXGI_FORMAT format, ColorSpace *pColorSpace)
{
    switch (format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        *pColorSpace = (ColorSpace)2;
        return S_OK;
    case DXGI_FORMAT_R16G16B16A16_UNORM:
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_A8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        *pColorSpace = (ColorSpace)1;
        return S_OK;
    default:
        return WINCODEC_ERR_INTERNALERROR;
    }
}

// 0x7FF4E0E93C0 CMilCachedVisualImageDuce::GetBitmapSource
// Renders the visual into the image when it is dirty, or when a screen read-back asks again for protected content.
HRESULT CMilCachedVisualImageDuce::GetBitmapSource(IMILBitmapSource **ppSource)
{
    static const HRESULT s_rgIgnore[] = {(HRESULT)0x88982F0C};
    #define TRACE_CVI(hr, line) MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgIgnore, ARRAYSIZE(s_rgIgnore), (hr), (line))

    HRESULT hr;
    IRenderTargetInternal *pTarget = nullptr;
    CDrawingContext *pContext = nullptr;
    CPreComputeContext *pPreCompute = nullptr;
    *ppSource = nullptr;
    CMilRectF rcBounds;
    bool fReadback;

    // PORT10: a snapshot's image as it was rendered (ProcessSnapshot).
    if (m_fSnapshot && m_pImage && !m_fDirty)
    {
        hr = m_pImage->GetBitmapSource(ppSource);
        if (FAILED(hr))
            TRACE_CVI(hr, 44138);
        goto Cleanup;
    }

    if (m_viewBoxUnits)
    {
        hr = E_NOTIMPL;
        TRACE_CVI(hr, 327);
        goto Cleanup;
    }

    hr = GetRenderInterface(false, &pTarget);
    if (FAILED(hr))
    {
        TRACE_CVI(hr, 334);
        if (hr == (HRESULT)0x88982F0C)
            hr = S_OK;
        goto Cleanup;
    }

    hr = GetBounds(nullptr, &rcBounds);
    if (FAILED(hr))
    {
        TRACE_CVI(hr, 344);
        goto Cleanup;
    }

    if (m_pImage)
    {
        MilRectF rcImage;
        m_pImage->GetBounds(&rcImage);
        CMilRectF rcCurrent(rcImage);
        if (!rcBounds.IsEquivalentTo(rcCurrent) || !m_pImage->CanReuseForThisFrame(false, pTarget))
        {
            ReleaseDeviceResources();
            m_fDirty = true;
        }
    }

    if (!m_pImage)
    {
        if (rcBounds.left >= rcBounds.right || rcBounds.top >= rcBounds.bottom)
        {
            m_fDirty = false;
            goto Cleanup;
        }

        if (m_format)
        {
            if (!m_colorSpace)
            {
                hr = ColorSpaceOfFormat(m_format, &m_colorSpace);
                if (FAILED(hr))
                {
                    TRACE_CVI(hr, 426);
                    goto Cleanup;
                }
            }
        }
        else
        {
            hr = pTarget->GetPixelFormat(&m_format);
            if (FAILED(hr))
            {
                TRACE_CVI(hr, 403);
                goto Cleanup;
            }
            m_fPremultiplied = HasAlphaChannel(m_format);
            hr = ColorSpaceOfFormat(m_format, &m_colorSpace);
            if (FAILED(hr))
            {
                TRACE_CVI(hr, 421);
                goto Cleanup;
            }
        }

        IRenderTargetCreator *pCreator = reinterpret_cast<IRenderTargetCreator *>(reinterpret_cast<BYTE *>(pTarget) + 8);
        IntermediateRTUsage usage = {1, 0};
        hr = pCreator->CreateRenderTargetBitmap((UINT)(int)(rcBounds.right - rcBounds.left), (UINT)(int)(rcBounds.bottom - rcBounds.top), usage,
                                                0, &m_format, m_fPremultiplied != 0, m_colorSpace, nullptr, &m_pImage);
        if (FAILED(hr))
        {
            TRACE_CVI(hr, 437);
            goto Cleanup;
        }
        hr = RegisterDeviceDependentResource();
        if (FAILED(hr))
        {
            TRACE_CVI(hr, 440);
            goto Cleanup;
        }
        if (!m_pImage)
            goto Cleanup;
    }

    fReadback = m_fProtectedContent && ScreenReadback();
    if (m_fDirty || fReadback)
    {
        MilPointAndSizeD rcViewBox;
        hr = GetRectCurrentValue(&m_viewBox, m_pViewBoxAnimations, &rcViewBox);
        if (FAILED(hr))
        {
            TRACE_CVI(hr, 469);
            goto Cleanup;
        }
        hr = m_pImage->Clear(&m_clearColor, nullptr);
        if (FAILED(hr))
        {
            TRACE_CVI(hr, 471);
            goto Cleanup;
        }

        if (HasContent() && !(rcViewBox.Width < 0.0) && !(rcViewBox.Height < 0.0))
        {
            hr = CDrawingContext::Create(m_pComposition, &pContext);
            if (FAILED(hr))
            {
                TRACE_CVI(hr, 478);
                goto Cleanup;
            }
            hr = pContext->BeginFrame(m_pImage, FALSE, nullptr);
            if (FAILED(hr))
            {
                TRACE_CVI(hr, 483);
                goto Cleanup;
            }
            hr = CPreComputeContext::Create(m_pComposition, &pPreCompute);
            if (FAILED(hr))
            {
                TRACE_CVI(hr, 489);
                goto Cleanup;
            }
            hr = PreComputeHelper(pPreCompute, m_pVisual);
            if (FAILED(hr))
            {
                TRACE_CVI(hr, 492);
                goto Cleanup;
            }
            hr = pContext->PushClipRect(rcBounds);
            if (FAILED(hr))
            {
                TRACE_CVI(hr, 497);
                goto Cleanup;
            }

            MilPointAndSizeD rcViewport;
            rcViewport.X = rcBounds.left;
            rcViewport.Y = rcBounds.top;
            rcViewport.Width = (double)rcBounds.right - rcViewport.X;
            rcViewport.Height = (double)rcBounds.bottom - rcViewport.Y;
            CMILMatrix matrix;
            CTileBrushUtils::CalculateViewboxToViewportMapping(&rcViewport, &rcViewBox, m_stretch, MilHorizontalAlignment::Left,
                                                               MilVerticalAlignment::Top, &matrix);
            hr = pContext->PushTransform(&matrix, true);
            if (FAILED(hr))
            {
                TRACE_CVI(hr, 508);
                goto Cleanup;
            }

            if (rcViewBox.Width > (double)(rcBounds.right - rcBounds.left) || rcViewBox.Height > (double)(rcBounds.bottom - rcBounds.top))
            {
                // Scaling down: filter.
                MilRenderOptions options = {};
                options.fields = 0x11;
                options.interpolationMode = (MilBitmapInterpolationMode::Enum)6;
                options.edgeMode = 1;
                hr = pContext->PushRenderOptions(&options);
                if (FAILED(hr))
                {
                    TRACE_CVI(hr, 521);
                    goto Cleanup;
                }
            }

            if (m_fContentsOnly)        // PORT10: OpenDWM's visual surface
            {
                hr = pContext->DrawVisualContents(m_pVisual);
                if (SUCCEEDED(hr))
                    hr = pContext->FlushPrimitiveBatch();
            }
            else
            {
                hr = pContext->DrawVisualTree(m_pVisual, nullptr, &rcBounds, 0.0f, true);
            }
            if (FAILED(hr))
            {
                TRACE_CVI(hr, 528);
                goto Cleanup;
            }
            if (!fReadback)
                m_fProtectedContent = (pContext->m_flags2 & 8) != 0;
            pContext->EndFrame(false);
        }
        m_fDirty = fReadback;
    }

    hr = m_pImage->GetBitmapSource(ppSource);
    if (FAILED(hr))
        TRACE_CVI(hr, 559);

Cleanup:
    if (pTarget)
        pTarget->Release();
    if (pContext)
        pContext->Release();
    if (pPreCompute)
        delete pPreCompute;
    return hr;
    #undef TRACE_CVI
}

// 0x7FF4E0E9900 CMilCachedVisualImageDuce::GetBounds
// The render size, or the view box's when it is 0 by 0.
HRESULT CMilCachedVisualImageDuce::GetBounds(CContentBounder *pBounder, CMilRectF *prcBounds)
{
    UNREFERENCED_PARAMETER(pBounder);
    MilSizeD size;
    HRESULT hr = GetSizeCurrentValue(&m_renderSize, m_pRenderSizeAnimations, &size);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 126);
        return hr;
    }

    double rWidth = size.Width, rHeight = size.Height;
    if (rWidth == 0.0 && rHeight == 0.0)
    {
        MilPointAndSizeD rcViewBox;
        hr = GetRectCurrentValue(&m_viewBox, m_pViewBoxAnimations, &rcViewBox);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 137);
            return hr;
        }
        rWidth = rcViewBox.Width;
        rHeight = rcViewBox.Height;
    }

    prcBounds->left = 0.0f;
    prcBounds->top = 0.0f;
    prcBounds->right = (float)rWidth;
    prcBounds->bottom = (float)rHeight;
    return hr;
}

// 0x7FF4E0EC820 CMilCachedVisualImageDuce::PreComputeHelper
// What changed in a tree drawn elsewhere must not be lost to the tree it lives in: it goes to the parent's additional rects.
HRESULT CMilCachedVisualImageDuce::PreComputeHelper(CPreComputeContext *pContext, CMilVisual *pVisual)
{
    CMilRectF rcInfinite = CMilRectF::sc_rcInfinite;
    HRESULT hr = pContext->PreCompute(pVisual, nullptr, &rcInfinite, 0, nullptr, 0.0f, MilBitmapInterpolationMode::Linear, 1);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 204);
        return hr;
    }

    CMilVisual *pParent = pVisual->GetParent();
    if (pParent)
    {
        const MilRectF *prgDirty = pContext->GetDirtyRegion()->GetDirtyRegion();
        UINT cDirty = pContext->GetDirtyRegion()->GetRegionCount();
        for (UINT i = 0; i < cDirty; i++)
        {
            MilRectF rc = prgDirty[i];
            pParent->AddAdditionalDirtyRects(&rc);
        }
    }
    return hr;
}

// 0x7FF4E15164C CMilCachedVisualImageDuce::ScreenReadback
bool CMilCachedVisualImageDuce::ScreenReadback()
{
    MilVisualRenderParameter *pParameter;
    if (SUCCEEDED(m_pComposition->GetRenderParameterStack(1)->Top(&pParameter)))
        return pParameter->uValue10 != 0;
    return false;
}
