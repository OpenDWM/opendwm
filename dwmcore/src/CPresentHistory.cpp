// docs/CPresentHistory.md.

#include "CPresentHistory.h"
#include "CComposition.h"
#include "CPartitionManager.h"
#include "CSurfaceManager.h"
#include "CWindowNode.h"
#include "AsyncFlushResponse.h"
#include "CaptureBitsResponse.h"
#include "IMilRedirectedGDISurfaceManager.h"
#include "IMilServerChannel.h"
#include "Instrumentation.h"
#include "EtwEvents.h"

// The token buffer ProcessPresentHistory reads into (shared: only the partition's thread uses it).
static BYTE s_rgPresentHistoryTokens[2048];    // 0x7FF4E18C610

// D3DKMT_PRESENTHISTORYTOKEN::Model of the tokens the present history keeps itself (D3DKMT_PM_REDIRECTED_VISTABLT,
// guess: name); the others go to the SFM surface manager.
static const UINT c_tokenModelWindow = 4;

typedef CGenericTableMap<ULONG, CPresentHistory::TokenToWindowRecord> TokenToWindowMap;

// 0x7FF4E1015EC CPresentHistory::CPresentHistory
CPresentHistory::CPresentHistory()
    : m_pComposition(nullptr), m_deferredTokens(nullptr, 0), m_postPresentResponses(nullptr, 0)
{
    TokenToWindowMap::Initialize(&m_windows);
    m_hrPresentHistory = S_OK;
    m_cFlushes = 0;
    m_cCaptureFrames = 0;
    m_cCaptureFlushes = 0;
}

// 0x7FF4E119F48 CPresentHistory::~CPresentHistory
CPresentHistory::~CPresentHistory()
{
    ReleaseResponses();
    for (;;)
    {
        void *pRestart = nullptr;
        void *pRecord = RtlEnumerateGenericTableWithoutSplaying(&m_windows, &pRestart);
        if (!pRecord)
            break;
        RtlDeleteElementGenericTable(&m_windows, pRecord);
    }
}

// 0x7FF4E119F9C CPresentHistory::ReleaseResponses
// The count stays (as the original; only the destructor calls it).
void CPresentHistory::ReleaseResponses()
{
    for (UINT i = 0; i < m_postPresentResponses.GetCount(); i++)
    {
        if (m_postPresentResponses[i])
        {
            m_postPresentResponses[i]->Release();
            m_postPresentResponses[i] = nullptr;
        }
    }
}

// 0x7FF4E0B2E60 CPresentHistory::ProcessPresentHistory
// Reads the DX present history in batches: window tokens go to the window registered for their surface id (kept for
// later when none claims them), the others to the SFM surface manager. A token that changed a window asks for a
// composition pass; a failed read flushes the history. A capture that waited 8 frames is abandoned.
HRESULT CPresentHistory::ProcessPresentHistory()
{
    HRESULT hr = S_OK;
    int fUsing = 0;
    UINT cTokens = 0;
    UINT cProcessed = 0;
    UINT cAllTokens = 0;
    UINT cBatches = 0;
    IMilRedirectedGDISurfaceManager *pSurfaceManager = m_pComposition->m_pSurfaceManager;
    if (pSurfaceManager)
        pSurfaceManager->AddRef();
    ETW_EVENT0(EVTDESC_MILEVENT_MEDIA_UCE_PROCESSPRESENTHISTORY_Start);

    if (m_cCaptureFrames && ++m_cCaptureFrames > 8)
    {
        FlushPresentHistory();
        m_cCaptureFlushes++;
    }
    if (pSurfaceManager)
    {
        hr = pSurfaceManager->UsingPresentHistory(&fUsing);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 317);
            goto Cleanup;
        }
    }
    if (!fUsing)
        goto Cleanup;

    hr = m_pComposition->GetSfmSurfaceManager()->ProcessUnclaimedTokens(m_pComposition);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 327);
        goto Cleanup;
    }
    cProcessed = ProcessDeferredTokens();
    m_hrPresentHistory = pSurfaceManager->GetPresentHistory(sizeof(s_rgPresentHistoryTokens), s_rgPresentHistoryTokens,
                                                            &cTokens);
    if (SUCCEEDED(m_hrPresentHistory))
    {
        while (cTokens)
        {
            cAllTokens += cTokens;
            const BYTE *pToken = s_rgPresentHistoryTokens;
            for (UINT i = 0; i < cTokens; i++)
            {
                UINT model = *reinterpret_cast<const UINT *>(pToken);
                if (model != c_tokenModelWindow)
                {
                    hr = m_pComposition->GetSfmSurfaceManager()->ProcessPresentHistoryToken(
                        reinterpret_cast<_D3DKMT_PRESENTHISTORYTOKEN *>(const_cast<BYTE *>(pToken)), m_pComposition);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 377);
                        goto Cleanup;
                    }
                }
                else
                {
                    ULARGE_INTEGER token = *reinterpret_cast<const ULARGE_INTEGER *>(pToken + 8);
                    bool fProcessed = false;
                    if (ProcessPresentHistoryToken(token, &fProcessed))
                        cProcessed++;
                    if (!fProcessed)
                    {
                        DeferredToken deferred = { token, 1, 0 };
                        hr = m_deferredTokens.Add(deferred);
                        if (FAILED(hr))
                        {
                            DoStackCapture(hr, 369);
                            goto Cleanup;
                        }
                    }
                }
                pToken += *reinterpret_cast<const UINT *>(pToken + 4);
            }
            cBatches++;
            m_hrPresentHistory = pSurfaceManager->GetPresentHistory(sizeof(s_rgPresentHistoryTokens),
                                                                    s_rgPresentHistoryTokens, &cTokens);
            if (FAILED(m_hrPresentHistory))
                break;
        }
    }
    m_pComposition->GetSfmSurfaceManager()->ApplyUpdates();
    if (cProcessed)
        g_pPartitionManager->ScheduleCompositionPass(m_pComposition);
    if (FAILED(m_hrPresentHistory))
        FlushPresentHistory();

Cleanup:
    ETW_EVENT(Template_qq, EVTDESC_MILEVENT_MEDIA_UCE_PROCESSPRESENTHISTORY_Stop, cAllTokens, cBatches);
    if (pSurfaceManager)
        pSurfaceManager->Release();
    return hr;
}

// 0x7FF4E0B2FD0 CPresentHistory::ProcessDeferredTokens
// Returns the number that changed a window.
UINT CPresentHistory::ProcessDeferredTokens()
{
    UINT cProcessed = 0;
    UINT i = 0;
    if (!m_deferredTokens.GetCount())
        return cProcessed;
    ETW_EVENT0(EVTDESC_MILEVENT_MEDIA_UCE_PROCESSDEFERREDTOKENS_Start);
    while (i < m_deferredTokens.GetCount())
    {
        bool fProcessed = false;
        if (ProcessPresentHistoryToken(m_deferredTokens[i].token, &fProcessed))
            cProcessed++;
        if (fProcessed || ++m_deferredTokens[i].cAttempts <= 100)
        {
            i++;
        }
        else
        {
            UINT cLast = m_deferredTokens.GetCount() - 1;
            if (i < cLast)
                m_deferredTokens[i] = m_deferredTokens[cLast];
            m_deferredTokens.SetCount(cLast);
        }
    }
    ETW_EVENT0(EVTDESC_MILEVENT_MEDIA_UCE_PROCESSDEFERREDTOKENS_Stop);
    return cProcessed;
}

// 0x7FF4E112978 CPresentHistory::ProcessPresentHistoryToken
// *pfProcessed: a window took the token; returns whether that changed its content.
bool CPresentHistory::ProcessPresentHistoryToken(ULARGE_INTEGER token, bool *pfProcessed)
{
    *pfProcessed = false;
    TokenToWindowRecord key = { token.HighPart, nullptr };
    TokenToWindowRecord *pRecord =
        static_cast<TokenToWindowRecord *>(RtlLookupElementGenericTable(&m_windows, &key));
    if (!pRecord)
        return false;
    bool fChanged = false;
    pRecord->pWindowNode->ProcessPresentHistoryToken(token, &fChanged, pfProcessed);
    return fChanged;
}

// 0x7FF4E0C16A0 CPresentHistory::AreDxUpdatesOutstanding
// Whether the next frame must look at the present history again.
bool CPresentHistory::AreDxUpdatesOutstanding()
{
    bool fOutstanding = m_pComposition->GetSfmSurfaceManager()->IsUpdatePollingRequired();
    void *pRestart = nullptr;
    while (!fOutstanding)
    {
        TokenToWindowRecord *pRecord =
            static_cast<TokenToWindowRecord *>(RtlEnumerateGenericTableWithoutSplaying(&m_windows, &pRestart));
        if (!pRecord)
            break;
        fOutstanding = pRecord->pWindowNode->HasPendingDxUpdates();
    }
    return fOutstanding;
}

// 0x7FF4E0FBF70 CPresentHistory::FlushPresentHistory
// Forgets every token (the windows' and the deferred ones) and answers a waiting capture. Each window's
// FlushPresentHistoryTokens unregisters its ids, so the loop always takes the first record.
void CPresentHistory::FlushPresentHistory()
{
    m_cFlushes++;
    m_deferredTokens.SetCount(0);
    for (;;)
    {
        void *pRestart = nullptr;
        TokenToWindowRecord *pRecord =
            static_cast<TokenToWindowRecord *>(RtlEnumerateGenericTableWithoutSplaying(&m_windows, &pRestart));
        if (!pRecord)
            break;
        pRecord->pWindowNode->FlushPresentHistoryTokens();
    }
    m_pComposition->GetSfmSurfaceManager()->FlushCaptureResponse();
}

// 0x7FF4E0B19B8 CPresentHistory::ProcessPostPresentResponse
// After a present (or a frame that presented nothing): every queued response is completed and released. Returns the
// first failure.
HRESULT CPresentHistory::ProcessPostPresentResponse()
{
    HRESULT hr = S_OK;
    UINT cResponses = m_postPresentResponses.GetCount();
    if (!cResponses)
        return hr;
    for (UINT i = 0; i < cResponses; i++)
    {
        ResponseItem *pResponse = m_postPresentResponses[i];
        if (!pResponse)
            continue;
        HRESULT hrComplete = pResponse->PresentComplete();
        if (FAILED(hrComplete))
            DoStackCapture(hrComplete, 761);
        if (SUCCEEDED(hr) && FAILED(hrComplete))
            hr = hrComplete;
        if (m_postPresentResponses[i])
        {
            m_postPresentResponses[i]->Release();
            m_postPresentResponses[i] = nullptr;
        }
    }
    m_postPresentResponses.SetCount(0);
    return hr;
}

// 0x7FF4E10EBD8 CPresentHistory::QueuePostPresentResponse
// A zombie partition answers nothing (UCEERR_CHANNELSYNCABANDONED).
HRESULT CPresentHistory::QueuePostPresentResponse(ResponseItem *pResponse)
{
    if (m_pComposition->m_state & PartitionState_Zombie)
        return TraceHR(UCEERR_CHANNELSYNCABANDONED, 838);
    HRESULT hr = m_postPresentResponses.Add(pResponse);
    if (FAILED(hr))
        return TraceHR(hr, 825);
    pResponse->AddRef();
    return hr;
}

// 0x7FF4E10EC54 CPresentHistory::AddCaptureBitsResponse
// Only one capture at a time; it waits for every window's outstanding DX updates and for the SFM surfaces.
HRESULT CPresentHistory::AddCaptureBitsResponse(CaptureBitsResponse *pResponse)
{
    if (m_cCaptureFrames)
        return TraceHR(E_UNEXPECTED, 660);
    void *pRestart = nullptr;
    for (;;)
    {
        TokenToWindowRecord *pRecord =
            static_cast<TokenToWindowRecord *>(RtlEnumerateGenericTableWithoutSplaying(&m_windows, &pRestart));
        if (!pRecord)
            break;
        AnyMatchPolicy policy;
        HRESULT hr = pRecord->pWindowNode->AddResponseToOutstandingDxSurfaces(policy, pResponse);
        if (FAILED(hr))
            return TraceHR(hr, 671);
    }
    m_pComposition->GetSfmSurfaceManager()->SetCaptureBitsResponse(pResponse);
    m_cCaptureFrames = 1;
    return S_OK;
}

// 0x7FF4E11C238 CPresentHistory::AddAsyncFlushResponse
// The reply waits for the DX updates of tokenId that are outstanding now; with none it goes out after the next
// present. On failure the reply carries the error.
HRESULT CPresentHistory::AddAsyncFlushResponse(IMilServerChannel *pChannel, UINT flushId, UINT tokenId)
{
    HRESULT hr = S_OK;
    AsyncFlushResponse *pResponse = HeapNew<AsyncFlushResponse>(this, pChannel, flushId);
    if (!pResponse)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 563);
        AsyncFlushCompletion(pChannel, flushId, E_OUTOFMEMORY);
        return hr;
    }

    ProcessTokenMatchPolicy policy = { tokenId };
    void *pRestart = nullptr;
    for (;;)
    {
        TokenToWindowRecord *pRecord =
            static_cast<TokenToWindowRecord *>(RtlEnumerateGenericTableWithoutSplaying(&m_windows, &pRestart));
        if (!pRecord)
            break;
        hr = pRecord->pWindowNode->AddResponseToOutstandingDxSurfaces(policy, pResponse);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 575);
            break;
        }
    }
    if (FAILED(hr))
        pResponse->SetFailure(hr);
    pResponse->ReleaseDxSurfaceReference();
    pResponse->Release();
    return hr;
}

// 0x7FF4E11C3E8 CPresentHistory::AsyncFlushCompletion
HRESULT CPresentHistory::AsyncFlushCompletion(IMilServerChannel *pChannel, UINT flushId, HRESULT hrFlush)
{
    MIL_MESSAGE message;
    memset(&message, 0, sizeof(message));
    message.type = MilMessageClass::AsyncFlushReply;
    message.asyncFlushReply.flushId = flushId;
    message.asyncFlushReply.hr = hrFlush;
    return TraceHR(pChannel->PostMessageToChannel(&message), 628);
}

// 0x7FF4E1156C4 CPresentHistory::RegisterForDxUpdates
// A deferred token the window takes now is dropped from the list.
HRESULT CPresentHistory::RegisterForDxUpdates(CWindowNode *pWindowNode, ULONG id)
{
    static const HRESULT s_rgIgnore[] = { (HRESULT)0x90000005 };    // 0x7FF4E177E50
    HRESULT hr = m_hrPresentHistory;
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgIgnore, ARRAYSIZE(s_rgIgnore), hr, 466);
        return hr;
    }
    UINT i = 0;
    while (i < m_deferredTokens.GetCount())
    {
        bool fChanged = false;
        bool fProcessed = false;
        ULARGE_INTEGER token = m_deferredTokens[i].token;
        if (token.HighPart == id && pWindowNode->ProcessPresentHistoryToken(token, &fChanged, &fProcessed) &&
            fProcessed)
        {
            UINT cLast = m_deferredTokens.GetCount() - 1;
            if (i < cLast)
                m_deferredTokens[i] = m_deferredTokens[cLast];
            m_deferredTokens.SetCount(cLast);
        }
        else
        {
            i++;
        }
    }
    TokenToWindowRecord record = { id, pWindowNode };
    if (!RtlInsertElementGenericTable(&m_windows, &record, sizeof(record), nullptr))
    {
        hr = E_OUTOFMEMORY;
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgIgnore, ARRAYSIZE(s_rgIgnore), hr, 494);
    }
    return hr;
}

// 0x7FF4E114658 CPresentHistory::UnregisterForDxUpdates
void CPresentHistory::UnregisterForDxUpdates(ULONG id)
{
    TokenToWindowRecord key = { id, nullptr };
    RtlDeleteElementGenericTable(&m_windows, &key);
}
