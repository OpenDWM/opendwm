// docs/CSlaveHWndRenderTarget.md

#include "CSlaveHWndRenderTarget.h"
#include "CSurfaceManager.h"
#include "CComposition.h"
#include "CCaptureBitmap.h"
#include "CComposeTop.h"
#include "CDesktopFullScreenRenderTarget.h"
#include "CDeviceDependentResource.h"
#include "CDisplay.h"
#include "CDisplayManager.h"
#include "CDisplaySet.h"
#include "CDrawingContext.h"
#include "CMILFactory.h"
#include "CMilVisual.h"
#include "DWMAPI.h"
#include "Globals.h"
#include "IMILRenderTarget.h"
#include "IMilRedirectedGDISurfaceManager.h"
#include "IMilServerChannel.h"
#include "Instrumentation.h"
#include "MilMath.h"
#include "CDwmCoreWinSqm.h"
#include "EtwEvents.h"

int g_LockAndReadTarget;                // 0x7FF4E18CE80
int g_fForceOcclusionOptimization;      // 0x7FF4E195314

// 0x7FF4E1026B0 CSlaveHWndRenderTarget::CSlaveHWndRenderTarget
CSlaveHWndRenderTarget::CSlaveHWndRenderTarget(CComposition *pComposition)
    : CRenderTarget(pComposition), m_rgInvalidRects(reinterpret_cast<MilRectF *>(m_inlineF8), 8)
{
    // The allocation is zeroed (CResourceFactory: AllocClear); the constructor sets the rest.
    m_clearColor.a = 1.0f;
    m_fFlag178 = true;
    m_fNeedsFullRender = true;
    m_fPresentNeeded = false;
    m_fRenderingEnabled = true;
    m_fSettingsChanged = true;
    m_fHasAccumulatedRects = false;
    m_disableCookie = 0;
    m_pComposeTop = nullptr;
    // The composition keys the desktop target (the "GUID" of CMILFactory::CreateDesktopRenderTarget).
    memset(&m_guidKey, 0, sizeof(m_guidKey));
    memcpy(&m_guidKey, &pComposition, sizeof(pComposition));
    m_rotation.rotation = DISPLAYCONFIG_ROTATION_IDENTITY;
}

// 0x7FF4E1193BC CSlaveHWndRenderTarget::~CSlaveHWndRenderTarget
CSlaveHWndRenderTarget::~CSlaveHWndRenderTarget()
{
    ReleaseResources(true);
    m_deviceDependentResources.Clear();
}

// 0x7FF4E0B30E0 CSlaveHWndRenderTarget::IsOfType
bool CSlaveHWndRenderTarget::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_HWNDRENDERTARGET || type == TYPE_DESKTOPRENDERTARGET || type == TYPE_RENDERTARGET;
}

// 0x7FF4E1024A4 CSlaveHWndRenderTarget::ProcessCreate
// In marshal type 4 the create flags lose 0x10 (desktop) and 0x400.
void CSlaveHWndRenderTarget::ProcessCreate(CMilSlaveHandleTable *pTable, const MILCMD_HWNDTARGET_CREATE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_fFlag178 = pCmd->fFlag2C != 0;
    m_clearColor = pCmd->clearColor;
    m_hwnd = reinterpret_cast<HWND>(pCmd->hwnd);
    DWORD flags = pCmd->flags;
    if (m_pComposition->GetMarshalType() == 4)
        flags &= 0xFFFFFBEF;
    UpdateRenderTargetFlags(flags, true);
    m_createFlags = flags;
}

// 0x7FF4E14A364 CSlaveHWndRenderTarget::ProcessRecreateDisplaySet
HRESULT CSlaveHWndRenderTarget::ProcessRecreateDisplaySet(CMilSlaveHandleTable *pTable,
                                                          const MILCMD_HWNDTARGET_RECREATEDISPLAYSET *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    if (m_pDesktopRT && (m_rtFlags & 0x10))
        m_fRecreateDisplaySet = true;
    return S_OK;
}

// 0x7FF4E14A384 CSlaveHWndRenderTarget::ProcessSetClearColor
// A translucent clear colour needs an alpha target (flag 0x40).
HRESULT CSlaveHWndRenderTarget::ProcessSetClearColor(CMilSlaveHandleTable *pTable,
                                                     const MILCMD_TARGET_SETCLEARCOLOR *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    DWORD flags = m_createFlags;
    m_fNeedsFullRender = true;
    m_clearColor = pCmd->clearColor;
    if (!(flags & 0x40) && m_clearColor.a < 1.0f)
        SetNewUCETargetFlags(flags | 0x40, true);
    return S_OK;
}

// 0x7FF4E14A3CC CSlaveHWndRenderTarget::ProcessInvalidate
HRESULT CSlaveHWndRenderTarget::ProcessInvalidate(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_INVALIDATE *pCmd,
                                                  const void *pvData, UINT cbData)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pvData);
    UNREFERENCED_PARAMETER(cbData);
    m_fScreenAccessDenied = false;
    return InvalidateInternal(&pCmd->rc);
}

// 0x7FF4E14A1C0 CSlaveHWndRenderTarget::ProcessUpdateWindowSettings
// Oddity kept: with rendering enabled and a cookie that does not match the one rendering was disabled with, the
// command is ignored entirely (S_OK).
HRESULT CSlaveHWndRenderTarget::ProcessUpdateWindowSettings(CMilSlaveHandleTable *pTable,
                                                            const MILCMD_TARGET_UPDATEWINDOWSETTINGS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UINT layerType = pCmd->windowLayerType;
    UINT transparency = pCmd->transparencyMode;
    if (layerType > 2 || (transparency & ~7u))
        return TraceHR(UCEERR_MALFORMEDPACKET, 742);

    if (pCmd->isChild)
    {
        m_fRenderingEnabled = true;
    }
    else
    {
        if (!pCmd->renderingEnabled)
        {
            m_disableCookie = pCmd->disableCookie;
            m_fRenderingEnabled = false;
        }
        else if (m_disableCookie == pCmd->disableCookie)
        {
            m_fRenderingEnabled = true;
        }
        else
        {
            return S_OK;
        }

        if (layerType == 0)
            transparency = 0;
        else if (layerType == 1)
            transparency &= ~2u;
        if (m_transparencyMode != transparency)
        {
            m_transparencyMode = transparency;
            m_fSettingsChanged = true;
        }
        if (m_windowLayerType != layerType)
        {
            m_windowLayerType = layerType;
            ReleaseResources(true);
            m_fSettingsChanged = true;
        }
        if (m_constantAlpha != pCmd->constantAlpha)
        {
            m_constantAlpha = pCmd->constantAlpha;
            m_fSettingsChanged = true;
        }
        if (m_colorKey.r != pCmd->colorKey.r || m_colorKey.g != pCmd->colorKey.g || m_colorKey.b != pCmd->colorKey.b ||
            m_colorKey.a != pCmd->colorKey.a)
        {
            m_fSettingsChanged = true;
            m_colorKey = pCmd->colorKey;
        }
        m_rcWindow[0] = static_cast<float>(pCmd->windowRect.left);
        m_rcWindow[1] = static_cast<float>(pCmd->windowRect.top);
        m_rcWindow[2] = static_cast<float>(pCmd->windowRect.right);
        m_rcWindow[3] = static_cast<float>(pCmd->windowRect.bottom);
    }

    m_fIsChild = pCmd->isChild != 0;
    m_fRTL = pCmd->isRTL != 0;
    UpdateRenderTargetFlags(m_createFlags, true);
    return S_OK;
}

// 0x7FF4E0F6F5C CSlaveHWndRenderTarget::InvalidateRect
HRESULT CSlaveHWndRenderTarget::InvalidateRect(RECT *prc)
{
    return InvalidateInternal(prc);
}

// 0x7FF4E0FD978 CSlaveHWndRenderTarget::ReleaseTargetForDisplayChange
HRESULT CSlaveHWndRenderTarget::ReleaseTargetForDisplayChange()
{
    ReleaseInternalSwapChainResources(false);
    return S_OK;
}

// 0x7FF4E11AB54 CSlaveHWndRenderTarget::NotifyInvalidDisplaySet
// A window target (not the desktop's) drops its resources and has its window repainted.
HRESULT CSlaveHWndRenderTarget::NotifyInvalidDisplaySet()
{
    if (!(m_createFlags & 0x10) && m_hwnd && IsWindow(m_hwnd))
    {
        ReleaseResources(true);
        if (m_hwnd && IsWindow(m_hwnd))
            ::InvalidateRect(m_hwnd, nullptr, FALSE);
    }
    return S_OK;
}

// 0x7FF4E0F52CC CSlaveHWndRenderTarget::RegisterDeviceDependentResource
HRESULT CSlaveHWndRenderTarget::RegisterDeviceDependentResource(CDeviceDependentResource *pResource)
{
    return TraceHR(m_deviceDependentResources.Add(pResource), 1667);
}

// 0x7FF4E0F53A8 CSlaveHWndRenderTarget::UnRegisterDeviceDependentResource
void CSlaveHWndRenderTarget::UnRegisterDeviceDependentResource(CDeviceDependentResource *pResource)
{
    m_deviceDependentResources.Remove(pResource);
}

// 0x7FF4E0E5B70 CSlaveHWndRenderTarget::GetPixelFormat
HRESULT CSlaveHWndRenderTarget::GetPixelFormat(DXGI_FORMAT *pFormat)
{
    *pFormat = DXGI_FORMAT_UNKNOWN;
    HRESULT hr = EnsureRenderTargetInternal();
    if (FAILED(hr))
        return TraceHR(hr, 1642);
    hr = m_pRenderInterface->GetPixelFormat(pFormat);
    if (FAILED(hr))
        return TraceHR(hr, 1645);
    return hr;
}

// 0x7FF4E0DCC40 CSlaveHWndRenderTarget::GetRenderInterface
HRESULT CSlaveHWndRenderTarget::GetRenderInterface(bool fEnsure, IRenderTargetInternal **ppRenderTarget)
{
    HRESULT hr = S_OK;
    *ppRenderTarget = nullptr;
    if (fEnsure)
    {
        HRESULT hrEnsure = EnsureRenderTargetInternal();
        if (FAILED(hrEnsure))
            DoStackCapture(hrEnsure, 586);
        hr = HandleWindowErrors(hrEnsure);
        if (FAILED(hr))
            DoStackCapture(hr, 587);
    }
    if (m_pRenderInterface)
    {
        m_pRenderInterface->AddRef();
        *ppRenderTarget = m_pRenderInterface;
    }
    else
    {
        hr = MILERR_NO_HARDWARE_DEVICE;
        DoStackCapture(hr, 600);
    }
    return hr;
}

// 0x7FF4E102510 CSlaveHWndRenderTarget::UpdateRenderTargetFlags
// (The original holds a reference on the composition's factory across the call.)
void CSlaveHWndRenderTarget::UpdateRenderTargetFlags(DWORD flags, bool fRelease)
{
    DWORD rtFlags = flags & 0xFFFEFFFF;
    if (m_rtFlags != rtFlags)
    {
        m_rtFlags = rtFlags;
        ReleaseResources(fRelease);
    }
}

// 0x7FF4E14A3E4 CSlaveHWndRenderTarget::SetNewUCETargetFlags
void CSlaveHWndRenderTarget::SetNewUCETargetFlags(DWORD flags, bool fRelease)
{
    if (m_createFlags != flags)
    {
        UpdateRenderTargetFlags(flags, fRelease);
        m_createFlags = flags;
    }
}

// 0x7FF4E0F6F64 CSlaveHWndRenderTarget::InvalidateInternal
HRESULT CSlaveHWndRenderTarget::InvalidateInternal(const RECT *prc)
{
    HRESULT hr = S_OK;
    if (prc->right > prc->left && prc->bottom > prc->top)
    {
        MilRectF rc;
        rc.left = static_cast<float>(prc->left);
        rc.top = static_cast<float>(prc->top);
        rc.right = static_cast<float>(prc->right);
        rc.bottom = static_cast<float>(prc->bottom);
        hr = InvalidateInternal(&rc);
        if (FAILED(hr))
            DoStackCapture(hr, 1223);
    }
    return hr;
}

// 0x7FF4E0B458C CSlaveHWndRenderTarget::InvalidateInternal
// NULL invalidates everything. Otherwise the rect joins the list and the union.
HRESULT CSlaveHWndRenderTarget::InvalidateInternal(const MilRectF *prc)
{
    HRESULT hr = S_OK;
    if (!prc)
    {
        m_fFullInvalid = true;
        m_fDirty = true;
    }
    if (!m_fFullInvalid)
    {
        hr = m_rgInvalidRects.Add(*prc);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1190);
        }
        else
        {
            CMilRectF rc;
            memcpy(&rc, prc, sizeof(rc));
            if (m_rcDirty.Union(rc))
                m_fDirty = true;
        }
    }
    return hr;
}

// 0x7FF4E0F7108 CSlaveHWndRenderTarget::InvalidateOccludedRTs
HRESULT CSlaveHWndRenderTarget::InvalidateOccludedRTs(HRESULT hr)
{
    if (hr != DXGI_STATUS_OCCLUDED)
        return hr;
    if (!m_pDesktopRT || !(m_rtFlags & 0x10))
        return DXGI_STATUS_OCCLUDED;
    HRESULT hrOccluded = m_pFullScreen->InvalidateOccludedRTs(this);
    if (hrOccluded == DXGI_STATUS_OCCLUDED)
        InvalidateInternal(static_cast<const MilRectF *>(nullptr));
    return hrOccluded;
}

// 0x7FF4E0FBDC4 CSlaveHWndRenderTarget::SetupMonitorRotation
// One rotated display: the whole desktop is drawn through a rotation.
HRESULT CSlaveHWndRenderTarget::SetupMonitorRotation(CMILFactory *pFactory, bool *pfRotated)
{
    UNREFERENCED_PARAMETER(pFactory);
    const CDisplaySet *pSet = nullptr;
    const CDisplay *pDisplay = nullptr;
    m_rotation.rotation = DISPLAYCONFIG_ROTATION_IDENTITY;
    HRESULT hr = g_DisplayManager.GetCurrentDisplaySet(&pSet);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2156);
    }
    else
    {
        if (pSet->GetDisplayCount() == 1)
        {
            hr = pSet->GetDisplay(0, &pDisplay);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2171);
                goto Cleanup;
            }
            UINT rotation = pDisplay->GetRotation();
            if (rotation == DISPLAYCONFIG_ROTATION_ROTATE90 || rotation == DISPLAYCONFIG_ROTATION_ROTATE180 ||
                rotation == DISPLAYCONFIG_ROTATION_ROTATE270)
            {
                m_rotation.rotation = rotation;
                m_rotation.uWidth = pDisplay->GetMode().Width;
                m_rotation.uHeight = pDisplay->GetMode().Height;
            }
        }
        *pfRotated = m_rotation.rotation != DISPLAYCONFIG_ROTATION_IDENTITY;
    }

Cleanup:
    if (pDisplay)
        pDisplay->GetDisplaySet()->Release();
    if (pSet)
        pSet->Release();
    return hr;
}

// 0x7FF4E0B63B8 CSlaveHWndRenderTarget::CalculateMonitorRotationTransform
bool CSlaveHWndRenderTarget::CalculateMonitorRotationTransform(CBaseMatrix *pMatrix)
{
    if (m_rotation.rotation == DISPLAYCONFIG_ROTATION_IDENTITY)
        return false;

    memcpy(pMatrix, &IdentityMatrix, sizeof(CBaseMatrix));
    switch (m_rotation.rotation)
    {
    case DISPLAYCONFIG_ROTATION_ROTATE90:
        pMatrix->Rotate(4.712389f);
        pMatrix->Translate(0.0f, static_cast<float>(static_cast<int>(m_rotation.uWidth)));
        break;
    case DISPLAYCONFIG_ROTATION_ROTATE180:
        pMatrix->Rotate(3.1415927f);
        pMatrix->Translate(static_cast<float>(static_cast<int>(m_rotation.uWidth)),
                           static_cast<float>(static_cast<int>(m_rotation.uHeight)));
        break;
    case DISPLAYCONFIG_ROTATION_ROTATE270:
        pMatrix->Rotate(1.5707964f);
        pMatrix->Translate(static_cast<float>(static_cast<int>(m_rotation.uHeight)), 0.0f);
        break;
    }
    return true;
}

// 0x7FF4E0FBEB4 CSlaveHWndRenderTarget::ReleaseResources
void CSlaveHWndRenderTarget::ReleaseResources(bool fReleaseDeviceDependent)
{
    if (m_pComposeTop)
    {
        delete m_pComposeTop;
        m_pComposeTop = nullptr;
    }
    if (fReleaseDeviceDependent)
    {
        for (SIZE_T i = m_deviceDependentResources.GetCount(); i != 0; i--)
            m_deviceDependentResources[i - 1]->ReleaseDeviceResources();
        ReleaseDrawingContext();
    }
    if (m_pDesktopRT && (m_rtFlags & 0x10))
        m_pFullScreen->ReleaseResourcesForDisplayChange();
    if (m_pDesktopRT)
    {
        m_pDesktopRT->Release();
        m_pDesktopRT = nullptr;
    }
    if (m_pRenderInterface)
    {
        m_pRenderInterface->Release();
        m_pRenderInterface = nullptr;
    }
    if (m_pFullScreen)
    {
        m_pFullScreen->Release();
        m_pFullScreen = nullptr;
    }
    CComposition *pComposition = m_pComposition;
    pComposition->m_presentHistory.FlushPresentHistory();
    if (pComposition->m_pSurfaceManager)
        pComposition->m_pSurfaceManager->ResetPresentHistory();
}

// 0x7FF4E0FD990 CSlaveHWndRenderTarget::ReleaseInternalSwapChainResources
// The first frame after this renders and presents everything.
void CSlaveHWndRenderTarget::ReleaseInternalSwapChainResources(bool fReleaseDeviceDependent)
{
    ReleaseResources(fReleaseDeviceDependent);
    if (m_hwnd && IsWindow(m_hwnd))
        ::InvalidateRect(m_hwnd, nullptr, FALSE);
    m_fNeedsFullRender = true;
    m_fFullInvalid = true;
    m_rcAccumulated = CMilRectF::sc_rcInfinite;
    m_rgInvalidRects.Reset();
    m_rgInvalidRects.Add(m_rcAccumulated);
    m_fHasAccumulatedRects = false;
    m_fSettingsChanged = true;
    m_fDirty = false;
    m_rcDirty = CMilRectF::sc_rcInfinite;
}

// 0x7FF4E0B5860 CSlaveHWndRenderTarget::EnsureRenderTargetInternal
HRESULT CSlaveHWndRenderTarget::EnsureRenderTargetInternal()
{
    HRESULT hr = S_OK;
    if (m_fWindowGone)
        return hr;

    if (!(m_rtFlags & 0x10))
    {
        BOOL fEnabled = FALSE;
        DWORD flags = m_createFlags;
        hr = DWMAPI::DwmIsCompositionEnabled(&fEnabled);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1031);
            return hr;
        }
        SetNewUCETargetFlags(fEnabled ? (flags | 0x1000) : (flags & ~0x1000u), false);
    }

    if (!m_pDesktopRT)
    {
        DWORD flags = m_rtFlags;
        UINT line;
        ETW_EVENT(Template_x, EVTDESC_ETWGUID_DESKTOPRTCREATE_Start, reinterpret_cast<UINT64>(m_hwnd));
        CMILFactory *pFactory = m_pComposition->GetFactory();
        if (flags & 0x10)
        {
            bool fRotated;
            hr = SetupMonitorRotation(pFactory, &fRotated);
            if (FAILED(hr))
            {
                line = 1063;
                goto Failed;
            }
            if (fRotated)
                flags |= 0x800;
        }

        hr = pFactory->CreateDesktopRenderTarget(m_guidKey, m_hwnd,
                                                 static_cast<MilWindowLayerType::Enum>(m_windowLayerType), flags,
                                                 &m_pDesktopRT);
        if (FAILED(hr))
        {
            line = 1074;
            goto Failed;
        }
        hr = m_pDesktopRT->QueryInterface(IID_IRenderTargetInternal, reinterpret_cast<void **>(&m_pRenderInterface));
        if (FAILED(hr))
        {
            line = 1077;
            goto Failed;
        }
        if (flags & 0x10)
        {
            hr = m_pDesktopRT->QueryInterface(IID_IDesktopFullScreenInternal, reinterpret_cast<void **>(&m_pFullScreen));
            if (FAILED(hr))
            {
                line = 1082;
                goto Failed;
            }
        }
        ETW_EVENT(Template_x, EVTDESC_ETWGUID_DESKTOPRTCREATE_Stop, reinterpret_cast<UINT64>(m_hwnd));

        m_fNeedsFullRender = true;
        m_fSettingsChanged = true;
        hr = m_pComposition->m_logicalSurfaces.EnsureTextures();
        if (FAILED(hr))
        {
            line = 1092;
            goto Failed;
        }
        hr = m_pComposition->GetSfmSurfaceManager()->EnsureTexturesForFlipModelSurfaces();
        if (FAILED(hr))
        {
            line = 1093;
            goto Failed;
        }
        goto Done;

    Failed:
        DoStackCapture(hr, line);
        return hr;
    }

Done:
    if (!(m_createFlags & 0x10))
    {
        hr = UpdateWindowSettingsInternal();
        if (FAILED(hr))
            DoStackCapture(hr, 1105);
    }
    return hr;
}

// 0x7FF4E14A07C CSlaveHWndRenderTarget::CalculateWindowRect
// The client area in screen coordinates. The SetLastError(0) before each call is the original's.
HRESULT CSlaveHWndRenderTarget::CalculateWindowRect()
{
    HRESULT hr = S_OK;
    RECT rc;
    POINT ptTopLeft, ptBottomRight;
    UINT line;

    SetLastError(0);
    if (!GetClientRect(m_hwnd, &rc))
    {
        line = 672;
        goto Failed;
    }
    ptTopLeft.x = rc.left;
    ptTopLeft.y = rc.top;
    SetLastError(0);
    if (!ClientToScreen(m_hwnd, &ptTopLeft))
    {
        line = 678;
        goto Failed;
    }
    ptBottomRight.x = rc.right;
    ptBottomRight.y = rc.bottom;
    SetLastError(0);
    if (!ClientToScreen(m_hwnd, &ptBottomRight))
    {
        line = 683;
        goto Failed;
    }
    // Mirrored windows have their corners swapped.
    m_rcWindow[0] = static_cast<float>(ptBottomRight.x < ptTopLeft.x ? ptBottomRight.x : ptTopLeft.x);
    m_rcWindow[2] = static_cast<float>(ptBottomRight.x < ptTopLeft.x ? ptTopLeft.x : ptBottomRight.x);
    m_rcWindow[1] = static_cast<float>(ptTopLeft.y);
    m_rcWindow[3] = static_cast<float>(ptBottomRight.y);
    return S_OK;

Failed:
    {
        DWORD dwError = GetLastError();
        hr = HRESULT_FROM_WIN32(dwError);
        if (hr >= 0)
            hr = MILERR_WIN32ERROR;
        DoStackCapture(hr, line);
    }
    DoStackCapture(MILERR_GENERIC_IGNORE, 714);
    return MILERR_GENERIC_IGNORE;
}

// 0x7FF4E14A410 CSlaveHWndRenderTarget::UpdateWindowSettingsInternal
HRESULT CSlaveHWndRenderTarget::UpdateWindowSettingsInternal()
{
    HRESULT hr;
    if (m_fIsChild)
    {
        hr = CalculateWindowRect();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1133);
            return hr;
        }
    }
    hr = m_pDesktopRT->SetPosition(reinterpret_cast<const MilRectF *>(m_rcWindow));
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1144);
        return hr;
    }
    if (m_fSettingsChanged)
    {
        hr = m_pDesktopRT->UpdatePresentProperties(m_transparencyMode, m_constantAlpha, m_colorKey);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1154);
            return hr;
        }
        m_fSettingsChanged = false;
        m_fPresentNeeded = true;
    }
    return hr;
}

// 0x7FF4E11B398 CSlaveHWndRenderTarget::SetScreenAccessDenied
void CSlaveHWndRenderTarget::SetScreenAccessDenied()
{
    if (!(m_createFlags & 0x10))
        m_fScreenAccessDenied = true;
}

// 0x7FF4E0B3AE0 CSlaveHWndRenderTarget::HandleWindowErrors
// What a failure means for this window; most become S_OK with the next frame redrawing everything.
HRESULT CSlaveHWndRenderTarget::HandleWindowErrors(HRESULT hrIn)
{
    HRESULT hr = hrIn;
    HRESULT hrResult = hrIn;
    if (hrIn < 0)
    {
        if (m_hwnd && !IsWindow(m_hwnd))
        {
            hr = HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE);
            DoStackCapture(hr, 1251);
        }

        switch (hr)
        {
        case HRESULT_FROM_WIN32(ERROR_INVALID_WINDOW_HANDLE):
            m_fWindowGone = true;
            ReleaseResources(true);
            hrResult = S_OK;
            break;
        case HRESULT_FROM_WIN32(ERROR_INCORRECT_SIZE):
            if (m_hwnd && IsWindow(m_hwnd))
                ::InvalidateRect(m_hwnd, nullptr, FALSE);
            hrResult = S_OK;
            break;
        case MILERR_SCREENACCESSDENIED:
            SetScreenAccessDenied();
            if (m_hwnd && IsWindow(m_hwnd))
                ::InvalidateRect(m_hwnd, nullptr, FALSE);
            hrResult = S_OK;
            break;
        case MILERR_DISPLAYFORMATNOTSUPPORTED:
        case MILERR_GENERIC_IGNORE:
            ReleaseResources(true);
            hrResult = S_OK;
            break;
        case MILERR_NO_HARDWARE_DEVICE:
            ReleaseResources(true);
            SetScreenAccessDenied();
            if (m_hwnd && IsWindow(m_hwnd))
                ::InvalidateRect(m_hwnd, nullptr, FALSE);
            hrResult = MILERR_NO_HARDWARE_DEVICE;
            break;
        case MILERR_NEED_RECREATE_AND_PRESENT:
            if (WinSqmIsOptedIn_CachedInDwm())
                CDwmCoreWinSqm::RecordDisplayDriverName();
        case MILERR_DISPLAYSTATEINVALID:
            ReleaseResources(true);
            SetScreenAccessDenied();
            if (m_hwnd && IsWindow(m_hwnd))
                ::InvalidateRect(m_hwnd, nullptr, FALSE);
            hrResult = MILERR_DISPLAYSTATEINVALID;
            break;
        default:
            ReleaseResources(true);
            break;
        }
        m_fNeedsFullRender = true;
        m_fSettingsChanged = true;
    }

    if (hrResult == DXGI_STATUS_OCCLUDED)
        return InvalidateOccludedRTs(DXGI_STATUS_OCCLUDED);
    return hrResult;
}

// 0x7FF4E0C1BA0 CSlaveHWndRenderTarget::Render
HRESULT CSlaveHWndRenderTarget::Render(bool *pfPresentNeeded)
{
    HRESULT hr = EnsureRenderTargetInternal();
    UINT line;
    if (FAILED(hr))
    {
        line = 86;
        goto Failed;
    }

    CDrawingContext *pContext;
    pContext = nullptr;
    hr = GetDrawingContext(&pContext, true);
    if (FAILED(hr))
    {
        line = 89;
        goto Failed;
    }

    if (m_pDesktopRT && m_fRenderingEnabled && !m_fScreenAccessDenied && !m_fWindowGone)
    {
        UINT cInvalid = 0;
        const MilRectF *prgInvalid = nullptr;
        if (m_hwnd)
        {
            hr = m_pDesktopRT->GetInvalidRegions(&prgInvalid, &cInvalid);
            if (FAILED(hr))
            {
                line = 109;
                goto Failed;
            }
        }

        if (!(m_createFlags & 8))
            m_fNeedsFullRender = true;

        if (m_pRoot)
        {
            CMilRectF rcBounds;
            CBaseMatrix matRotation;
            int fPresentAll = 0;
            m_pDesktopRT->GetBounds(&rcBounds);
            bool fRotated = CalculateMonitorRotationTransform(&matRotation);
            hr = pContext->BeginFrame(m_pDesktopRT, m_fFlag178, fRotated ? &matRotation : nullptr);
            if (FAILED(hr))
            {
                line = 181;
                goto Failed;
            }

            bool fOcclusion = (m_createFlags & 0x10000) || g_fForceOcclusionOptimization;
            hr = pContext->Render(m_pRoot, m_pDesktopRT, &m_clearColor, rcBounds, m_fNeedsFullRender, cInvalid, prgInvalid,
                                  &fPresentAll, m_fFlag178, m_fDirty, fOcclusion, m_createFlags,
                                  m_fHasAccumulatedRects ? &m_rcAccumulated : nullptr,
                                  m_fHasAccumulatedRects ? &m_rgInvalidRects : nullptr);
            if (FAILED(hr))
            {
                line = 213;
                goto Failed;
            }
            if (g_LockAndReadTarget)
                m_pRenderInterface->ReadTexture();

            CMilRectF rcOverdraw;
            memset(&rcOverdraw, 0, sizeof(rcOverdraw));
            if (m_pComposeTop)
            {
                if (m_fNeedsFullRender)
                {
                    hr = m_pComposeTop->FullRender(pContext);
                    if (FAILED(hr))
                    {
                        line = 232;
                        goto Failed;
                    }
                }
                else
                {
                    hr = m_pComposeTop->Render(pContext, &rcOverdraw);
                    if (FAILED(hr))
                    {
                        line = 237;
                        goto Failed;
                    }
                }
                if (g_LockAndReadTarget)
                    m_pRenderInterface->ReadTexture();
            }

            pContext->EndFrame(false);
            if (m_fDirty)
                m_rgInvalidRects.Reset();

            UINT cDirty = pContext->GetDirtyRectCount();
            const MilRectF *prgDirty = pContext->GetDirtyRects();
            for (UINT i = 0; i < cDirty; i++)
            {
                if (!m_fNeedsFullRender && !fPresentAll)
                {
                    hr = InvalidateInternal(&prgDirty[i]);
                    if (FAILED(hr))
                    {
                        line = 267;
                        goto Failed;
                    }
                }
                if (m_pComposeTop)
                    m_pComposeTop->SubtractOverdraw(&prgDirty[i]);
            }

            if (!m_fNeedsFullRender && !fPresentAll)
            {
                if (rcOverdraw.left < rcOverdraw.right && rcOverdraw.top < rcOverdraw.bottom)
                {
                    hr = InvalidateInternal(&rcOverdraw);
                    if (FAILED(hr))
                    {
                        line = 289;
                        goto Failed;
                    }
                }
            }
            else
            {
                hr = InvalidateInternal(static_cast<const MilRectF *>(nullptr));
                if (FAILED(hr))
                {
                    line = 297;
                    goto Failed;
                }
            }
            if (m_pComposeTop)
                m_pComposeTop->NewContentRendered();
        }
        else if (m_fNeedsFullRender)
        {
            hr = m_pDesktopRT->Clear(&m_clearColor, nullptr);
            if (FAILED(hr))
            {
                line = 130;
                goto Failed;
            }
            hr = InvalidateInternal(static_cast<const MilRectF *>(nullptr));
            if (FAILED(hr))
            {
                line = 136;
                goto Failed;
            }
            m_fPresentNeeded = true;
        }

        if (m_fDirty)
        {
            bool fInvalidate = true;
            if ((m_createFlags & 8) && (m_createFlags & 0x400))
            {
                m_fHasAccumulatedRects = true;
                if (!m_fFullInvalid)
                {
                    m_rcAccumulated = m_rcDirty;
                }
                else
                {
                    m_pDesktopRT->GetBounds(&m_rcAccumulated);
                    m_rgInvalidRects.Reset();
                    hr = m_rgInvalidRects.Add(m_rcAccumulated);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 350);
                        fInvalidate = false;
                    }
                }
            }
            if (!fInvalidate)
                goto Done;

            hr = m_pDesktopRT->Invalidate(m_fFullInvalid ? nullptr : &m_rcDirty);
            if (FAILED(hr))
            {
                line = 359;
                goto Failed;
            }
            memset(&m_rcDirty, 0, sizeof(m_rcDirty));
            m_fFullInvalid = false;
            m_fDirty = false;
            m_fPresentNeeded = true;
            if (g_LockAndReadTarget)
                m_pRenderInterface->ReadTexture();
        }
    }

    if (!m_fPresentNeeded)
        m_fNeedsFullRender = false;
    *pfPresentNeeded = m_fPresentNeeded;
    goto Done;

Failed:
    DoStackCapture(hr, line);
Done:
    if (FAILED(hr))
        m_fPresentNeeded = false;
    return HandleWindowErrors(hr);
}

// 0x7FF4E0C2528 CSlaveHWndRenderTarget::Present
HRESULT CSlaveHWndRenderTarget::Present()
{
    HRESULT hr = S_OK;
    m_fPresentNeeded = false;
    if (m_pDesktopRT && m_fRenderingEnabled && !m_fScreenAccessDenied && !m_fWindowGone)
    {
        hr = m_pDesktopRT->Present(nullptr);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 422);
            return HandleWindowErrors(hr);
        }
        if (g_uMilPerfInstrumentationFlags & 2)
            PostMessageW(m_hwnd, WM_USER, 123, 456);
    }
    m_fNeedsFullRender = false;
    return HandleWindowErrors(hr);
}

// ---------------------------------------------------------------------------------------------------------------------
// The frame loop's calls.

static const HRESULT s_rgNoDeviceIgnore[] = { MILERR_NO_HARDWARE_DEVICE };     // 0x7FF4E17F9D8
static const HRESULT s_rgCheckIgnore[] = { MILERR_NO_HARDWARE_DEVICE, MILERR_DISPLAYSTATEINVALID };                        // 0x7FF4E1781B8

// 0x7FF4E0B3EB4 CSlaveHWndRenderTarget::ForceNewDisplayState
// The "display set changed" flag releases the swap chain once.
bool CSlaveHWndRenderTarget::ForceNewDisplayState()
{
    if (!m_fRecreateDisplaySet)
        return false;
    m_fRecreateDisplaySet = false;
    ReleaseInternalSwapChainResources(true);
    return true;
}

// 0x7FF4E0B3050 CSlaveHWndRenderTarget::CheckDeviceState
HRESULT CSlaveHWndRenderTarget::CheckDeviceState()
{
    HRESULT hr = S_OK;
    if (!m_fRenderingEnabled || m_fWindowGone)
    {
        hr = MILERR_NO_HARDWARE_DEVICE;
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgCheckIgnore, ARRAYSIZE(s_rgCheckIgnore), hr, 2083);
    }
    else
    {
        if (!m_pDesktopRT)
        {
            hr = EnsureRenderTargetInternal();
            if (FAILED(hr))
                MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgCheckIgnore, ARRAYSIZE(s_rgCheckIgnore),
                                          hr, 2067);
        }
        if (m_pDesktopRT && (m_rtFlags & 0x10))
        {
            hr = m_pFullScreen->CheckPresentationState(this);
            if (FAILED(hr))
                MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgCheckIgnore, ARRAYSIZE(s_rgCheckIgnore),
                                          hr, 2078);
        }
    }
    HandleWindowErrors(hr);
    return hr;
}

// 0x7FF4E0C19E8 CSlaveHWndRenderTarget::WaitForVBlank
HRESULT CSlaveHWndRenderTarget::WaitForVBlank()
{
    if (!m_fRenderingEnabled || m_fWindowGone || !m_pDesktopRT)
    {
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore, ARRAYSIZE(s_rgNoDeviceIgnore),
                                  MILERR_NO_HARDWARE_DEVICE, 1416);
        return MILERR_NO_HARDWARE_DEVICE;
    }
    HRESULT hr = m_pDesktopRT->WaitForVBlank();
    if (FAILED(hr))
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore, ARRAYSIZE(s_rgNoDeviceIgnore), hr,
                                  1412);
    return hr;
}

// 0x7FF4E0B3E4C CSlaveHWndRenderTarget::GetPresentStatistics
HRESULT CSlaveHWndRenderTarget::GetPresentStatistics(UINT *pcDisplays, DXGI_FRAME_STATISTICS *pStats)
{
    HRESULT hr;
    if (!m_fRenderingEnabled || m_fWindowGone || !m_pDesktopRT)
    {
        *pcDisplays = 0;
        hr = MILERR_NO_HARDWARE_DEVICE;
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore, ARRAYSIZE(s_rgNoDeviceIgnore), hr,
                                  1551);
    }
    else
    {
        hr = m_pDesktopRT->GetPresentStatistics(pcDisplays, pStats);
        if (FAILED(hr))
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore, ARRAYSIZE(s_rgNoDeviceIgnore),
                                      hr, 1553);
    }
    HandleWindowErrors(hr);
    return hr;
}

// 0x7FF4E0C34F0 CSlaveHWndRenderTarget::GetLastPresentCount
HRESULT CSlaveHWndRenderTarget::GetLastPresentCount(UINT *pcDisplays, UINT *pPresentCounts)
{
    HRESULT hr;
    if (!m_fRenderingEnabled || m_fWindowGone || !m_pDesktopRT)
    {
        *pcDisplays = 0;
        hr = MILERR_NO_HARDWARE_DEVICE;
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore, ARRAYSIZE(s_rgNoDeviceIgnore), hr,
                                  1584);
    }
    else
    {
        hr = m_pDesktopRT->GetLastPresentCount(pcDisplays, pPresentCounts);
        if (FAILED(hr))
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDeviceIgnore, ARRAYSIZE(s_rgNoDeviceIgnore),
                                      hr, 1586);
    }
    HandleWindowErrors(hr);
    return hr;
}

// 0x7FF4E14A4B0 CSlaveHWndRenderTarget::GetNumberOfDisplays
HRESULT CSlaveHWndRenderTarget::GetNumberOfDisplays(UINT *pcDisplays)
{
    HRESULT hr;
    if (!m_fRenderingEnabled || m_fWindowGone || !m_pDesktopRT)
    {
        *pcDisplays = 0;
        hr = MILERR_NO_HARDWARE_DEVICE;
        DoStackCapture(hr, 1614);
    }
    else
    {
        hr = m_pDesktopRT->GetNumberOfDisplays(pcDisplays);
        if (FAILED(hr))
            DoStackCapture(hr, 1616);
    }
    HandleWindowErrors(hr);
    return hr;
}

// 0x7FF4E0C35C8 CSlaveHWndRenderTarget::AdvanceFrame
void CSlaveHWndRenderTarget::AdvanceFrame(UINT frame)
{
    if (m_fRenderingEnabled && !m_fWindowGone && m_pDesktopRT)
        m_pDesktopRT->AdvanceFrame(frame);
}

// 0x7FF4E0F71C0 CSlaveHWndRenderTarget::DestroyReleasedVideoMemoryResources
void CSlaveHWndRenderTarget::DestroyReleasedVideoMemoryResources()
{
    if (m_fRenderingEnabled && !m_fWindowGone && m_pDesktopRT)
        m_pDesktopRT->DestroyReleasedVideoMemoryResources();
}

// 0x7FF4E117310 CSlaveHWndRenderTarget::TryReleaseNonResidentVideoMemoryResources
void CSlaveHWndRenderTarget::TryReleaseNonResidentVideoMemoryResources()
{
    if (m_fRenderingEnabled && !m_fWindowGone && m_pDesktopRT && !m_hwnd && (m_createFlags & 0x10))
        m_pDesktopRT->TryReleaseNonResidentVideoMemoryResources();
}

// 0x7FF4E1167F0 CSlaveHWndRenderTarget::KeepOnlyFullValidRealizations
bool CSlaveHWndRenderTarget::KeepOnlyFullValidRealizations(CBitmap *pBitmap)
{
    if (m_fRenderingEnabled && !m_fWindowGone && m_pDesktopRT)
        return m_pDesktopRT->KeepOnlyFullValidRealizations(pBitmap);
    return false;
}

// 0x7FF4E11C4F0 CSlaveHWndRenderTarget::AddNewComposeTopContent
HRESULT CSlaveHWndRenderTarget::AddNewComposeTopContent(CMilImageSource *pSource, CMilGeometryDuce *pGeometry,
                                                        const CMILMatrix &matrix)
{
    if (!m_pComposeTop)
    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CComposeTop));
        m_pComposeTop = pv ? new (pv) CComposeTop() : nullptr;
        if (!m_pComposeTop)
        {
            DoStackCapture(E_OUTOFMEMORY, 1707);
            return E_OUTOFMEMORY;
        }
    }
    m_pComposeTop->AddNewContent(pSource, pGeometry, matrix);

    CDrawingContext *pContext = nullptr;
    HRESULT hr = GetDrawingContext(&pContext, true);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1725);
        return hr;
    }
    pContext->MarkComposeTopContent();
    return hr;
}

// 0x7FF4E10E50C CSlaveHWndRenderTarget::RenderForCapture
// A whole frame through a private drawing context, into the back buffer, with render parameter 1 pushed.
HRESULT CSlaveHWndRenderTarget::RenderForCapture(const CMilRectF *prc)
{
    CDrawingContext *pContext = nullptr;
    MilVisualRenderParameter parameter;
    int fPresentAll = 0;
    HRESULT hr = CDrawingContext::Create(m_pComposition, &pContext);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1765);
    }
    else
    {
        memset(&parameter, 0, sizeof(parameter));
        parameter.type = 1;
        parameter.uValue10 = 1;
        MilVisualRenderParameter *pParameter = &parameter;
        hr = m_pComposition->GetRenderParameterStack(1)->Push(pParameter);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1774);
        }
        else
        {
            UINT line = 0;
            CBaseMatrix matRotation;
            bool fRotated = CalculateMonitorRotationTransform(&matRotation);
            hr = pContext->BeginFrame(m_pDesktopRT, m_fFlag178, fRotated ? &matRotation : nullptr);
            if (FAILED(hr))
            {
                line = 1793;
            }
            else
            {
                bool fOcclusion = (m_createFlags & 0x10000) || g_fForceOcclusionOptimization;
                hr = pContext->Render(m_pRoot, m_pDesktopRT, &m_clearColor, *prc, true, 0, nullptr, &fPresentAll,
                                      m_fFlag178, false, fOcclusion, m_createFlags, nullptr, nullptr);
                if (FAILED(hr))
                {
                    line = 1807;
                }
                else
                {
                    if (m_pComposeTop)
                    {
                        hr = m_pComposeTop->FullRender(pContext);
                        if (FAILED(hr))
                            line = 1820;
                    }
                    if (SUCCEEDED(hr))
                        pContext->EndFrame(false);
                }
            }
            if (FAILED(hr))
                DoStackCapture(hr, line);
            m_pComposition->GetRenderParameterStack(1)->Pop();
        }
    }
    if (pContext)
        pContext->ReleaseReference();
    return hr;
}

// 0x7FF4E10C6E4 CSlaveHWndRenderTarget::CompleteCaptureResponse
// Renders the rect (with room for a blur when the root has blur), copies it into a new section and sends that to the
// client. The rect is presented again later, since the capture left it in the back buffer.
HRESULT CSlaveHWndRenderTarget::CompleteCaptureResponse(IMilServerChannel *pChannel, const MilPointAndSizeL &rect,
                                                        DXGI_FORMAT format, HRESULT *phrCapture)
{
    HRESULT hr;
    CCaptureBitmap *pCapture = nullptr;
    IRenderTargetInternal *pInternal = nullptr;
    HANDLE hSection = nullptr;
    CMilRectF rcRender;
    CMilRectF rcBounds;
    MIL_MESSAGE message;
    *phrCapture = S_OK;

    if (!m_pDesktopRT)
    {
        hr = MILERR_DISPLAYSTATEINVALID;
        DoStackCapture(hr, 1874);
    }
    else
    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CCaptureBitmap));
        pCapture = pv ? new (pv) CCaptureBitmap(&rect, format, &m_rotation) : nullptr;
        if (!pCapture)
        {
            hr = E_OUTOFMEMORY;
            DoStackCapture(hr, 1885);
        }
        else
        {
            UINT line = 0;
            hr = pCapture->Init();
            if (FAILED(hr))
            {
                line = 1886;
                goto CaptureFailed;
            }
            m_pDesktopRT->GetBounds(&rcBounds);
            hr = pCapture->GetRenderRect((m_pRoot->m_dirtyFlags & 0x60) != 0, &rcBounds, &rcRender);
            if (FAILED(hr))
            {
                line = 1896;
                goto CaptureFailed;
            }
            hr = RenderForCapture(&rcRender);
            if (FAILED(hr))
            {
                line = 1903;
                goto CaptureFailed;
            }
            hr = GetRenderInterface(true, &pInternal);
            if (FAILED(hr))
            {
                line = 1908;
                goto CaptureFailed;
            }
            hr = pCapture->CopyBitsFromBackBuffer(pInternal);
            if (FAILED(hr))
            {
                line = 1909;
                goto CaptureFailed;
            }
            if (m_fHasAccumulatedRects)
            {
                m_rcAccumulated.Union(rcRender);
                hr = m_rgInvalidRects.Add(rcRender);
            }
            else
            {
                m_rcAccumulated = rcRender;
                m_rgInvalidRects.Add(rcRender);
                m_fHasAccumulatedRects = true;
            }
            goto CaptureDone;

        CaptureFailed:
            DoStackCapture(hr, line);
        }
    }

CaptureDone:
    if (FAILED(hr))
        *phrCapture = hr;

    memset(&message, 0, sizeof(message));
    message.type = MilMessageClass::CaptureBitsReply;
    if (pCapture)
    {
        hSection = pCapture->TakeSection();
        message.captureBits.hSection = hSection;
        message.captureBits.cbSection = pCapture->GetSectionSize();
        message.captureBits.uParam = pCapture->GetFormat();
    }
    hr = pChannel->PostMessageToChannel(&message);
    if (FAILED(hr))
        DoStackCapture(hr, 1963);
    else
        hSection = nullptr;

    if (pInternal)
        pInternal->Release();
    if (pCapture)
    {
        pCapture->~CCaptureBitmap();
        WPF::g_pProcessHeap->Free(pCapture);
    }
    if (hSection)
        CloseHandle(hSection);
    return hr;
}

// 0x7FF4E14A524 CSlaveHWndRenderTarget::CaptureResponseFailure
HRESULT CSlaveHWndRenderTarget::CaptureResponseFailure(IMilServerChannel *pChannel, UINT reserved, HRESULT hrFailure)
{
    UNREFERENCED_PARAMETER(reserved);
    MIL_MESSAGE message;
    memset(&message, 0, sizeof(message));
    message.type = MilMessageClass::CaptureBitsReply;
    message.captureBits.hr = hrFailure;
    HRESULT hr = pChannel->PostMessageToChannel(&message);
    if (FAILED(hr))
        DoStackCapture(hr, 2007);
    return hr;
}
