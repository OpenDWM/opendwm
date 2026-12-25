// docs/CMilRedirectedGDISurface.md.

#include "CMilRedirectedGDISurface.h"
#include "CMilSurfaceManager.h"
#include "IMilRedirectedGDISurfaceManager.h"
#include "PrivateImports.h"

static const HRESULT s_rgIgnored[] = {E_INVALIDARG, E_HANDLE};     // 0x7FF4E182158

// The surface as win32k describes it (DwmGetSurfaceData).
#pragma pack(push, 4)
struct DWM_SURFACE_DATA
{
    UINT type;              // +0x00 1 a section, 2 a shared DX surface
    UINT width;             // +0x04
    UINT height;            // +0x08
    UINT reserved0C;
    UINT stride;            // +0x10
    UINT reserved14;
    UINT64 updateId;        // +0x18
    UINT64 value20;         // +0x20 type 1: unused by the section path, type 2: the adapter's LUID
    UINT64 value28;         // +0x28 type 1: the section, type 2: the shared handle
};

// DwmGetRedirectionStyle's answer.
struct DWM_REDIRECTION_STYLE
{
    UINT type;              // +0x00
    UINT value04;           // +0x04
    UINT value08;           // +0x08
    UINT64 value0C;         // +0x0C
    UINT reserved14;
    UINT64 hShared;         // +0x18
};
#pragma pack(pop)
static_assert(sizeof(DWM_SURFACE_DATA) == 0x30, "DWM_SURFACE_DATA layout");
static_assert(sizeof(DWM_REDIRECTION_STYLE) == 0x20, "DWM_REDIRECTION_STYLE layout");

static const HRESULT HR_BAD_LENGTH = HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);

// 0x7FF4E0E2A48 CMilRedirectedGDISurface::CMilRedirectedGDISurface
CMilRedirectedGDISurface::CMilRedirectedGDISurface(UINT64 hSurface, CMilSurfaceManager *pManager)
    : m_hSurface(hSurface), m_pManager(pManager)
{
}

// 0x7FF4E0F08E0 CMilRedirectedGDISurface::~CMilRedirectedGDISurface
CMilRedirectedGDISurface::~CMilRedirectedGDISurface()
{
    m_pManager->RemoveRedirSurface(m_hSurface);
}

// 0x7FF4E141038 CMilSurfaceManager::HrFindInterface (the same body: this class answers the manager's IID too, and
// CMILCOMBase::InternalQueryInterface answers IUnknown)
HRESULT CMilRedirectedGDISurface::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid != IID_IMilRedirectedGDISurfaceManager)
        return E_NOINTERFACE;
    *ppv = static_cast<IMilRedirectedGDISurface *>(this);
    return S_OK;
}

// 0x7FF4E0B4E04 CMilRedirectedGDISurface::GetInformation
HRESULT CMilRedirectedGDISurface::GetInformation(RedirectGDISurfaceInformationClass cls, ULONG *pcb, void *pvBuffer)
{
    HRESULT hr = S_OK;
    switch (cls)
    {
    case RedirectGDISurfaceDirtyRegion:
    {
        if (!pcb || *pcb < sizeof(REDIRECT_SURFACE_DIRTYREGION))
        {
            hr = HR_BAD_LENGTH;
            MilInstrumentationCheckHR(4, s_rgIgnored, 2, hr, 593);
            return hr;
        }
        *pcb = sizeof(REDIRECT_SURFACE_DIRTYREGION);
        SetLastError(0);
        REDIRECT_SURFACE_DIRTYREGION *pInfo = static_cast<REDIRECT_SURFACE_DIRTYREGION *>(pvBuffer);
        if (!DwmHLSurfGetDirtyRgn(m_hSurface, pInfo->id, pInfo->phrgnDirty, pInfo->phrgnVisible, &pInfo->result))
        {
            hr = HrFromLastError();
            MilInstrumentationCheckHR(4, s_rgIgnored, 2, hr, 602);
        }
        return hr;
    }

    case RedirectGDISurfaceData:
    {
        DWM_SURFACE_DATA data = {};
        if (!pcb || *pcb < sizeof(REDIRECT_SURFACE_DATA))
        {
            hr = HR_BAD_LENGTH;
            MilInstrumentationCheckHR(4, s_rgIgnored, 2, hr, 499);
            return hr;
        }
        *pcb = sizeof(REDIRECT_SURFACE_DATA);
        REDIRECT_SURFACE_DATA *pInfo = static_cast<REDIRECT_SURFACE_DATA *>(pvBuffer);
        pInfo->reserved08 = 0;
        pInfo->updateId = 0;
        if (DwmGetSurfaceData(m_hSurface, &data))
        {
            pInfo->width = data.width;
            pInfo->height = data.height;
            pInfo->stride = data.stride;
            pInfo->updateId = data.updateId;
            if (data.type == 1)
            {
                pInfo->type = 1;
                pInfo->cShared = 0;
                pInfo->hSection = reinterpret_cast<HANDLE>(data.value28);
                pInfo->rgShared[0].luidAdapter = *reinterpret_cast<const LUID *>(&data.value20);
                pInfo->rgShared[0].hShared = 0;
            }
            else
            {
                pInfo->hSection = nullptr;
                if (data.type == 2)
                {
                    pInfo->type = 3;
                    pInfo->format = DXGI_FORMAT_B8G8R8A8_UNORM;
                    pInfo->rgShared[0].luidAdapter = *reinterpret_cast<const LUID *>(&data.value20);
                    pInfo->rgShared[0].hShared = data.value28;
                    pInfo->cShared = 1;
                }
                else
                {
                    pInfo->type = 0;
                    pInfo->rgShared[0].hShared = 0;
                    pInfo->cShared = 0;
                }
            }
        }
        else
        {
            pInfo->type = 0;
            pInfo->hSection = nullptr;
            pInfo->cShared = 0;
            pInfo->rgShared[0].hShared = 0;
            hr = HRESULT_FROM_WIN32(GetLastError());
        }
        return hr;
    }

    case RedirectGDISurfaceStyle:
    {
        DWM_REDIRECTION_STYLE style = {};
        if (!pcb || *pcb < sizeof(REDIRECT_SURFACE_STYLE))
        {
            hr = HR_BAD_LENGTH;
            MilInstrumentationCheckHR(4, s_rgIgnored, 2, hr, 613);
            return hr;
        }
        *pcb = sizeof(REDIRECT_SURFACE_STYLE);
        SetLastError(0);
        if (DwmGetRedirectionStyle(m_hSurface, &style))
        {
            REDIRECT_SURFACE_STYLE *pInfo = static_cast<REDIRECT_SURFACE_STYLE *>(pvBuffer);
            pInfo->type = style.type;
            pInfo->value08 = style.value04;
            pInfo->value0C = style.value08;
            pInfo->value10 = style.value0C;
            pInfo->hShared = style.hShared;
            return hr;
        }
        hr = HrFromLastError();
        MilInstrumentationCheckHR(4, s_rgIgnored, 2, hr, 618);
        return hr;
    }

    default:
        hr = E_INVALIDARG;
        MilInstrumentationCheckHR(4, s_rgIgnored, 2, hr, 629);
        return hr;
    }
}

// 0x7FF4E0DC6C0 CMilRedirectedGDISurface::SetInformation
HRESULT CMilRedirectedGDISurface::SetInformation(RedirectGDISurfaceInformationClass cls, ULONG cb, void *pvBuffer)
{
    HRESULT hr;
    switch (cls)
    {
    case RedirectGDISurfaceSignalOnDirty:
        if (cb < sizeof(UINT))
            IFCFAIL(HR_BAD_LENGTH, 665);
        SetLastError(0);
        if (!DwmHLSurfSetSignalOnDirty(m_hSurface, 0, 0, *static_cast<const UINT *>(pvBuffer)))
            IFCFAIL(HrFromLastError(), 671);
        return S_OK;

    case RedirectGDISurfaceSignalOnDirtyDx:
    {
        if (cb < sizeof(REDIRECT_SURFACE_STYLE))
            IFCFAIL(HR_BAD_LENGTH, 681);
        const REDIRECT_SURFACE_STYLE *pStyle = static_cast<const REDIRECT_SURFACE_STYLE *>(pvBuffer);
        SetLastError(0);
        if (!DwmHLSurfSetSignalOnDirty(m_hSurface, pStyle->hShared, pStyle->value10, pStyle->value08))
            IFCFAIL(HrFromLastError(), 687);
        return S_OK;
    }

    case RedirectGDISurfaceOpenCompositorRef:
        if (cb)
            IFCFAIL(HR_BAD_LENGTH, 695);
        SetLastError(0);
        if (!DwmHLSurfOpenCompositorRef(m_hSurface))
            IFCFAIL(HrFromLastError(), 698);
        return S_OK;

    case RedirectGDISurfaceCloseCompositorRef:
        if (cb)
            IFCFAIL(HR_BAD_LENGTH, 706);
        SetLastError(0);
        if (!DwmHLSurfCloseCompositorRef(m_hSurface))
            IFCFAIL(HrFromLastError(), 709);
        return S_OK;

    default:
        IFCFAIL(E_INVALIDARG, 714);
    }

Cleanup:
    return hr;
}
