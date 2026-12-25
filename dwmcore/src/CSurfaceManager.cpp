// docs/CSurfaceManager.md.

#include "CSurfaceManager.h"
#include "CComposition.h"
#include "CDxFlipModelSurface.h"
#include "CLogicalSurfaceHandleMap.h"
#include "CMilGdiSpriteBitmap.h"
#include "CaptureBitsResponse.h"
#include "PrivateImports.h"
#include "EtwEvents.h"

#include <strsafe.h>

CSurfaceManager g_SfmSurfaceManager;    // 0x7FF4E189470

static const HRESULT s_rgIgnoredOpen[] = {(HRESULT)0x88980090, HRESULT_FROM_WIN32(ERROR_DEVICE_REMOVED), E_ACCESSDENIED,
                                          E_HANDLE, HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)};  // 0x7FF4E18A000

// The fields of the D3DKMT_PRESENTHISTORYTOKEN header, and the union's start in each model.
static UINT GetTokenType(const _D3DKMT_PRESENTHISTORYTOKEN *pToken)
{
    return *reinterpret_cast<const UINT *>(pToken);
}

template <typename T>
static T TokenField(const _D3DKMT_PRESENTHISTORYTOKEN *pToken, UINT offset)
{
    return *reinterpret_cast<const T *>(reinterpret_cast<const BYTE *>(pToken) + offset);
}

// PORT10: a blt token's event may not exist: 10240's DX swap chains blt with an event id no client created an event for
// (OBS; docs/win10-plan.md §6, 2026-11-25). 10240's OpenDxBltEvent (0x1801490CC) records no failure for it.
static const HRESULT s_rgNoDxBltEventIgnore[] = {HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND)};

// 0x7FF4E16B794 OpenDxBltEvent
static HRESULT OpenDxBltEvent(UINT64 id, HANDLE *phEvent)
{
    WCHAR szName[32];
    HRESULT hr = StringCchPrintfW(szName, 31, L"%s%I64x", L"DwmDxBltEvent_", id);
    if (FAILED(hr))
        return TraceHR(hr, 88);
    SetLastError(0);
    HANDLE hEvent = OpenEventW(EVENT_MODIFY_STATE, FALSE, szName);
    if (!hEvent)
    {
        hr = HrFromLastError();
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgNoDxBltEventIgnore,
                                  ARRAYSIZE(s_rgNoDxBltEventIgnore), hr, 90);
        return hr;
    }
    *phEvent = hEvent;
    return hr;
}

// 0x7FF4E10B1A4 CSurfaceManager::CSurfaceManager
CSurfaceManager::CSurfaceManager()
{
    m_cMaxCaptureFrames = 8;
    m_cPollingSurfaces = 0;
    m_pCaptureResponse = nullptr;
    m_cCaptureFrames = 0;
    m_unusedTokens.Flink = &m_unusedTokens;
    m_unusedTokens.Blink = &m_unusedTokens;
}

// 0x7FF4E0C1700 CSurfaceManager::IsUpdatePollingRequired
bool CSurfaceManager::IsUpdatePollingRequired() const
{
    return m_cPollingSurfaces || m_pCaptureResponse;
}

// 0x7FF4E10ECC8 CSurfaceManager::SetCaptureBitsResponse
// A capture into a section waits here (with a DX surface reference) until enough frames went by.
void CSurfaceManager::SetCaptureBitsResponse(CaptureBitsResponse *pResponse)
{
    if (pResponse->GetSection())
    {
        m_pCaptureResponse = pResponse;
        pResponse->AddRef();
        pResponse->AddDxSurfaceReference();
    }
}

// 0x7FF4E0FBFD0 CSurfaceManager::FlushCaptureResponse
void CSurfaceManager::FlushCaptureResponse()
{
    if (m_pCaptureResponse)
        ReleaseCaptureBitsResponse();
}

// 0x7FF4E14112C CSurfaceManager::ReleaseCaptureBitsResponse
void CSurfaceManager::ReleaseCaptureBitsResponse()
{
    CaptureBitsResponse *pResponse = m_pCaptureResponse;
    pResponse->ReleaseDxSurfaceReference();
    pResponse->Release();
    m_pCaptureResponse = nullptr;
    m_cCaptureFrames = 0;
}

// 0x7FF4E0B3010 CSurfaceManager::ApplyUpdates
// A waiting capture is released after m_cMaxCaptureFrames frames.
void CSurfaceManager::ApplyUpdates()
{
    for (UINT i = 0; i < m_flipSurfaces.GetCount(); i++)
        m_flipSurfaces[i]->ApplyUpdates();
    if (m_pCaptureResponse && ++m_cCaptureFrames > m_cMaxCaptureFrames)
        ReleaseCaptureBitsResponse();
}

// 0x7FF4E0B2834 CSurfaceManager::GetUnusedTokens
// Moves the unclaimed tokens to pList (which must be empty).
void CSurfaceManager::GetUnusedTokens(LIST_ENTRY *pList)
{
    LIST_ENTRY *pHead = &m_unusedTokens;
    if (pHead->Flink != pHead)
    {
        LIST_ENTRY *pLast = pHead->Blink;
        pList->Flink = pHead;
        pList->Blink = pLast;
        pLast->Flink = pList;
        pHead->Blink = pList;
        LIST_ENTRY *pFirst = pHead->Flink;
        pList->Flink = pFirst;
        pFirst->Blink = pList;
        pHead->Blink = pHead;
        pHead->Flink = pHead;
    }
}

// 0x7FF4E110424 CSurfaceManager::AddTokensForFrame
void CSurfaceManager::AddTokensForFrame(LIST_ENTRY *pLink)
{
    LIST_ENTRY *pLast = m_unusedTokens.Blink;
    pLink->Flink = &m_unusedTokens;
    pLink->Blink = pLast;
    pLast->Flink = pLink;
    m_unusedTokens.Blink = pLink;
}

// 0x7FF4E0B2C90 CSurfaceManager::ProcessUnclaimedTokens
// A token can arrive before the command that creates its surface: it waits, and each frame tries again.
// BUG FIX: the original keeps a token no one claims until the composition ends, and tries it every frame. A capture
// fence whose capture was answered without it (the capture failed, or waited out its 8 frames) is never claimed. A
// token is dropped after 100 frames, as 10240's dwmcore drops it (CCrossThreadComposition::PreRender 0x1800212F0) and
// as CPresentHistory drops a deferred window token.
HRESULT CSurfaceManager::ProcessUnclaimedTokens(CComposition *pComposition)
{
    HRESULT hr = S_OK;
    if (!m_unclaimedTokens.GetCount())
        return hr;
    ETW_EVENT0(EVTDESC_MILEVENT_MEDIA_UCE_PROCESSUNCLAIMEDTOKENS_Start);
    for (UINT i = 0; i < m_unclaimedTokens.GetCount();)
    {
        bool fClaimed = false;
        hr = ProcessPresentHistoryTokenInternal(static_cast<_D3DKMT_PRESENTHISTORYTOKEN *>(m_unclaimedTokens[i].pToken),
                                                pComposition, &fClaimed);
        if (FAILED(hr))
            return TraceHR(hr, 1254);
        if (fClaimed || ++m_unclaimedTokens[i].cAttempts > 100)
        {
            GpFree(m_unclaimedTokens[i].pToken);
            m_unclaimedTokens.RemoveAt(i);
        }
        else
        {
            i++;
        }
    }
    ETW_EVENT0(EVTDESC_MILEVENT_MEDIA_UCE_PROCESSUNCLAIMEDTOKENS_Stop);
    return hr;
}

// 0x7FF4E0B4B6C CSurfaceManager::ProcessPresentHistoryToken
HRESULT CSurfaceManager::ProcessPresentHistoryToken(_D3DKMT_PRESENTHISTORYTOKEN *pToken, CComposition *pComposition)
{
    HRESULT hr = S_OK;
    UINT type = GetTokenType(pToken);
    if (type != 2 && type != 1 && type != 3 && type != 5 && type != 6)
        return hr;

    bool fClaimed = false;
    hr = ProcessPresentHistoryTokenInternal(pToken, pComposition, &fClaimed);
    if (FAILED(hr))
        return TraceHR(hr, 987);

    if (!fClaimed)
    {
        void *pCopy = nullptr;
        UINT cbToken = TokenField<UINT>(pToken, 4);
        hr = WPF::HrAlloc(0, cbToken, &pCopy);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1001);
        }
        else
        {
            memcpy(pCopy, pToken, cbToken);
            UnclaimedToken unclaimed = { 0, pCopy };
            hr = m_unclaimedTokens.Add(unclaimed);
            if (SUCCEEDED(hr))
                pCopy = nullptr;
            else
                DoStackCapture(hr, 1009);
        }
        if (pCopy)
            GpFree(pCopy);
    }
    return hr;
}

// 0x7FF4E0B4BE0 CSurfaceManager::ProcessPresentHistoryTokenInternal
HRESULT CSurfaceManager::ProcessPresentHistoryTokenInternal(_D3DKMT_PRESENTHISTORYTOKEN *pToken,
                                                            CComposition *pComposition, bool *pfClaimed)
{
    HRESULT hr = S_OK;
    UINT type = GetTokenType(pToken);
    CMilGdiSpriteBitmap *pSprite = nullptr;
    const BYTE *pbToken = reinterpret_cast<const BYTE *>(pToken);

    switch (type)
    {
    case 2:     // flip model
    {
        UINT64 hSwapChain = TokenField<UINT64>(pToken, 16);
        ETW_EVENT(Template_xqqqq, EVTDESC_SCHEDULE_PRESENTHISTORYTOKEN_FLIP, hSwapChain, TokenField<UINT>(pToken, 8), TokenField<UINT>(pToken, 24),
                  TokenField<UINT>(pToken, 40), TokenField<UINT>(pToken, 44));
        for (UINT i = 0; i < m_flipSurfaces.GetCount(); i++)
        {
            if (hSwapChain == m_flipSurfaces[i]->m_hSwapChain)
            {
                hr = m_flipSurfaces[i]->ProcessPresentHistoryToken(
                    reinterpret_cast<const DWM_FLIPMODEL_TOKEN *>(pbToken + 8), TokenField<UINT>(pToken, 4) - 8);
                if (FAILED(hr))
                    return TraceHR(hr, 1061);
                *pfClaimed = true;
                return hr;
            }
        }

        bool fBound = false;
        ULONG cPending = 0;
        if (SUCCEEDED(DxQuerySwapChainBindingStatus(hSwapChain, &fBound, &cPending)) && fBound)
        {
            *pfClaimed = false;
            return hr;
        }
        HANDLE hSemaphore = nullptr;
        if (SUCCEEDED(CDxFlipModelSurface::OpenPresentLimitSemaphore(TokenField<UINT64>(pToken, 32), &hSemaphore)))
        {
            ReleaseSemaphore(hSemaphore, 1, nullptr);
            CloseHandle(hSemaphore);
        }
        break;
    }

    case 1:     // GDI
        // BUG FIX (dwmcore.md 16.38): the original passes the array's size as the item size, so the event would hold count * count rectangles.
        ETW_EVENT(Template_xxqNR2, EVTDESC_SCHEDULE_PRESENTHISTORYTOKEN_GDI, TokenField<UINT64>(pToken, 8), TokenField<UINT64>(pToken, 16), TokenField<UINT>(pToken, 24),
                  sizeof(RECT), pbToken + 28);
        pComposition->m_logicalSurfaces.FindGdiSpriteBitmap(TokenField<UINT64>(pToken, 8), &pSprite);
        if (pSprite && !(pSprite->m_spriteFlags & CMilGdiSpriteBitmap::FlagTexturesLost))
        {
            hr = pSprite->ProcessPresentHistoryToken(pbToken);
            if (FAILED(hr))
                return TraceHR(hr, 1122);
        }
        break;

    case 3:     // blt to a shared surface
        // BUG FIX (dwmcore.md 16.38), as in case 1.
        ETW_EVENT(Template_xxxqNR3, EVTDESC_SCHEDULE_PRESENTHISTORYTOKEN_BLT, TokenField<UINT64>(pToken, 8), TokenField<UINT64>(pToken, 16), TokenField<UINT64>(pToken, 24),
                  TokenField<UINT>(pToken, 32), sizeof(RECT), pbToken + 36);
        pComposition->m_logicalSurfaces.FindGdiSpriteBitmapFromDxShared(TokenField<UINT64>(pToken, 16), &pSprite);
        if (pSprite)
        {
            hr = pSprite->ProcessPresentHistoryToken(pbToken);
            if (FAILED(hr))
                return TraceHR(hr, 1160);
        }
        break;

    case 6:     // GDI in system memory
        ETW_EVENT(Template_xxq, EVTDESC_SCHEDULE_PRESENTHISTORYTOKEN_GDISYSMEM, TokenField<UINT64>(pToken, 8), TokenField<UINT64>(pToken, 24), TokenField<UINT>(pToken, 16));
        pComposition->m_logicalSurfaces.FindGdiSpriteBitmap(TokenField<UINT64>(pToken, 8), &pSprite);
        if (pSprite)
            pSprite->NotifyDirty(nullptr, TokenField<UINT>(pToken, 16), TokenField<UINT64>(pToken, 24));
        break;

    case 5:     // the capture's section was read
        if (!m_pCaptureResponse ||
            (UINT64)m_pCaptureResponse->GetSection() != TokenField<UINT64>(pToken, 8))
        {
            *pfClaimed = false;
            return hr;
        }
        ReleaseCaptureBitsResponse();
        break;

    default:
        *pfClaimed = false;
        return hr;
    }

    *pfClaimed = true;
    return hr;
}

// 0x7FF4E0B1FC0 CSurfaceManager::SignalDxBltEvents
void CSurfaceManager::SignalDxBltEvents()
{
    for (UINT i = 0; i < m_dxBltEventIds.GetCount(); i++)
    {
        HANDLE hEvent = nullptr;
        if (SUCCEEDED(OpenDxBltEvent(m_dxBltEventIds[i], &hEvent)))
        {
            SetEvent(hEvent);
            CloseHandle(hEvent);
        }
    }
    m_dxBltEventIds.SetCount(0);
    m_dxBltEventIds.ShrinkToSize(sizeof(UINT64));
}

// 0x7FF4E141080 CSurfaceManager::AddDxBltEventId
HRESULT CSurfaceManager::AddDxBltEventId(UINT64 id)
{
    HRESULT hr = S_OK;
    if (m_dxBltEventIds.Find(id) == m_dxBltEventIds.GetCount())
    {
        hr = m_dxBltEventIds.Add(id);
        if (FAILED(hr))
            DoStackCapture(hr, 1348);
    }
    return hr;
}

// 0x7FF4E11955C CSurfaceManager::CleanupUnclaimedTokens
void CSurfaceManager::CleanupUnclaimedTokens()
{
    for (UINT i = 0; i < m_unclaimedTokens.GetCount(); i++)
        GpFree(m_unclaimedTokens[i].pToken);
    m_unclaimedTokens.Reset();
}

// 0x7FF4E0FA558 CSurfaceManager::RecreateTexturesForFlipModelSurfaces
HRESULT CSurfaceManager::RecreateTexturesForFlipModelSurfaces()
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_flipSurfaces.GetCount(); i++)
    {
        hr = m_flipSurfaces[i]->RecreateTextures();
        if (FAILED(hr))
            return TraceHR(hr, 1496);
    }
    SfmDxReportPendingBindingsToDwm();
    return hr;
}

// 0x7FF4E0FCB18 CSurfaceManager::EnsureTexturesForFlipModelSurfaces
HRESULT CSurfaceManager::EnsureTexturesForFlipModelSurfaces()
{
    HRESULT hr = S_OK;
    for (UINT i = 0; i < m_flipSurfaces.GetCount(); i++)
    {
        hr = m_flipSurfaces[i]->EnsureTextures();
        if (FAILED(hr))
            return TraceHR(hr, 1474);
    }
    return hr;
}

// 0x7FF4E1116BC CSurfaceManager::AddDxFlipModelSurface
HRESULT CSurfaceManager::AddDxFlipModelSurface(CDxFlipModelSurface *pSurface)
{
    return m_flipSurfaces.Add(pSurface);
}

// 0x7FF4E111090 CSurfaceManager::RemoveDxFlipModelSurface
void CSurfaceManager::RemoveDxFlipModelSurface(CDxFlipModelSurface *pSurface)
{
    m_flipSurfaces.Remove(pSurface);
}

// 0x7FF4E1114D0 CSurfaceManager::DxOpenSwapChain
// Each buffer's event is named after its shared handle.
HRESULT CSurfaceManager::DxOpenSwapChain(UINT64 hSwapChain, DWM_SWAPCHAIN_INFO *pInfo, UINT *pAccess)
{
    HRESULT hr = S_OK;
    UINT cEvents = 0;
    UINT64 access = 0;
    UINT64 handle = hSwapChain;
    UINT cMaxBuffers = 31;
    HANDLE rgEvents[31];
    SFMDX_SWAPCHAIN_DATA data;

    SetLastError(0);
    if (!SfmDxOpenSwapChain(&handle, &cMaxBuffers, &data, &access))
    {
        hr = HrFromLastError();
        MilInstrumentationCheckHR(4, s_rgIgnoredOpen, 5, hr, 801);
        goto Cleanup;
    }

    if (data.cBuffers > 31)
    {
        hr = (HRESULT)0x88980090;
        MilInstrumentationCheckHR(4, s_rgIgnoredOpen, 5, hr, 805);
        goto Cleanup;
    }

    pInfo->cBuffers = data.cBuffers;
    pInfo->luidAdapter = data.luidAdapter;
    pInfo->width = data.width;
    pInfo->height = data.height;
    pInfo->format = data.format;
    pInfo->hMonitor = data.hMonitor;
    for (UINT i = 0; i < data.cBuffers; i++)
    {
        pInfo->rgShared[i] = data.rgBuffers[i].hShared;
        pInfo->rgEvents[i] = data.rgBuffers[i].hEvent;
    }

    for (UINT i = 0; i < pInfo->cBuffers; i++)
    {
        WCHAR szName[MAX_PATH];
        hr = StringCchPrintfW(szName, ARRAYSIZE(szName), L"FlipEx%x", pInfo->rgShared[i]);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(4, s_rgIgnoredOpen, 5, hr, 826);
            goto Cleanup;
        }
        SetLastError(0);
        rgEvents[i] = OpenEventW(EVENT_MODIFY_STATE, FALSE, szName);
        if (!rgEvents[i])
        {
            hr = HrFromLastError();
            MilInstrumentationCheckHR(4, s_rgIgnoredOpen, 5, hr, 832);
            goto Cleanup;
        }
        cEvents++;
    }

    for (UINT i = 0; i < pInfo->cBuffers; i++)
        pInfo->rgEvents[i] = rgEvents[i];
    *pAccess = (UINT)access;

Cleanup:
    if (FAILED(hr))
    {
        for (UINT i = 0; i < cEvents; i++)
            CloseHandle(rgEvents[i]);
    }
    return hr;
}

// 0x7FF4E111048 CSurfaceManager::DxReleaseSwapChain
HRESULT CSurfaceManager::DxReleaseSwapChain(UINT64 hSwapChain, bool fNotifyDwm)
{
    UINT64 handle = hSwapChain;
    SetLastError(0);
    if (!SfmDxReleaseSwapChain(&handle, fNotifyDwm))
        return TraceHR(HrFromLastError(), 870);
    return S_OK;
}

// 0x7FF4E111000 CSurfaceManager::DxSetSwapChainBindingStatus
HRESULT CSurfaceManager::DxSetSwapChainBindingStatus(UINT64 hSwapChain, bool fBound)
{
    UINT64 handle = hSwapChain;
    SetLastError(0);
    if (!SfmDxSetSwapChainBindingStatus(&handle, fBound))
        return TraceHR(HrFromLastError(), 889);
    return S_OK;
}

// 0x7FF4E1122A0 CSurfaceManager::DxQuerySwapChainBindingStatus
HRESULT CSurfaceManager::DxQuerySwapChainBindingStatus(UINT64 hSwapChain, bool *pfBound, ULONG *pcPending)
{
    UINT64 handle = hSwapChain;
    BOOL fBound = FALSE;
    SetLastError(0);
    if (!SfmDxQuerySwapChainBindingStatus(&handle, &fBound, pcPending))
        return TraceHR(HrFromLastError(), 911);
    *pfBound = fBound != 0;
    return S_OK;
}
