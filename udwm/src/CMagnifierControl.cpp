#include "CMagnifierControl.h"
#include "CDesktopManager.h"
#include "CFullScreenMagnifier.h"
#include "CMagnifier.h"
#include "CResource.h"
#include "CTopLevelWindow.h"
#include "CVisual.h"
#include "CWindowData.h"
#include "Globals.h"

typedef CGenericTableMap<HWND, CMagnifierControl::MagnifierTableElement> MagnifierTable;

// The magnifier messages (docs/CMagnifierControl.md); sizes are checked exactly.
#pragma pack(push, 4)

struct MILCMD_DWM_MAGNIFIER_CREATE                  // 0x40000047
{
    DWMCMD Type;
    HWND hwnd;                                      // +0x04
    int flags;                                      // +0x0C
};
static_assert(sizeof(MILCMD_DWM_MAGNIFIER_CREATE) == 16, "MAGNIFIER_CREATE");

struct MILCMD_DWM_MAGNIFIER_SETCOLOREFFECT          // 0x40000049
{
    DWMCMD Type;
    ULONGLONG hwnd;                                 // +0x04
    MilColorTransform transform;                    // +0x0C
};
static_assert(sizeof(MILCMD_DWM_MAGNIFIER_SETCOLOREFFECT) == 112, "MAGNIFIER_SETCOLOREFFECT");

struct MILCMD_DWM_MAGNIFIER_SETWINDOWFILTERLIST     // 0x4000004A
{
    DWMCMD Type;
    UINT reserved;
    ULONGLONG hwnd;                                 // +0x08
    MAGN_FILTERLIST list;                           // +0x10
};
static_assert(sizeof(MILCMD_DWM_MAGNIFIER_SETWINDOWFILTERLIST) == 232, "MAGNIFIER_SETWINDOWFILTERLIST");

struct MILCMD_DWM_MAGNIFIER_SETRENDERTARGETTEXTURES // 0x4000004B
{
    DWMCMD Type;
    UINT reserved;
    ULONGLONG hwnd;                                 // +0x08
    MAGN_ADAPTERTEXTURES textures;                  // +0x10
};
static_assert(sizeof(MILCMD_DWM_MAGNIFIER_SETRENDERTARGETTEXTURES) == 224, "MAGNIFIER_SETRENDERTARGETTEXTURES");

struct MILCMD_DWM_MAGNIFIER_CAPTURERTBITS           // 0x4000004C (sync); the reply is written over it
{
    DWMCMD Type;
    DWORD dwFlags;                                  // +0x04
    MAGN_UPDATE_TEXTURES_PARAM param;               // +0x08
    ULONGLONG hwnd;                                 // +0x30
    ULONGLONG qwParam;                              // +0x38
};
static_assert(sizeof(MILCMD_DWM_MAGNIFIER_CAPTURERTBITS) == 64, "MAGNIFIER_CAPTURERTBITS");

struct MILCMD_DWM_MAGNIFIER_SETDESKTOPCOLOREFFECT   // 0x4000004E; PORT10: also OpenDWM's colour filter, 0x4F000025
{
    DWMCMD Type;
    MilColorTransform transform;                    // +0x04
};
static_assert(sizeof(MILCMD_DWM_MAGNIFIER_SETDESKTOPCOLOREFFECT) == 104, "MAGNIFIER_SETDESKTOPCOLOREFFECT");

struct MILCMD_DWM_MAGNIFIER_SETDESKTOPFACTOR        // 0x4000004F
{
    DWMCMD Type;
    double factor;                                  // +0x04
    int dx;                                         // +0x0C
    int dy;                                         // +0x10
};
static_assert(sizeof(MILCMD_DWM_MAGNIFIER_SETDESKTOPFACTOR) == 20, "MAGNIFIER_SETDESKTOPFACTOR");

// PORT10: OpenDWM's own kernel messages for the slicer (docs/magnifier-plan.md §8.3), from dwm.exe's translator.
struct MILCMD_OPENDWM_MAGNIFIER_SETSLICER           // 0x4F000017 (10240's 0x40000068 without its desktop id)
{
    DWMCMD Type;
    ULONGLONG hwnd;                                 // +0x04
    MAGN_SLICER_PARAM param;                        // +0x0C
};
static_assert(sizeof(MILCMD_OPENDWM_MAGNIFIER_SETSLICER) == 36, "OPENDWM MAGNIFIER_SETSLICER");

struct MILCMD_OPENDWM_MAGNIFIER_CAPTURERTBITS       // 0x4F000018 (sync); the reply (44 bytes) is written over it
{
    MILCMD_DWM_MAGNIFIER_CAPTURERTBITS capture;     // +0x00 Windows 7's request
    BOOL fSlicer;                                   // +0x40 the slicer's result instead of a capture
};
static_assert(sizeof(MILCMD_OPENDWM_MAGNIFIER_CAPTURERTBITS) == 68, "OPENDWM MAGNIFIER_CAPTURERTBITS");

#pragma pack(pop)

const HRESULT MILERR_BADMESSAGE = (HRESULT)0x88980403;

// 0x7FF72FECD28 and its siblings: a missing magnifier or window is not reported.
static const LONG c_rgIgnoreNotFound[] = { HRESULT_FROM_WIN32(ERROR_NOT_FOUND) };
#define TRACE_NOTFOUND(hr, line) \
    MilInstrumentationCheckHR(5, c_rgIgnoreNotFound, ARRAYSIZE(c_rgIgnoreNotFound), (hr), (line))

// 0x7FF72FB5D88 CMagnifierControl::SetRenderTarget
HRESULT CMagnifierControl::SetRenderTarget(CResource *pRenderTarget)
{
    ReplaceInterface(m_pRenderTarget, pRenderTarget);
    HRESULT hr = m_pFullScreen->SetRenderTarget(pRenderTarget);
    if (FAILED(hr))
        MilTrace(hr, 0x24C);
    return hr;
}

// 0x7FF72FB6AD0 CMagnifierControl::CMagnifierControl
CMagnifierControl::CMagnifierControl(MIL_CHANNEL__ *pChannel, CResource *pRenderTarget, CVisual *pDesktopVisual,
                                     CVisual *pMagWindowVisual)
    : m_pChannel(pChannel)
{
    MagnifierTable::Initialize(&m_magnifiers);
    ReplaceInterface(m_pRenderTarget, pRenderTarget);
    ReplaceInterface(m_pDesktopVisual, pDesktopVisual);
    ReplaceInterface(m_pMagWindowVisual, pMagWindowVisual);
}

// 0x7FF72FB94C4 CMagnifierControl::Create
HRESULT CMagnifierControl::Create(MIL_CHANNEL__ *pChannel, CResource *pRenderTarget, CVisual *pDesktopVisual,
                                  CVisual *pMagWindowVisual, CMagnifierControl **ppControl)
{
    CMagnifierControl *pControl = HeapNew<CMagnifierControl>(pChannel, pRenderTarget, pDesktopVisual, pMagWindowVisual);
    if (!pControl)
    {
        MilTrace(E_OUTOFMEMORY, 0x63);
        return E_OUTOFMEMORY;
    }
    HRESULT hr = pControl->Initialize();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x65);
    }
    else
    {
        *ppControl = pControl;
        pControl->AddRef();
    }
    pControl->Release();
    return hr;
}

// 0x7FF72FB956C CMagnifierControl::Initialize
// The magnifier root holds the scene root; CDesktopManager puts it under the colour root.
HRESULT CMagnifierControl::Initialize()
{
    HRESULT hr = CVisual::Create(m_pChannel, &m_pMagRootVisual);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x83);
        return hr;
    }
    hr = m_pMagRootVisual->AddChild(m_pMagWindowVisual, true);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x85);
        return hr;
    }
    hr = CFullScreenMagnifier::Create(m_pChannel, m_pRenderTarget, m_pDesktopVisual, &m_pFullScreen);
    if (FAILED(hr))
        MilTrace(hr, 0x8F);
    return hr;
}

// 0x7FF72FC07B0 CMagnifierControl::~CMagnifierControl
CMagnifierControl::~CMagnifierControl()
{
    ReleaseInterface(m_pDesktopVisual);
    ReleaseInterface(m_pMagWindowVisual);
    ReleaseInterface(m_pFullScreen);
    ReleaseInterface(m_pRenderTarget);
    m_pChannel = nullptr;
    for (;;)
    {
        void *pRestartKey = nullptr;
        MagnifierTableElement *pElement =
            (MagnifierTableElement *)RtlEnumerateGenericTableWithoutSplaying(&m_magnifiers, &pRestartKey);
        if (!pElement)
            break;
        ReleaseInterface(pElement->pMagnifier);
        RtlDeleteElementGenericTable(&m_magnifiers, pElement);
    }
    // The original leaks the magnifier root (+0x28); it is released here.
    ReleaseInterface(m_pMagRootVisual);
}

// 0x7FF72FD8760 CMagnifierControl::OnMagnifierApiMessage
// A magnifier or window that is gone is not an error.
HRESULT CMagnifierControl::OnMagnifierApiMessage(DWMCMD cmd, const void *pv, UINT cb, bool fRemote)
{
    CDwmLock lock;
    HRESULT hr = S_OK;
    UINT lineBadSize;
    CMagnifier *pMagnifier = nullptr;
    switch ((UINT)cmd)
    {
    case DWMCMD_MAGNIFIER_CREATE:
    {
        if (cb != sizeof(MILCMD_DWM_MAGNIFIER_CREATE))
        {
            lineBadSize = 0xC0;
            break;
        }
        const MILCMD_DWM_MAGNIFIER_CREATE *pMessage = (const MILCMD_DWM_MAGNIFIER_CREATE *)pv;
        hr = OnMagnifierCreate(pMessage->hwnd, pMessage->flags);
        if (FAILED(hr))
            TRACE_NOTFOUND(hr, 0xC3);
        return hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ? S_OK : hr;
    }
    case DWMCMD_MAGNIFIER_DESTROY:
    {
        if (cb != sizeof(MILCMD_DWM_REDIRECTION_HWND))
        {
            lineBadSize = 0xC9;
            break;
        }
        hr = OnMagnifierDestroy(((const MILCMD_DWM_REDIRECTION_HWND *)pv)->hwnd);
        if (FAILED(hr))
            TRACE_NOTFOUND(hr, 0xCB);
        return hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ? S_OK : hr;
    }
    case DWMCMD_MAGNIFIER_SETCOLOREFFECT:
    {
        if (cb != sizeof(MILCMD_DWM_MAGNIFIER_SETCOLOREFFECT))
        {
            lineBadSize = 0xD1;
            break;
        }
        const MILCMD_DWM_MAGNIFIER_SETCOLOREFFECT *pMessage = (const MILCMD_DWM_MAGNIFIER_SETCOLOREFFECT *)pv;
        hr = LookupAndValidateMagnifier(pMessage->hwnd, &pMagnifier);
        if (FAILED(hr))
        {
            TRACE_NOTFOUND(hr, 0xD5);
        }
        else
        {
            hr = pMagnifier->OnSetColorEffect(pMessage->transform);
            if (FAILED(hr))
                TRACE_NOTFOUND(hr, 0xD7);
        }
        return hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ? S_OK : hr;
    }
    case DWMCMD_MAGNIFIER_SETWINDOWFILTERLIST:
    {
        if (cb != sizeof(MILCMD_DWM_MAGNIFIER_SETWINDOWFILTERLIST))
        {
            lineBadSize = 0xDD;
            break;
        }
        const MILCMD_DWM_MAGNIFIER_SETWINDOWFILTERLIST *pMessage = (const MILCMD_DWM_MAGNIFIER_SETWINDOWFILTERLIST *)pv;
        hr = LookupAndValidateMagnifier(pMessage->hwnd, &pMagnifier);
        if (FAILED(hr))
        {
            TRACE_NOTFOUND(hr, 0xE1);
        }
        else
        {
            hr = pMagnifier->OnModifyWindowFilterList(&pMessage->list);
            if (FAILED(hr))
                TRACE_NOTFOUND(hr, 0xE5);
        }
        return hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ? S_OK : hr;
    }
    case DWMCMD_MAGNIFIER_SETRENDERTARGETTEXTURES:
    {
        if (cb != sizeof(MILCMD_DWM_MAGNIFIER_SETRENDERTARGETTEXTURES))
        {
            lineBadSize = 0xEB;
            break;
        }
        const MILCMD_DWM_MAGNIFIER_SETRENDERTARGETTEXTURES *pMessage =
            (const MILCMD_DWM_MAGNIFIER_SETRENDERTARGETTEXTURES *)pv;
        hr = LookupAndValidateMagnifier(pMessage->hwnd, &pMagnifier);
        if (FAILED(hr))
        {
            TRACE_NOTFOUND(hr, 0xEF);
        }
        else
        {
            hr = pMagnifier->OnSetRenderTargetTextures(&pMessage->textures);
            if (FAILED(hr))
                TRACE_NOTFOUND(hr, 0xF3);
        }
        return hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ? S_OK : hr;
    }
    case DWMCMD_MAGNIFIER_SETDESKTOPCOLOREFFECT:
    {
        if (cb != sizeof(MILCMD_DWM_MAGNIFIER_SETDESKTOPCOLOREFFECT))
        {
            lineBadSize = 0xF9;
            break;
        }
        hr = m_pFullScreen->OnSetDesktopColorEffect(((const MILCMD_DWM_MAGNIFIER_SETDESKTOPCOLOREFFECT *)pv)->transform);
        if (FAILED(hr))
        {
            TRACE_NOTFOUND(hr, 0xFB);
        }
        else
        {
            hr = RenderAndCommit();
            if (FAILED(hr))
                TRACE_NOTFOUND(hr, 0x110);
        }
        return hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ? S_OK : hr;
    }
    case DWMCMD_MAGNIFIER_SETDESKTOPFACTOR:
    {
        if (cb != sizeof(MILCMD_DWM_MAGNIFIER_SETDESKTOPFACTOR))
        {
            lineBadSize = 0x103;
            break;
        }
        const MILCMD_DWM_MAGNIFIER_SETDESKTOPFACTOR *pMessage = (const MILCMD_DWM_MAGNIFIER_SETDESKTOPFACTOR *)pv;
        hr = m_pFullScreen->OnSetDesktopMagnificationFactor(pMessage->factor, pMessage->dx, pMessage->dy);
        if (FAILED(hr))
        {
            TRACE_NOTFOUND(hr, 0x107);
        }
        else
        {
            hr = RenderAndCommit();
            if (FAILED(hr))
                TRACE_NOTFOUND(hr, 0x110);
        }
        return hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ? S_OK : hr;
    }
    // PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8; 10240 0x1800730C8's 0x40000068), from the kernel only.
    case DWMCMD_OPENDWM_MAGNIFIER_SETSLICER:
    {
        if (!fRemote)
            return E_ACCESSDENIED;
        if (cb != sizeof(MILCMD_OPENDWM_MAGNIFIER_SETSLICER))
        {
            lineBadSize = 0xF7;
            break;
        }
        const MILCMD_OPENDWM_MAGNIFIER_SETSLICER *pMessage = (const MILCMD_OPENDWM_MAGNIFIER_SETSLICER *)pv;
        hr = LookupAndValidateMagnifier(pMessage->hwnd, &pMagnifier);
        if (FAILED(hr))
        {
            TRACE_NOTFOUND(hr, 0xFB);
        }
        else
        {
            hr = pMagnifier->OnSetSlicer(&pMessage->param);
            if (FAILED(hr))
                TRACE_NOTFOUND(hr, 0xFF);
        }
        return hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND) ? S_OK : hr;
    }
    // PORT10: Windows 10's colour filter (docs/magnifier-plan.md §9; 19041 0x18008C07C's 0x4000006C), from the kernel only.
    case DWMCMD_OPENDWM_SETDESKTOPCOLORFILTER:
    {
        if (!fRemote)
            return E_ACCESSDENIED;
        if (cb != sizeof(MILCMD_DWM_MAGNIFIER_SETDESKTOPCOLOREFFECT))
        {
            lineBadSize = 0x115;
            break;
        }
        hr = m_pFullScreen->OnSetDesktopColorFilter(((const MILCMD_DWM_MAGNIFIER_SETDESKTOPCOLOREFFECT *)pv)->transform);
        if (SUCCEEDED(hr))
            hr = RenderAndCommit();
        if (FAILED(hr))
            TRACE_NOTFOUND(hr, 0x117);
        return hr;
    }
    default:
        return S_OK;
    }
    TRACE_NOTFOUND(MILERR_BADMESSAGE, lineBadSize);
    return MILERR_BADMESSAGE;
}

// 0x7FF72FD8A64 CMagnifierControl::OnMagnifierSyncApiMessage
// Only the capture message; the reply (40 bytes) is written over the request. A missing magnifier is reported
// to the client as ERROR_NOT_FOUND in the reply, not as a failure.
// PORT10: also OpenDWM's form of it (DWMCMD 0x4F000018, docs/magnifier-plan.md §8.3): Windows 7's request and the
// slicer's BOOL, answered in 44 bytes with the slices a slicer took (10240's 0x1800735EC).
HRESULT CMagnifierControl::OnMagnifierSyncApiMessage(DWMCMD cmd, void *pv, UINT cb, bool fRemote, DWORD dwProcessId,
                                                     const _REMOTE_PORT_VIEW *pView, LONG *pResult, UINT *pcbReply)
{
    UNREFERENCED_PARAMETER(dwProcessId);
    UNREFERENCED_PARAMETER(pView);
    CDwmLock lock;
    const bool fOpenDwm = (UINT)cmd == DWMCMD_OPENDWM_MAGNIFIER_CAPTURERTBITS;
    if (((UINT)cmd != DWMCMD_MAGNIFIER_CAPTURERTBITS && !fOpenDwm) || !fRemote)
        return S_OK;
    if (cb != (fOpenDwm ? sizeof(MILCMD_OPENDWM_MAGNIFIER_CAPTURERTBITS) : sizeof(MILCMD_DWM_MAGNIFIER_CAPTURERTBITS)))
    {
        TRACE_NOTFOUND(MILERR_BADMESSAGE, 0x148);
        return MILERR_BADMESSAGE;
    }
    MILCMD_DWM_MAGNIFIER_CAPTURERTBITS *pMessage = (MILCMD_DWM_MAGNIFIER_CAPTURERTBITS *)pv;
    MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY *pReply = (MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY *)pv;
    const bool fSlicer = fOpenDwm && ((const MILCMD_OPENDWM_MAGNIFIER_CAPTURERTBITS *)pv)->fSlicer;
    UINT cSlices = 0;
    HRESULT hrReply = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    *pcbReply = fOpenDwm ? sizeof(MILCMD_OPENDWM_MAGNIFIER_CAPTURERTBITSREPLY)
                         : sizeof(MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY);
    CMagnifier *pMagnifier = nullptr;
    HRESULT hr = LookupAndValidateMagnifier(pMessage->hwnd, &pMagnifier);
    if (FAILED(hr))
    {
        if (hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
        {
            TRACE_NOTFOUND(hr, 0x160);
            return hr;
        }
        hr = S_OK;
    }
    else
    {
        // The parameters are read before the reply overwrites them (OnCaptureRTBitsWorker copies them first).
        HRESULT hrCapture = E_FAIL;
        pMagnifier->OnCaptureRTBits(pMessage->qwParam, pMessage->dwFlags, fSlicer, &pMessage->param, pReply, &cSlices,
                                    &hrCapture);
        hrReply = hrCapture;
    }
    if (pResult)
        *pResult = hrReply;
    pReply->Type = DWMCMD_MAGNIFIER_CAPTURERTBITSREPLY;
    pReply->hr = hrReply;
    if (fOpenDwm)
        ((MILCMD_OPENDWM_MAGNIFIER_CAPTURERTBITSREPLY *)pv)->cSlices = cSlices;
    return hr;
}

// 0x7FF72FD8BB4 CMagnifierControl::FindWindowByHandle
CWindowData *CMagnifierControl::FindWindowByHandle(HWND hwnd)
{
    IDwmWindow *pWindow = CDesktopManager::s_pDesktopManagerInstance->m_pRedirectionManager->LookupWindow(hwnd);
    return pWindow ? (CWindowData *)pWindow->GetClientData() : nullptr;
}

// 0x7FF72FD8BE8 CMagnifierControl::LookupAndValidateMagnifier
// No reference is added.
HRESULT CMagnifierControl::LookupAndValidateMagnifier(ULONGLONG hwnd, CMagnifier **ppMagnifier)
{
    MagnifierTableElement key = { (HWND)hwnd, nullptr };
    MagnifierTableElement *pElement = (MagnifierTableElement *)RtlLookupElementGenericTable(&m_magnifiers, &key);
    if (!pElement)
    {
        HRESULT hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        TRACE_NOTFOUND(hr, 0x1AA);
        return hr;
    }
    *ppMagnifier = pElement->pMagnifier;
    return S_OK;
}

// 0x7FF72FD8C98 CMagnifierControl::OnMagnifierCreate
// The magnified window's top level gets a contextualized opacity of 0, so the magnifier does not show itself
// (the flag is kept for a window whose frame does not exist yet).
HRESULT CMagnifierControl::OnMagnifierCreate(HWND hwnd, int flags)
{
    MagnifierTableElement key = { hwnd, nullptr };
    if (RtlLookupElementGenericTable(&m_magnifiers, &key))
    {
        TRACE_NOTFOUND(E_INVALIDARG, 0x1F3);
        return E_INVALIDARG;
    }
    CMagnifier *pMagnifier = nullptr;
    HRESULT hr = CMagnifier::Create(hwnd, flags, m_pChannel, m_pMagWindowVisual, &pMagnifier);
    UINT line = 0;
    if (FAILED(hr))
    {
        line = 0x1D5;
    }
    else
    {
        CWindowData *pWindowData = FindWindowByHandle(GetAncestor(hwnd, GA_ROOT));
        if (!pWindowData)
        {
            hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
            line = 0x1E8;
        }
        else
        {
            CTopLevelWindow *pTopLevel = pWindowData->m_pTopLevel;
            if (pTopLevel)
            {
                hr = pTopLevel->SetHasContextualizedOpacity(true);
                if (FAILED(hr))
                    line = 0x1E0;
                else if (FAILED(hr = pTopLevel->ApplyContextualizedOpacityParameter(0.0)))
                    line = 0x1E1;
            }
            else
            {
                pWindowData->m_flags3 |= WD3_INIT_CONTEXTUAL_OPACITY;
            }
            if (SUCCEEDED(hr))
            {
                MagnifierTableElement element = { hwnd, pMagnifier };
                if (RtlInsertElementGenericTable(&m_magnifiers, &element, sizeof(element), nullptr))
                {
                    pMagnifier->AddRef();
                }
                else
                {
                    hr = E_OUTOFMEMORY;
                    TRACE_NOTFOUND(hr, 0x1ED);
                }
            }
        }
    }
    if (line)
        TRACE_NOTFOUND(hr, line);
    ReleaseInterface(pMagnifier);
    return hr;
}

// 0x7FF72FD8EA4 CMagnifierControl::OnMagnifierDestroy
HRESULT CMagnifierControl::OnMagnifierDestroy(HWND hwnd)
{
    MagnifierTableElement key = { hwnd, nullptr };
    MagnifierTableElement *pElement = (MagnifierTableElement *)RtlLookupElementGenericTable(&m_magnifiers, &key);
    if (!pElement)
    {
        HRESULT hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
        TRACE_NOTFOUND(hr, 0x21B);
        return hr;
    }
    ReleaseInterface(pElement->pMagnifier);
    RtlDeleteElementGenericTable(&m_magnifiers, pElement);
    return S_OK;
}

// 0x7FF72FD8F7C CMagnifierControl::RenderAndCommit
HRESULT CMagnifierControl::RenderAndCommit()
{
    HRESULT hr = MilChannel_CommitChannel(m_pChannel);
    if (FAILED(hr))
        MilTrace(hr, 0x232);
    return hr;
}
