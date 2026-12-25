#include "CMagnifier.h"
#include "CCanvas.h"
#include "CDesktopManager.h"
#include "CMagnifierControl.h"
#include "CResource.h"
#include "CTopLevelWindow.h"
#include "CWindowData.h"
#include "Globals.h"

// Command layouts (docs/CMagnifier.md); every command is {opcode, target handle, ...}.
#pragma pack(push, 4)

struct MILCMD_HANDLE                        // 69, 76, 77, 80: bind a resource (0 unbinds)
{
    UINT Type;
    HMIL_RESOURCE Handle;
    HMIL_RESOURCE hResource;
};

struct MILCMD_MATRIXTRANSFORM_2D            // 135
{
    UINT Type;
    HMIL_RESOURCE Handle;
    double matrix[6];                       // +0x08 m11, m12, m21, m22, dx, dy
    HMIL_RESOURCE hMatrixAnimations;        // +0x38
};
static_assert(sizeof(MILCMD_MATRIXTRANSFORM_2D) == 60, "MILCMD_MATRIXTRANSFORM_2D");

struct MILCMD_COLORTRANSFORM                // 24
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MilColorTransform transform;            // +0x08
};
static_assert(sizeof(MILCMD_COLORTRANSFORM) == 0x6C, "MILCMD_COLORTRANSFORM");

struct MILCMD_VISUALGROUP                   // 65, followed by the visual handles
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT cbTopLevel;                        // +0x08 bytes of top-level visual handles
    UINT cbContent;                         // +0x0C bytes of content visual handles
};

struct MILCMD_METABITMAPRENDERTARGET        // 75
{
    UINT Type;
    HMIL_RESOURCE Handle;
    HWND hwnd;                              // +0x08
    MAGN_ADAPTERTEXTURES textures;          // +0x10
};
static_assert(sizeof(MILCMD_METABITMAPRENDERTARGET) == 0xE0, "MILCMD_METABITMAPRENDERTARGET");

struct MILCMD_OFFSCREENTARGET_UPDATE        // 78
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MAGN_ADAPTERTEXTURES textures;          // +0x08
};
static_assert(sizeof(MILCMD_OFFSCREENTARGET_UPDATE) == 0xD8, "MILCMD_OFFSCREENTARGET_UPDATE");

struct MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS    // 74, synchronous
{
    UINT Type;
    HMIL_RESOURCE Handle;
    UINT width;                             // +0x08
    UINT height;                            // +0x0C
    ULONGLONG qwParam;                      // +0x10
    UINT fFlag;                             // +0x18
    UINT reserved;
    MAGN_UPDATE_TEXTURES_PARAM param;       // +0x20
};
static_assert(sizeof(MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS) == 0x48, "CAPTUREBITS");

struct MIL_CAPTUREBITS_REPLY                // dwmcore's reply to 74 (60 bytes)
{
    UINT Type;                              // +0x00 MilMessageCaptureBitsReply
    UINT reserved;
    HRESULT hr;                             // +0x08
    DWORD dwReply;                          // +0x0C
    ULONGLONG hShared;                      // +0x10
    UINT cSlices;                           // +0x18 PORT10: OpenDWM's, a slicer's (docs/magnifier-plan.md §8)
    BYTE reserved2[0x20];
};
static_assert(sizeof(MIL_CAPTUREBITS_REPLY) == 0x3C, "MIL_CAPTUREBITS_REPLY");
static_assert(offsetof(MIL_CAPTUREBITS_REPLY, cSlices) == 0x18, "MIL_CAPTUREBITS_REPLY");

struct MILCMD_METABITMAPRENDERTARGET_SETSLICER      // PORT10: 0x4F43, OpenDWM's (10240's 111, the same 32 bytes)
{
    UINT Type;
    HMIL_RESOURCE Handle;
    MAGN_SLICER_PARAM param;                // +0x08
};
static_assert(sizeof(MILCMD_METABITMAPRENDERTARGET_SETSLICER) == 0x20, "MILCMD_METABITMAPRENDERTARGET_SETSLICER");

#pragma pack(pop)

const UINT MilMessageCaptureBitsReply = 17;

// 0x7FF72FE47F8: failures of the capture round trip that are not reported.
static const LONG c_rgIgnoreCapture[] = {
    (LONG)0x88980416, (LONG)0x88980413, (LONG)0x88980421, (LONG)0x88982F0C, (LONG)0x88980006, (LONG)0x88980403,
    (LONG)0x887A0005,   // DXGI_ERROR_DEVICE_REMOVED
};

// 0x7FF72FECD24: lookups that find no window are not reported.
static const LONG c_rgIgnoreNotFound[] = { HRESULT_FROM_WIN32(ERROR_NOT_FOUND) };

const HRESULT MILERR_NO_TEXTURES = (HRESULT)0x88982F0C;
const HRESULT MILERR_BAD_REPLY = (HRESULT)0x88980403;

// 0x7FF72FD79C0 CMagnifier::CMagnifier
CMagnifier::CMagnifier(HWND hwnd, int flags, MIL_CHANNEL__ *pChannel, CVisual *pVisual)
    : m_pChannel(pChannel), m_hwnd(hwnd), m_fFlags(flags != 0), m_cTextures(0)
{
    m_colorTransform = gMilColorTransfIdentity;
    ReplaceInterface(m_pVisual, pVisual);
}

// 0x7FF72FD7A68 CMagnifier::~CMagnifier
CMagnifier::~CMagnifier()
{
    ReleaseInterface(m_pMagResource);
    ReleaseInterface(m_pMatrixResource);
    ReleaseInterface(m_pVisual);
    ReleaseInterface(m_pColorResource);
    ReleaseInterface(m_pFilterResource);
    m_pChannel = nullptr;
}

// 0x7FF72FD7AF4 CMagnifier::Create
HRESULT CMagnifier::Create(HWND hwnd, int flags, MIL_CHANNEL__ *pChannel, CVisual *pVisual, CMagnifier **ppMagnifier)
{
    CMagnifier *pMagnifier = HeapNew<CMagnifier>(hwnd, flags, pChannel, pVisual);
    if (!pMagnifier)
    {
        MilTrace(E_OUTOFMEMORY, 0x64);
        return E_OUTOFMEMORY;
    }
    HRESULT hr = pMagnifier->Initialize();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x66);
    }
    else
    {
        *ppMagnifier = pMagnifier;
        pMagnifier->AddRef();
    }
    pMagnifier->Release();
    return hr;
}

// 0x7FF72FD7BC8 CMagnifier::Initialize
// Creates the off-screen target over the scene and gives it an identity source transform.
HRESULT CMagnifier::Initialize()
{
    HRESULT hr = CResource::Create(TYPE_OFFSCREENRENDERTARGET, m_pChannel, &m_pMagResource);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x82);
        return hr;
    }
    MILCMD_HANDLE setRoot = { MilCmdTargetSetRoot, 0, GetHandle(m_pVisual->m_pVisualRes) };
    hr = m_pMagResource->Send(&setRoot, sizeof(setRoot));
    if (FAILED(hr))
    {
        MilTrace(hr, 0x87);
        return hr;
    }
    if (!m_pMatrixResource)
    {
        hr = CResource::Create(TYPE_MATRIXTRANSFORM, m_pChannel, &m_pMatrixResource);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x8D);
            return hr;
        }
    }
    MILCMD_MATRIXTRANSFORM_2D matrix = {};
    matrix.Type = MilCmdMatrixTransformUpdate2D;
    matrix.matrix[0] = 1.0;
    matrix.matrix[3] = 1.0;
    hr = m_pMatrixResource->Send(&matrix, sizeof(matrix));
    if (FAILED(hr))
    {
        MilTrace(hr, 0x9E);
        return hr;
    }
    MILCMD_HANDLE setTransform = { MilCmdOffscreenTargetSetTransform, 0, m_pMatrixResource->GetHandle() };
    hr = m_pMagResource->Send(&setTransform, sizeof(setTransform));
    if (FAILED(hr))
        MilTrace(hr, 0xA2);
    return hr;
}

// 0x7FF72FD7D7C CMagnifier::OnSetColorEffect
// The identity unbinds the colour transform; another transform is sent only when it changed.
HRESULT CMagnifier::OnSetColorEffect(const MilColorTransform &transform)
{
    MILCMD_HANDLE setColor = { MilCmdOffscreenTargetSetColorTransform, 0, 0 };
    HRESULT hr = S_OK;
    if (!memcmp(&gMilColorTransfIdentity, &transform, sizeof(transform)))
    {
        hr = m_pMagResource->Send(&setColor, sizeof(setColor));
        if (FAILED(hr))
        {
            MilTrace(hr, 0xC3);
            return hr;
        }
        m_colorTransform = gMilColorTransfIdentity;
        return hr;
    }
    if (!memcmp(&m_colorTransform, &transform, sizeof(transform)))
        return hr;
    if (!m_pColorResource)
    {
        hr = CResource::Create(TYPE_COLORTRANSFORMRESOURCE, m_pChannel, &m_pColorResource);
        if (FAILED(hr))
        {
            MilTrace(hr, 0xD2);
            return hr;
        }
    }
    MILCMD_COLORTRANSFORM color = {};
    color.Type = MilCmdColorTransformUpdate;
    color.transform = transform;
    hr = m_pColorResource->Send(&color, sizeof(color));
    if (FAILED(hr))
    {
        MilTrace(hr, 0xD7);
        return hr;
    }
    setColor.hResource = m_pColorResource->GetHandle();
    hr = m_pMagResource->Send(&setColor, sizeof(setColor));
    if (FAILED(hr))
    {
        MilTrace(hr, 0xDA);
        return hr;
    }
    m_colorTransform = transform;
    return hr;
}

// 0x7FF72FD7EFC CMagnifier::OnModifyWindowFilterList
// Excludes windows from the magnified scene: the first cTopLevel windows by their whole visual, the next cContent
// by their content visual. The magnifier's own window is skipped; a list of only that window clears the filter.
HRESULT CMagnifier::OnModifyWindowFilterList(const MAGN_FILTERLIST *pList)
{
    UINT cWindows = pList->cTopLevel + pList->cContent;
    HRESULT hr = S_OK;
    if (!m_pFilterResource)
    {
        hr = CResource::Create(TYPE_VISUALGROUP, m_pChannel, &m_pFilterResource);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(5, c_rgIgnoreNotFound, ARRAYSIZE(c_rgIgnoreNotFound), hr, 0x100);
            return hr;
        }
    }
    if (!cWindows || (pList->cTopLevel == 1 && pList->rghwnd[0] == m_hwnd))
    {
        MILCMD_HANDLE clear = { MilCmdOffscreenTargetSetFilterList, 0, 0 };
        hr = m_pMagResource->Send(&clear, sizeof(clear));
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, c_rgIgnoreNotFound, ARRAYSIZE(c_rgIgnoreNotFound), hr, 0x109);
        return hr;
    }

    IDwmRedirectionManager *pManager = CDesktopManager::s_pDesktopManagerInstance->m_pRedirectionManager;
    MILCMD_VISUALGROUP group = {};
    group.Type = MilCmdVisualGroup;
    HMIL_RESOURCE rghVisuals[ARRAYSIZE(pList->rghwnd)] = {};
    UINT cHandles = 0;
    UINT i = 0;
    for (; i < pList->cTopLevel && i < ARRAYSIZE(pList->rghwnd); i++)
    {
        if (pList->rghwnd[i] == m_hwnd)
            continue;
        IDwmWindow *pWindow = pManager->LookupWindow(pList->rghwnd[i]);
        if (!pWindow)
            continue;
        CWindowData *pWindowData = (CWindowData *)pWindow->GetClientData();
        if (pWindowData && pWindowData->m_pTopLevel)
        {
            rghVisuals[cHandles++] = GetHandle(pWindowData->m_pTopLevel->m_pVisualRes);
            group.cbTopLevel++;
        }
    }
    for (; i < cWindows && i < ARRAYSIZE(pList->rghwnd); i++)
    {
        if (pList->rghwnd[i] == m_hwnd)
            continue;
        IDwmWindow *pWindow = pManager->LookupWindow(pList->rghwnd[i]);
        if (!pWindow)
        {
            hr = HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
            MilInstrumentationCheckHR(5, c_rgIgnoreNotFound, ARRAYSIZE(c_rgIgnoreNotFound), hr, 0x141);
            return hr;
        }
        CWindowData *pWindowData = (CWindowData *)pWindow->GetClientData();
        if (pWindowData && pWindowData->m_pTopLevel)
        {
            rghVisuals[cHandles++] = GetHandle(pWindowData->m_pTopLevel->m_pContentVisual->m_pVisualRes);
            group.cbContent++;
        }
    }
    group.cbTopLevel *= sizeof(HMIL_RESOURCE);
    group.cbContent *= sizeof(HMIL_RESOURCE);
    hr = m_pFilterResource->SendWithData(&group, sizeof(group), rghVisuals, cHandles * sizeof(HMIL_RESOURCE));
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, c_rgIgnoreNotFound, ARRAYSIZE(c_rgIgnoreNotFound), hr, 0x157);
        return hr;
    }
    MILCMD_HANDLE setFilter = { MilCmdOffscreenTargetSetFilterList, 0, m_pFilterResource->GetHandle() };
    hr = m_pMagResource->Send(&setFilter, sizeof(setFilter));
    if (FAILED(hr))
        MilInstrumentationCheckHR(5, c_rgIgnoreNotFound, ARRAYSIZE(c_rgIgnoreNotFound), hr, 0x15C);
    return hr;
}

// Part of 0x7FF72FD81C8 (inlined twice): keeps the first cTextures textures and the header fields.
void CMagnifier::CopyTextures(const MAGN_ADAPTERTEXTURES *pTextures, UINT cTextures)
{
    m_cTextures = cTextures;
    m_format = pTextures->format;
    m_width = pTextures->width;
    m_height = pTextures->height;
    for (UINT i = 0; i < m_cTextures; i++)
        m_textures[i] = pTextures->textures[i];
}

// 0x7FF72FD81C8 CMagnifier::OnSetRenderTargetTextures
// The first call creates the meta-bitmap target over the textures (75); later calls update them (78). More
// textures than before need a new target: the old one is unbound and released, and the colour effect re-applied.
HRESULT CMagnifier::OnSetRenderTargetTextures(const MAGN_ADAPTERTEXTURES *pTextures)
{
    HRESULT hr = S_OK;
    if (m_cTextures && pTextures->cTextures > m_cTextures)
    {
        MilColorTransform saved = m_colorTransform;
        hr = OnSetColorEffect(gMilColorTransfIdentity);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1A4);
            return hr;
        }
        MILCMD_HANDLE unbindTransform = { MilCmdOffscreenTargetSetTransform, 0, 0 };
        hr = m_pMagResource->Send(&unbindTransform, sizeof(unbindTransform));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1A8);
            return hr;
        }
        MILCMD_HANDLE unbindColor = { MilCmdOffscreenTargetSetColorTransform, 0, 0 };
        hr = m_pMagResource->Send(&unbindColor, sizeof(unbindColor));
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1AC);
            return hr;
        }
        ReleaseInterface(m_pMagResource);
        m_cTextures = 0;
        hr = Initialize();
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1B0);
            return hr;
        }
        hr = OnSetColorEffect(saved);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x1B2);
            return hr;
        }
    }

    // BUG FIX (udwm.md §16.6): the original goes on to the update path after recreating the target, with the
    // texture count clamped to the 0 it just stored, so the new target never gets its textures. The new target
    // takes the create path like the first call.
    if (!m_cTextures)
    {
        CopyTextures(pTextures, pTextures->cTextures < 8 ? pTextures->cTextures : 8);
        MILCMD_METABITMAPRENDERTARGET create = {};
        create.Type = MilCmdMetaBitmapTargetCreate;
        create.hwnd = m_hwnd;
        create.textures = *pTextures;
        hr = m_pMagResource->Send(&create, sizeof(create));
        if (FAILED(hr))
            MilTrace(hr, 0x199);
    }
    else
    {
        UINT cTextures = pTextures->cTextures < m_cTextures ? pTextures->cTextures : m_cTextures;
        CopyTextures(pTextures, cTextures < 8 ? cTextures : 8);
        MILCMD_OFFSCREENTARGET_UPDATE update = {};
        update.Type = MilCmdOffscreenTargetUpdate;
        update.textures = *pTextures;
        hr = m_pMagResource->Send(&update, sizeof(update));
        if (FAILED(hr))
            MilTrace(hr, 0x1CA);
    }
    return hr;
}

// 0x7FF72FD851C CMagnifier::OnCaptureRTBitsWorker
// Renders the magnified scene into the textures (a synchronous dwmcore command) and fills the client's reply.
// PORT10: with fSlicer, dwmcore stops the target's slicer and answers with its result instead (bit 1 of the command's
// flags, as 10240's 0x1800722A0 sends it; docs/magnifier-plan.md §8), and *pcSlices gets the slices it took.
HRESULT CMagnifier::OnCaptureRTBitsWorker(ULONGLONG qwParam, DWORD dwFlags, bool fSlicer,
                                          const MAGN_UPDATE_TEXTURES_PARAM *pParam,
                                          MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY *pReply, UINT *pcSlices)
{
    *pcSlices = 0;
    MILCMD_METABITMAPRENDERTARGET_CAPTUREBITS cmd = {};
    cmd.Type = MilCmdMetaBitmapTargetCaptureBits;
    MilMarshalType::Enum marshalType;
    if (FAILED(MilChannel_GetMarshalType(m_pChannel, &marshalType)))
        marshalType = MilMarshalType::Invalid;
    MIL_CAPTUREBITS_REPLY reply = {};
    HRESULT hr;
    if (!m_cTextures)
    {
        hr = MILERR_NO_TEXTURES;
    }
    else
    {
        cmd.Handle = m_pMagResource->GetHandle();
        if (!cmd.Handle)
            AssertW(nullptr, L"cmd.Handle", L"CMagnifier::OnCaptureRTBitsWorker",
                    L"d:\\w7rtm\\windows\\dwm\\dwm\\udwm\\magnifier.cpp", 0x200);
        cmd.width = m_width;
        cmd.height = m_height;
        cmd.qwParam = qwParam;
        cmd.fFlag = (dwFlags & 1) | (fSlicer ? 2 : 0);
        cmd.param = *pParam;
        hr = MilChannel_SendSyncCommand(&cmd, sizeof(cmd), m_pChannel, (MIL_MESSAGE *)&reply, sizeof(reply));
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(5, c_rgIgnoreCapture, ARRAYSIZE(c_rgIgnoreCapture), hr, 0x20D);
        }
        else if (reply.Type != MilMessageCaptureBitsReply)
        {
            hr = MILERR_BAD_REPLY;
            MilInstrumentationCheckHR(5, c_rgIgnoreCapture, ARRAYSIZE(c_rgIgnoreCapture), hr, 0x212);
        }
        else if (FAILED(hr = reply.hr))
        {
            MilInstrumentationCheckHR(5, c_rgIgnoreCapture, ARRAYSIZE(c_rgIgnoreCapture), hr, 0x21A);
        }
        else
        {
            pReply->cTextures = m_cTextures;
            pReply->format = m_format;
            pReply->width = m_width;
            pReply->height = m_height;
            pReply->dwReply = reply.dwReply;
            *pcSlices = reply.cSlices;
            // Marshal type 4 (guess: a cross-process channel) hands the shared handle on to the client; the reply
            // no longer owns it.
            if (marshalType == 4)
            {
                pReply->fHasSharedHandle = 1;
                pReply->hShared = reply.hShared;
            }
            else
            {
                pReply->fHasSharedHandle = 0;
                pReply->hShared = 0;
            }
            reply.hShared = 0;
        }
    }
    MilChannel_FreeSyncCommandReplay(m_pChannel, (MIL_MESSAGE *)&reply, sizeof(reply));
    return hr;
}

// 0x7FF72FD8738 CMagnifier::OnCaptureRTBits
void CMagnifier::OnCaptureRTBits(ULONGLONG qwParam, DWORD dwFlags, bool fSlicer, const MAGN_UPDATE_TEXTURES_PARAM *pParam,
                                 MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY *pReply, UINT *pcSlices, HRESULT *phr)
{
    *phr = OnCaptureRTBitsWorker(qwParam, dwFlags, fSlicer, pParam, pReply, pcSlices);
}

// PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8). 10240's 0x180072DEC CMagnifier::OnSetSlicer: the parameters,
// as they came, to the magnifier's target, which copies the slices into its textures.
HRESULT CMagnifier::OnSetSlicer(const MAGN_SLICER_PARAM *pParam)
{
    MILCMD_METABITMAPRENDERTARGET_SETSLICER cmd = {};
    cmd.Type = MilCmdMetaBitmapTargetSetSlicer;
    cmd.param = *pParam;
    HRESULT hr = m_pMagResource->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x272);
    return hr;
}
