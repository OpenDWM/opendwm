#include "CThumbnailData.h"
#include "CDesktopManager.h"
#include "CResource.h"
#include "CThumbnailVisual.h"
#include "Globals.h"

// 0x7FF72FC2C08 CThumbnailData::EnsureThumbnailVisual
// The visual starts with every property supplied so far.
HRESULT CThumbnailData::EnsureThumbnailVisual()
{
    HRESULT hr = S_OK;
    if (m_pVisual)
        return hr;

    MIL_CHANNEL__ *pChannel = CDesktopManager::s_pDesktopManagerInstance->m_pChannel;
    CThumbnailVisual *pVisual = HeapNew<CThumbnailVisual>();
    if (!pVisual)
    {
        hr = E_OUTOFMEMORY;
        MilTrace(hr, 0x20);
    }
    else
    {
        hr = pVisual->Initialize(pChannel);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x20);
            ReleaseInterface(pVisual);
        }
    }
    if (FAILED(hr))
    {
        MilTrace(hr, 0x165E);
        return hr;
    }

    pVisual->SetThumbnailData(this);
    DWORD flagsSet;
    memcpy(&flagsSet, &m_flagsSet, sizeof(flagsSet));
    hr = pVisual->UpdateProperties(flagsSet);
    if (FAILED(hr))
        MilTrace(hr, 0x1660);
    else
        ReplaceInterface(m_pVisual, pVisual);
    pVisual->Release();
    return hr;
}

// 0x7FF72FC2D98 CThumbnailData::UpdateProperties
// Stores the supplied properties; the visual hears about the ones that changed (all of them the first time).
HRESULT CThumbnailData::UpdateProperties(const DWM_THUMBNAIL_PROPERTIES *pProperties)
{
    HRESULT hr = S_OK;
    ULONG changed = 0;
    DWORD flagsSet;
    memcpy(&flagsSet, &m_flagsSet, sizeof(flagsSet));
    if (pProperties->dwFlags & DWM_TNP_RECTDESTINATION)
    {
        RECT rc;
        memcpy(&rc, &m_rcDestination, sizeof(rc));
        if (!EqualRect(&rc, &pProperties->rcDestination) || !(flagsSet & DWM_TNP_RECTDESTINATION))
            changed = DWM_TNP_RECTDESTINATION;
        flagsSet |= DWM_TNP_RECTDESTINATION;
        memcpy(&m_rcDestination, &pProperties->rcDestination, sizeof(RECT));
    }
    if (pProperties->dwFlags & DWM_TNP_RECTSOURCE)
    {
        RECT rc;
        memcpy(&rc, &m_rcSource, sizeof(rc));
        if (!EqualRect(&rc, &pProperties->rcSource) || !(flagsSet & DWM_TNP_RECTSOURCE))
            changed |= DWM_TNP_RECTSOURCE;
        flagsSet |= DWM_TNP_RECTSOURCE;
        memcpy(&m_rcSource, &pProperties->rcSource, sizeof(RECT));
    }
    if (pProperties->dwFlags & DWM_TNP_OPACITY)
    {
        if (m_opacity != pProperties->opacity || !(flagsSet & DWM_TNP_OPACITY))
            changed |= DWM_TNP_OPACITY;
        flagsSet |= DWM_TNP_OPACITY;
        m_opacity = pProperties->opacity;
    }
    if (pProperties->dwFlags & DWM_TNP_VISIBLE)
    {
        if (m_fVisible != pProperties->fVisible || !(flagsSet & DWM_TNP_VISIBLE))
            changed |= DWM_TNP_VISIBLE;
        flagsSet |= DWM_TNP_VISIBLE;
        m_fVisible = pProperties->fVisible;
    }
    if (pProperties->dwFlags & DWM_TNP_SOURCECLIENTAREAONLY)
    {
        if (m_fSourceClientAreaOnly != pProperties->fSourceClientAreaOnly
            || !(flagsSet & DWM_TNP_SOURCECLIENTAREAONLY))
            changed |= DWM_TNP_SOURCECLIENTAREAONLY;
        flagsSet |= DWM_TNP_SOURCECLIENTAREAONLY;
        m_fSourceClientAreaOnly = pProperties->fSourceClientAreaOnly;
    }
    memcpy(&m_flagsSet, &flagsSet, sizeof(flagsSet));

    if (m_pVisual)
    {
        hr = m_pVisual->UpdateProperties(changed);
        if (FAILED(hr))
            MilTrace(hr, 0x1643);
    }
    return hr;
}

// PORT10: not in the original (docs/dcomp-plan.md D5a). A shared thumbnail's visual under the visual its destination
// application shares with the DWM, above that visual's children, as 10240's udwm inserts it
// (CWindowList::RegisterSharedThumbnailVisual 0x18002BF40: VisualCollection::InsertRelative). The visual is not in udwm's
// tree: dwmcore places it once the kernel has made the shared visual. dwmcore closes hShared once the command is sent.
HRESULT CThumbnailData::AttachToSharedVisual(HANDLE hShared)
{
    MILCMD_VISUAL_ATTACHTOSHAREDVISUAL cmd = { MilCmdVisualAttachToSharedVisual, 0, reinterpret_cast<UINT64>(hShared) };
    HRESULT hr = m_pVisual->GetVisualResource()->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 40001);
    return hr;
}

// PORT10: as 10240's CWindowList::UnregisterThumbnail (0x18002A574) takes a shared thumbnail out of the shared visual.
void CThumbnailData::DetachFromSharedVisual()
{
    MILCMD_VISUAL_DETACHFROMSHAREDVISUAL cmd = { MilCmdVisualDetachFromSharedVisual, 0 };
    HRESULT hr = m_pVisual->GetVisualResource()->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 40002);
}
