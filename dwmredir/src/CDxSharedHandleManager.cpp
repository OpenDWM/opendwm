// docs/CDxSharedHandleManager.md: the shared surface ring of one window.

#include "CDxSharedHandleManager.h"

#include <string.h>
#include <xmmintrin.h>

#include "DuceHelper.h"
#include "Etw.h"
#include "Instrumentation.h"
#include "WPF.h"

namespace
{
    const HRESULT c_hrNoBufferFree = (HRESULT)0x88980095;       // no buffer is free yet, or a reset is in progress: the client retries
    const HRESULT c_hrNoBufferNow = (HRESULT)0x88980091;        // no buffer free and no waiting asked for; or the wrong monitor
    const HRESULT c_hrDeviceLost = (HRESULT)0x8898009A;         // the flip chain says its device is lost
    const HRESULT c_hrWrongAdapter = (HRESULT)0x8898009E;       // no entry for this adapter, and it is the flip chain's own

    const LONG c_rgGetSharedHandleExpected[] = {E_INVALIDARG, c_hrNoBufferFree, c_hrNoBufferNow, c_hrDeviceLost, c_hrWrongAdapter};    // 0x7FF71997C58
    const LONG c_rgIndexExpected[] = {c_hrNoBufferFree, c_hrNoBufferNow};                                                          // 0x7FF71997C70
    const LONG c_rgEntryExpected[] = {E_INVALIDARG};                                                                               // 0x7FF71998DE0
    const LONG c_rgTimingExpected[] = {(LONG)0x8000000A, (LONG)0x88982F0C, (LONG)0x88980092, (LONG)0x88980094};                    // 0x7FF71998DE8

    HRESULT TraceShared(HRESULT hr, UINT line)
    {
        MilInstrumentationCheckHR(5, c_rgGetSharedHandleExpected, ARRAYSIZE(c_rgGetSharedHandleExpected), hr, line);
        return hr;
    }

    bool SameLuid(const LUID &a, const LUID &b)
    {
        return a.LowPart == b.LowPart && a.HighPart == b.HighPart;
    }
}

// 0x7FF7198B130 CDxSharedHandleManager::Create
// The block comes from Alloc, and the original sets only the pointers, handles, the timing reader, +0xC8 and the array before Initialize.
// The adapter and format of the last share stay uninitialised until the first share; here they are zero, which nothing can tell apart,
// as they are read only after a share wrote them.
HRESULT CDxSharedHandleManager::Create(MIL_CHANNEL__ *pChannel, SharedDisplaySurfaceFlags flags, RECT *prc, HMIL_RESOURCE hFlipChain,
                                       HMIL_RESOURCE hNode, CDxSharedHandleManager **ppManager)
{
    if (!pChannel)
        return TraceHR(E_INVALIDARG, 0x30);
    if (!hFlipChain)
        return TraceHR(E_INVALIDARG, 0x31);

    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CDxSharedHandleManager));
    if (!pv)
        return TraceHR(E_OUTOFMEMORY, 0x35);
    memset(pv, 0, sizeof(CDxSharedHandleManager));
    CDxSharedHandleManager *pManager = static_cast<CDxSharedHandleManager *>(pv);
    new (&pManager->m_flipChainData) SharedBufferDataFlipChain();
    new (&pManager->m_rgFramesInFlight) DynArray<FrameInFlight>();

    HRESULT hr = pManager->Initialize(pChannel, flags, prc, hFlipChain, hNode);
    if (FAILED(hr))
    {
        // BUG FIX: the original keeps the references Initialize took on the flip chain and the node.
        TraceHR(hr, 0x3B);
        pManager->Destroy(pChannel);
        return hr;
    }
    *ppManager = pManager;
    return hr;
}

// 0x7FF7198B230 CDxSharedHandleManager::Initialize
// The flip chain writes the counters it starts from into m_dwmData during the flush of InitializeSharedHandleDataObjects
// (../dwmcore: CFlipChain::ProcessInitializeSharedDataObjects), and takes over the reader. After a failure, Destroy gives back what was
// taken.
HRESULT CDxSharedHandleManager::Initialize(MIL_CHANNEL__ *pChannel, SharedDisplaySurfaceFlags flags, RECT *prc, HMIL_RESOURCE hFlipChain,
                                           HMIL_RESOURCE hNode)
{
    memset(&m_dwmData, 0, sizeof(m_dwmData));
    memset(&m_flipChainData, 0, sizeof(m_flipChainData));

    HRESULT hr = DuceHelper::AddRefResource(pChannel, hFlipChain);
    if (FAILED(hr))
        return TraceHR(hr, 0x59);
    m_hFlipChain = hFlipChain;
    hr = DuceHelper::AddRefResource(pChannel, hNode);
    if (FAILED(hr))
        return TraceHR(hr, 0x5C);
    m_hNode = hNode;

    CMrowReader<SharedBufferDataDwm> *pReader = nullptr;
    hr = CLocalMrowWriter<SharedBufferDataDwm>::Create(nullptr, &m_pWriter);
    if (FAILED(hr))
        return TraceHR(hr, 0x64);
    hr = m_pWriter->GetReader(&pReader);
    if (FAILED(hr))
        return TraceHR(hr, 0x69);
    hr = DuceHelper::WindowRedirection_FlipChain_InitializeSharedHandleDataObjects(
        pChannel, m_hFlipChain, flags, prc, pReader, &m_dwmData, reinterpret_cast<CMrowReader<SharedBufferDataFlipChain> **>(&m_pFlipChainReader));
    if (FAILED(hr))
        return TraceHR(hr, 0x73);

    m_cRefusals = 0;
    m_uRefusedUpdate = 0;
    m_fResetPending = false;
    SendUpdatedDwmData();
    m_hSharedSurface = nullptr;
    return hr;
}

// 0x7FF71989D8C CDxSharedHandleManager::~CDxSharedHandleManager
// The handles are not released here: Destroy does that.
CDxSharedHandleManager::~CDxSharedHandleManager()
{
    if (m_pWriter)
        delete m_pWriter;
    if (m_pFlipChainReader)
        delete m_pFlipChainReader;
    if (m_pTimingReader)
        delete m_pTimingReader;
}

// 0x7FF71989D20 CDxSharedHandleManager::Destroy
// Both releases are tried, and the second's result is returned. After a failed Initialize there may be neither.
HRESULT CDxSharedHandleManager::Destroy(MIL_CHANNEL__ *pChannel)
{
    HRESULT hr = S_OK;
    if (m_hFlipChain && FAILED(hr = DuceHelper::ReleaseResource(pChannel, m_hFlipChain)))
        TraceHR(hr, 0x97);
    if (m_hNode && FAILED(hr = DuceHelper::ReleaseResource(pChannel, m_hNode)))
        TraceHR(hr, 0x98);
    this->~CDxSharedHandleManager();
    WPF::g_pProcessHeap->Free(this);
    return hr;
}

// 0x7FF71989E78 CDxSharedHandleManager::GetUpdatedFlipChainData
// The copy's own failure is not looked at. The result is the release's.
// BUG FIX: after a failed read the original copies all the same, through a null pointer. Ours keeps the row it has.
HRESULT CDxSharedHandleManager::GetUpdatedFlipChainData()
{
    const SharedBufferDataFlipChain *pData = nullptr;
    HRESULT hr = m_pFlipChainReader->GetReadPointer(1, &pData);
    if (FAILED(hr))
        return TraceHR(hr, 0x1CE);
    m_flipChainData.Copy(*pData);
    hr = m_pFlipChainReader->ReleaseReadPointer(pData);
    if (FAILED(hr))
        TraceHR(hr, 0x1D6);
    RetireFramesInFlight();
    return hr;
}

// 0x7FF71989EE4 CDxSharedHandleManager::RetireFramesInFlight
// Drops the frames whose token the flip chain has taken. The tokens are compared by their low halves.
void CDxSharedHandleManager::RetireFramesInFlight()
{
    if (m_flipChainData.m_cBuffers <= 1)
        return;

    const UINT cFrames = m_rgFramesInFlight.m_cCount;
    UINT cRetired = 0;
    while (cRetired < cFrames && m_rgFramesInFlight[cRetired].token.LowPart <= m_flipChainData.m_tokenPending.LowPart)
        ++cRetired;
    if (!cRetired)
        return;

    // DynArray's RemoveRange, inlined: the range check cannot fail here.
    if (cRetired > cFrames)
    {
        TraceHR(E_INVALIDARG, 0x214);
        return;
    }
    const UINT cLeft = cFrames - cRetired;
    if (cLeft)
        memmove(m_rgFramesInFlight.GetDataBuffer(), m_rgFramesInFlight.GetDataBuffer() + cRetired, sizeof(FrameInFlight) * cLeft);
    m_rgFramesInFlight.m_cCount = cLeft;
}

// 0x7FF71989F0C CDxSharedHandleManager::SendUpdatedDwmData
void CDxSharedHandleManager::SendUpdatedDwmData()
{
    HRESULT hr = m_pWriter->UpdateData(&m_dwmData);
    if (FAILED(hr))
        TraceHR(hr, 0x23E);
}

// 0x7FF7198A5EC CDxSharedHandleManager::UpdateFramesInFlight
// Kept only with more than one buffer, for GetCompositionTimingInfo. The original leaves the last four bytes of the entry as stack padding.
void CDxSharedHandleManager::UpdateFramesInFlight(ULARGE_INTEGER token, int cRefreshes)
{
    if (m_flipChainData.m_cBuffers <= 1)
        return;
    RetireFramesInFlight();
    FrameInFlight frame;
    frame.token = token;
    frame.cRefreshes = cRefreshes;
    frame.reserved = 0;
    m_rgFramesInFlight.Add(frame);
}

// Inlined in MarkSharedHandleBltPending and UpdateRedirBltSurfaceValid: the flip chain has the client's update, so the ring moves on by one
// buffer. Only the low half of the update count moves, and its wrap asks for a reset at the next share.
// BUG FIX: the original divides by the buffer count without a look, which is 0 until a row of the flip chain's has been read.
void CDxSharedHandleManager::AdvanceRing(unsigned __int64 uToken, int cRefreshes)
{
    GetUpdatedFlipChainData();
    ULARGE_INTEGER &update = reinterpret_cast<ULARGE_INTEGER &>(m_dwmData.token);
    m_fResetPending = ++update.LowPart == 0;
    m_dwmData.tokenLast = uToken;
    m_dwmData.iRead = m_dwmData.iNextWrite;
    if (m_flipChainData.m_cBuffers)
        m_dwmData.iNextWrite = (m_dwmData.iNextWrite + 1) % m_flipChainData.m_cBuffers;
    ULARGE_INTEGER token;
    token.QuadPart = uToken;
    UpdateFramesInFlight(token, cRefreshes);
    SendUpdatedDwmData();
}

// 0x7FF7198AD8C CDxSharedHandleManager::GetIndexOfBufferToShare
// Waiting for a free buffer is asked for, or implied by a ring of more than one, unless the same update count has been refused more than
// 60 times. The refusal says which: 0x88980095 is "try again", 0x88980091 "not now".
HRESULT CDxSharedHandleManager::GetIndexOfBufferToShare(bool fWaitForFree, UINT *piBuffer)
{
    bool fStrict = true;
    if (fWaitForFree || m_flipChainData.m_cBuffers > 1)
    {
        if (m_uRefusedUpdate == m_dwmData.token)
            fStrict = m_cRefusals <= 60;
    }
    else
    {
        fStrict = false;
    }

    if (GetAvailableEmptyBuffers(fStrict))
    {
        *piBuffer = m_dwmData.iNextWrite;
        return S_OK;
    }
    HRESULT hr = fStrict ? c_hrNoBufferFree : c_hrNoBufferNow;
    MilInstrumentationCheckHR(5, c_rgIndexExpected, ARRAYSIZE(c_rgIndexExpected), hr, 0x209);
    return hr;
}

// 0x7FF7198ADD8 CDxSharedHandleManager::GetAvailableEmptyBuffers
// With one buffer, it is free when nothing is pending, the frame is not older than the last completion and the flip chain has completed
// the last update; or always, when not strict. With more, the buffers between the next write and the flip chain's retire index.
UINT CDxSharedHandleManager::GetAvailableEmptyBuffers(bool fStrict)
{
    const UINT cBuffers = m_flipChainData.m_cBuffers;
    if (cBuffers == 1)
    {
        if (!fStrict || (!m_flipChainData.m_cPending && m_flipChainData.m_qpcFrame >= m_flipChainData.m_qpcComplete &&
                         m_flipChainData.m_tokenComplete.QuadPart == m_dwmData.tokenLast))
            return 1;
        return 0;
    }
    if (cBuffers > 1)
        return (cBuffers + m_flipChainData.m_iRetire - m_dwmData.iNextWrite) % cBuffers;
    return 0;
}

// 0x7FF7198AD20 CDxSharedHandleManager::ShareSurfEntryIndexFromLuidAndMonitor
HRESULT CDxSharedHandleManager::ShareSurfEntryIndexFromLuidAndMonitor(LUID luidAdapter, HMONITOR hMonitor, bool fMonitorSpecific, UINT *piEntry)
{
    const UINT cEntries = m_flipChainData.m_cEntries;
    UINT i = 0;
    for (; i < cEntries; ++i)
    {
        const SharedBufferDataFlipChain::SharedSurfaceEntry &entry = m_flipChainData.m_pEntries[i];
        if (entry.hMonitor == hMonitor && SameLuid(entry.luidAdapter, luidAdapter) && entry.fMonitorSpecific == fMonitorSpecific)
            break;
    }
    if (i == cEntries)
    {
        MilInstrumentationCheckHR(5, c_rgEntryExpected, ARRAYSIZE(c_rgEntryExpected), E_INVALIDARG, 0x263);
        return E_INVALIDARG;
    }
    *piEntry = i;
    return S_OK;
}

// 0x7FF7198AB94 CDxSharedHandleManager::GetSharedHandle
// The surface the client is to render into next, by adapter and monitor. With no handle for it, the flip chain is asked to make one and
// the client is told to try again. Refusals are counted per update count; after 60 the ring stops waiting for a free buffer, and a wrapped
// update count is reset once the refusals run out or the flip chain has completed nothing.
HRESULT CDxSharedHandleManager::GetSharedHandle(MIL_CHANNEL__ *pChannel, LUID luidAdapter, HMONITOR hMonitor, bool fWaitForFree,
                                                SharedDisplaySurfaceFlags flags, void **phSurface, DXGI_FORMAT *pFormat, unsigned __int64 *puUpdate)
{
    *phSurface = nullptr;
    *pFormat = DXGI_FORMAT_UNKNOWN;
    *puUpdate = 0;
    UINT iBuffer = 0;

    HRESULT hr = GetUpdatedFlipChainData();
    if (FAILED(hr))
    {
        TraceShared(hr, 0xC1);
        goto Done;
    }
    if (m_flipChainData.m_flags & 1)
    {
        hr = TraceShared(c_hrDeviceLost, 0xC7);
        goto Done;
    }
    if (m_flipChainData.m_flags & 2)
    {
        hr = TraceShared(c_hrNoBufferNow, 0xCC);
        goto Done;
    }

    if (m_fResetPending)
    {
        ++m_cRefusals;
        m_fResetPending = m_cRefusals <= 60 && m_flipChainData.m_tokenComplete.LowPart != 0xFFFFFFFF;
        if (m_fResetPending)
        {
            hr = TraceShared(c_hrNoBufferFree, 0xE1);
            goto Done;
        }
        if (m_flipChainData.m_tokenComplete.LowPart != 0xFFFFFFFF)
        {
            hr = DuceHelper::WindowNode_FlushDxUpdates(pChannel, m_hNode);
            if (FAILED(hr))
            {
                TraceShared(hr, 0xEB);
                goto Done;
            }
        }
        reinterpret_cast<ULARGE_INTEGER &>(m_dwmData.tokenLast).LowPart = 0;
        reinterpret_cast<ULARGE_INTEGER &>(m_dwmData.token).LowPart = 1;
        m_cRefusals = 0;
        hr = DuceHelper::FlipChain_ResetSourceFrameCounters(pChannel, m_hFlipChain);
        if (FAILED(hr))
        {
            TraceShared(hr, 0xF3);
            goto Done;
        }
        hr = MilComposition_SyncFlush(pChannel);
        if (FAILED(hr))
        {
            TraceShared(hr, 0xF4);
            goto Done;
        }
        SendUpdatedDwmData();
    }

    hr = GetIndexOfBufferToShare(fWaitForFree, &iBuffer);
    if (FAILED(hr))
    {
        TraceShared(hr, 0xFB);
    }
    else
    {
        UINT iEntry = 0;
        hr = ShareSurfEntryIndexFromLuidAndMonitor(luidAdapter, hMonitor, ((flags.flags >> 3) & 1) != 0, &iEntry);
        if (FAILED(hr))
        {
            TraceShared(hr, 0x104);
            if (SameLuid(luidAdapter, m_flipChainData.m_luidAdapter))
            {
                hr = TraceShared(c_hrWrongAdapter, 0x10E);
                goto Done;
            }
            if (hMonitor && hMonitor == m_flipChainData.m_hMonitor)
            {
                hr = TraceShared(E_INVALIDARG, 0x113);
                goto Done;
            }
        }
        else
        {
            const SharedBufferDataFlipChain::SharedSurfaceEntry &entry = m_flipChainData.m_pEntries[iEntry];
            m_hSharedSurface = entry.rgHandles[iBuffer];
            *phSurface = m_hSharedSurface;
            m_formatShared = entry.format;
            *pFormat = m_formatShared;
            *puUpdate = m_dwmData.token;
        }
    }

    if (*phSurface)
    {
        m_luidShared = luidAdapter;
    }
    else
    {
        HRESULT hrRequest = DuceHelper::WindowRedirection_FlipChain_RequestSharedHandle(pChannel, m_hFlipChain, luidAdapter, hMonitor, flags);
        if (FAILED(hrRequest))
            TraceShared(hrRequest, 0x12F);
        hr = MilChannel_CommitChannel(pChannel);
        if (FAILED(hr))
            TraceShared(hr, 0x130);
        else
            hr = TraceShared(c_hrNoBufferFree, 0x135);
    }

Done:
    if (FAILED(hr) && hr != E_INVALIDARG && hr != c_hrWrongAdapter)
    {
        if (m_uRefusedUpdate != m_dwmData.token)
        {
            m_cRefusals = 0;
            m_uRefusedUpdate = m_dwmData.token;
        }
        ++m_cRefusals;
    }

    if (EtwEnabled(RedirGetSharedHandle_Info))
    {
        const UINT cAvailable = GetAvailableEmptyBuffers(true);
        Template_qqqqqp(Microsoft_Windows_Dwm_RedirHandle, &RedirGetSharedHandle_Info, (ULONG)(*puUpdate >> 32), (ULONG)*puUpdate, cAvailable, iBuffer,
                        m_flipChainData.m_iRetire, *phSurface);
    }
    return hr;
}

// 0x7FF7198A4F4 CDxSharedHandleManager::MarkSharedHandleBltPending
// The client has presented into the surface last handed out: the node is told, and the ring moves on by one. hUnused is the outstanding
// surface, which the original passes and does not read.
HRESULT CDxSharedHandleManager::MarkSharedHandleBltPending(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE, unsigned __int64 uToken, SharedDisplaySurfaceFlags flags,
                                                           const RECT *prcDirty, ULONG dwProcessId, int cRefreshes)
{
    HRESULT hr = DuceHelper::WindowNode_NotifyDxUpdate(pChannel, m_hNode, m_hFlipChain, uToken, m_luidShared, m_hSharedSurface, dwProcessId, flags,
                                                       prcDirty, cRefreshes);
    if (FAILED(hr))
    {
        TraceHR(hr, 0x170);
    }
    else
    {
        AdvanceRing(uToken, cRefreshes);
        if (EtwEnabled(RedirUpdateSharedSurface_Info))
        {
            const UINT cAvailable = GetAvailableEmptyBuffers(true);
            Template_qqqqqp(Microsoft_Windows_Dwm_RedirHandle, &RedirUpdateSharedSurface_Info, (ULONG)(uToken >> 32), (ULONG)uToken, cAvailable,
                            m_dwmData.iRead, m_flipChainData.m_iRetire, m_hSharedSurface);
        }
    }
    m_hSharedSurface = nullptr;
    return hr;
}

// ---- Layer 8 -----------------------------------------------------------------------------------------------------------------------

// 0x7FF71993B50 CDxSharedHandleManager::UpdateRedirBltSurfaceValid
// 0x80000004, the blt model: the client has drawn into its redirection surface, which the window's DX image (not the ring's flip chain,
// though they are the same unless a recreation is pending) shows at once. The node gets the update count as its token, and the ring moves
// on as MarkSharedHandleBltPending moves it, with the client's token as the last one.
HRESULT CDxSharedHandleManager::UpdateRedirBltSurfaceValid(MIL_CHANNEL__ *pChannel, HMIL_RESOURCE hDxImage, LUID luidAdapter, void *hSurface,
                                                           unsigned __int64 uToken, SharedDisplaySurfaceFlags flags, const RECT *prcDirty,
                                                           ULONG dwProcessId, int cRefreshes)
{
    HRESULT hr = DuceHelper::WindowNode_NotifyDxImmediateUpdate(pChannel, m_hNode, hDxImage, m_dwmData.token, luidAdapter, hSurface, dwProcessId,
                                                                flags, prcDirty);
    if (FAILED(hr))
    {
        TraceHR(hr, 0x1AA);
        return hr;
    }
    AdvanceRing(uToken, cRefreshes);
    return hr;
}

// 0x7FF71993C24 CDxSharedHandleManager::GetCompositionTimingInfo
// The flip chain's own timing row, read through a reader asked for once, with the ring's counters in the three extended fields, the free
// buffers, and the client's frames still in flight added to cRefreshNextPresented: at the source rate when the present parameters use
// one, else the sum of their durations. The arithmetic is single precision on unsigned 32-bit products, as the original's; a zero
// denominator gives the conversion's indefinite value, whose low half is 0.
//
// The sum takes the frames in flight from the newest, one per token the flip chain has not taken, and the original does not check that
// there are that many (dwmredir.md section 11, item 2).
HRESULT CDxSharedHandleManager::GetCompositionTimingInfo(MIL_CHANNEL__ *pChannel, _DWM_TIMING_INFO_EX *pInfo, const DWM_PRESENT_PARAMETERS *pParameters)
{
    HRESULT hr;
    if (!m_pTimingReader)
    {
        hr = DuceHelper::WindowRedirection_FlipChain_GetCompositionTimingInfo(pChannel, m_hFlipChain,
                                                                              reinterpret_cast<CMrowReader<_DWM_TIMING_INFO_EX> **>(&m_pTimingReader));
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(5, c_rgTimingExpected, ARRAYSIZE(c_rgTimingExpected), hr, 0x28E);
            return hr;
        }
    }
    hr = GetUpdatedFlipChainData();
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, c_rgTimingExpected, ARRAYSIZE(c_rgTimingExpected), hr, 0x292);
        return hr;
    }
    const _DWM_TIMING_INFO_EX *pRow = nullptr;
    hr = m_pTimingReader->GetReadPointer(0, &pRow);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, c_rgTimingExpected, ARRAYSIZE(c_rgTimingExpected), hr, 0x294);
        return hr;
    }

    const UINT uLast = static_cast<UINT>(m_dwmData.tokenLast);
    const UINT uTaken = m_flipChainData.m_tokenPending.LowPart;
    const UINT cInFlight = uLast > uTaken ? uLast - uTaken : 0;

    memcpy(pInfo, pRow, sizeof(_DWM_TIMING_INFO_EX));
    pInfo->uUpdateCount = m_dwmData.token;
    pInfo->uLastToken = m_dwmData.tokenLast;
    pInfo->uCompleteToken = m_flipChainData.m_tokenComplete.QuadPart;
    pInfo->info.cBuffersEmpty = GetAvailableEmptyBuffers(false);

    UINT cRefreshes = cInFlight;
    if (cInFlight && pParameters)
    {
        if (pParameters->fUseSourceRate)
        {
            const UINT uNumerator = pRow->info.rateRefresh.uiNumerator * pParameters->rateSource.uiDenominator * cInFlight;
            const UINT uDenominator = pRow->info.rateRefresh.uiDenominator * pParameters->rateSource.uiNumerator;
            const float f = static_cast<float>(static_cast<INT64>(uNumerator)) / static_cast<float>(static_cast<INT64>(uDenominator));
            cRefreshes = static_cast<UINT>(_mm_cvttss_si64(_mm_set_ss(f)));
        }
        else
        {
            // BUG FIX (dwmredir.md section 11, item 2): the original indexes count - i - 1 as an unsigned number for every token in flight,
            // so with fewer frames recorded than tokens (a client whose tokens skip, a ring of one buffer, a failed Add) it reads about
            // 64 GB past the array and dwm.exe takes an access violation. Only the frames that are there are summed.
            cRefreshes = 0;
            const FrameInFlight *pFrames = m_rgFramesInFlight.GetDataBuffer();
            const UINT cFrames = m_rgFramesInFlight.m_cCount;
            for (UINT i = 0; i < cInFlight && i < cFrames; ++i)
                cRefreshes += pFrames[cFrames - i - 1].cRefreshes;
        }
    }
    pInfo->info.cRefreshNextPresented += cRefreshes;
    m_pTimingReader->ReleaseReadPointer(pRow);

    if (EtwEnabled(RedirGetCompositionTimingInfo_Info))
        Template_xn(Microsoft_Windows_Dwm_RedirHandle, &RedirGetCompositionTimingInfo_Info, m_flipChainData.m_tokenId, sizeof(_DWM_TIMING_INFO_EX), pInfo);
    return hr;
}

// 0x7FF71993E60 CDxSharedHandleManager::ModifyFrameDuration
// The newest frame in flight, if any: its duration set, or moved by the value.
void CDxSharedHandleManager::ModifyFrameDuration(int fRelative, int cRefreshes)
{
    const UINT cFrames = m_rgFramesInFlight.m_cCount;
    if (!cFrames)
        return;
    FrameInFlight &frame = m_rgFramesInFlight.GetDataBuffer()[cFrames - 1];
    if (fRelative)
        frame.cRefreshes += cRefreshes;
    else
        frame.cRefreshes = cRefreshes;
    if (EtwEnabled(RedirModifyFrameDuration_Info))
        Template_qqqqq(Microsoft_Windows_Dwm_RedirHandle, &RedirModifyFrameDuration_Info, frame.token.HighPart, frame.token.LowPart, fRelative, cRefreshes,
                       frame.cRefreshes);
}
