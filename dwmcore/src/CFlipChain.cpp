// docs/CFlipChain.md.

#include "CFlipChain.h"
#include "CBitmapOfDeviceBitmaps.h"
#include "CComposition.h"
#include "CDisplaySet.h"
#include "CRateInfo.h"
#include "FRAME_TIME_INFO.h"
#include "IMILRenderTarget.h"
#include "CMetaRenderTarget.h"
#include "PixelFormat.h"
#include "EtwEvents.h"

ULONG CFlipChain::s_ulTokenIdCounter = 0;   // 0x7FF4E1890D4

static const HRESULT s_rgIgnoredShared[] = {(HRESULT)0x88982F0C, (HRESULT)0x88980006, (HRESULT)0x8898009A,
                                            (HRESULT)0x8898009E};   // 0x7FF4E182C58

static const int c_cMaxBuffers = 8;

// 0x7FF4E115570 CFlipChain::CFlipChain
CFlipChain::CFlipChain(CComposition *pComposition)
    : CMilSlaveBitmap(pComposition), CDeviceDependentResource(pComposition)
{
    CFlipChain::Initialize();
    m_tokenId = s_ulTokenIdCounter++;
}

// 0x7FF4E1147DC CFlipChain::~CFlipChain
CFlipChain::~CFlipChain()
{
    CFlipChain::ReleaseDeviceResources();
    Reset();
    delete m_pClientRow;
    delete m_pSharedWriter;
    delete m_pTimingWriter;
}

// 0x7FF4E115620 CFlipChain::Initialize
HRESULT CFlipChain::Initialize()
{
    if (!m_fInitialized)
    {
        m_iPrevious = -1;
        m_iDisplay = 0;
        m_iNextWrite = 0;
        memset(&m_timing, 0, sizeof(m_timing));
        m_pFrameTime = nullptr;
        m_cPixelsReceived = 0;
        m_cPixelsDrawn = 0;
        m_timing.info.cbSize = sizeof(m_timing);
        m_fInitialized = true;
    }
    return S_OK;
}

// 0x7FF4E112958 CFlipChain::IsOfType
bool CFlipChain::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_FLIPCHAIN || type == TYPE_BITMAPSOURCE || type == TYPE_IMAGESOURCE;
}

// 0x7FF4E151100 CFlipChain::Draw
HRESULT CFlipChain::Draw(CDrawingContext *pContext, MilBitmapWrapMode::Enum wrapMode)
{
    UpdateTimingInfo();
    return CMilSlaveBitmap::Draw(pContext, wrapMode);
}

// 0x7FF4E113250 CFlipChain::GetBounds
HRESULT CFlipChain::GetBounds(CContentBounder *pBounder, CMilRectF *prcBounds)
{
    UNREFERENCED_PARAMETER(pBounder);
    float rLeft = (float)m_margins.cxLeftWidth;
    prcBounds->left = rLeft;
    prcBounds->top = (float)m_margins.cyTopHeight;
    float rRight = (float)(int)(m_width - m_margins.cxRightWidth);
    prcBounds->right = rLeft > rRight ? rLeft : rRight;
    float rTop = prcBounds->top;
    float rBottom = (float)(int)(m_height - m_margins.cyBottomHeight);
    prcBounds->bottom = rTop > rBottom ? rTop : rBottom;
    return S_OK;
}

// 0x7FF4E1132BC CFlipChain::GetBitmapSource
HRESULT CFlipChain::GetBitmapSource(IMILBitmapSource **ppSource)
{
    UpdateTimingInfo();
    IMILBitmapSource *pBitmap = m_pBitmap;
    if (pBitmap)
        pBitmap->AddRef();
    *ppSource = pBitmap;
    return S_OK;
}

// 0x7FF4E112B80 CFlipChain::ReadSharedDataFromDwm
void CFlipChain::ReadSharedDataFromDwm()
{
    if (m_pClientRow)
    {
        const FLIPCHAIN_CLIENT_DATA *pData = nullptr;
        HRESULT hr = m_pClientRow->GetReadPointer(1, &pData);
        if (FAILED(hr))
            DoStackCapture(hr, 1901);
        if (pData->token)
        {
            m_iClientRead = pData->value08;
            m_iNextWrite = pData->value0C;
            m_tokenClient.QuadPart = pData->token;
        }
        hr = m_pClientRow->ReleaseReadPointer(pData);
        if (FAILED(hr))
            DoStackCapture(hr, 1911);
    }
}

// 0x7FF4E112C00 CFlipChain::WriteCompositionTimingInfo
void CFlipChain::WriteCompositionTimingInfo()
{
    if (!m_pTimingWriter)
        return;
    m_pFrameTime = m_pComposition->m_pFrame;
    if (!m_pFrameTime)
        return;

    memset(&m_timing, 0, sizeof(m_timing));
    memcpy(&m_timing, m_pFrameTime->m_pTimingInfo, sizeof(m_timing));
    DWM_TIMING_INFO &info = m_timing.info;

    ULARGE_INTEGER counter;
    counter.LowPart = m_tokenDisplayed.LowPart;
    counter.HighPart = m_cResets;
    info.cFrameDisplayed = counter.QuadPart;
    info.qpcFrameDisplayed = m_qpcDisplayed;
    UINT cBuffers = m_buffers.GetCount();
    if (cBuffers > m_iDisplay)
        info.cRefreshFrameDisplayed = BufferAt(m_iDisplay).cRefreshDisplay;
    counter.LowPart = m_tokenComplete.LowPart;
    info.cFrameComplete = counter.QuadPart;
    info.qpcFrameComplete = m_qpcComplete;
    counter.LowPart = m_tokenPending.LowPart;
    info.cFramePending = counter.QuadPart;
    info.qpcFramePending = m_qpcPending;
    info.cFramesDisplayed = m_cFramesDisplayed;
    info.cFramesComplete = m_cFramesComplete;
    info.cFramesPending = m_cPending;
    info.cFramesAvailable = GetAvailableCompleteBuffers();
    info.cFramesDropped = m_cFramesDropped;
    info.cFramesMissed = m_cFramesMissed;
    if (cBuffers > m_iDisplay)
        info.cRefreshNextDisplayed = BufferAt(m_iDisplay).cRefreshDisplay + BufferAt(m_iDisplay).cRefreshesDuration;
    if (cBuffers > m_iPending)
        info.cRefreshNextPresented = BufferAt(m_iPending).cRefreshSource + BufferAt(m_iPending).cRefreshesDuration;
    UINT64 cNext = info.cRefreshNextDisplayed;
    UINT64 cFrame = info.cRefreshFrame;
    info.cRefreshStarted = m_cRefreshFirst;
    if (cNext < cFrame)
        cFrame = cNext;
    info.cRefreshesPresented = info.cRefreshNextPresented - m_cRefreshStart;
    info.cRefreshesDisplayed = cFrame - m_cRefreshFirst;
    info.cPixelsReceived = m_cPixelsReceived;
    info.cPixelsDrawn = m_cPixelsDrawn;
    if (cBuffers <= 1)
        info.cBuffersEmpty = cBuffers;
    else
        info.cBuffersEmpty = (cBuffers + m_iRetire - m_iNextWrite) % cBuffers;
    m_pTimingWriter->UpdateData(&m_timing);
}

// 0x7FF4E112CB4 CFlipChain::WriteSharedDataToDwm
HRESULT CFlipChain::WriteSharedDataToDwm()
{
    HRESULT hr = S_OK;
    if (m_pSharedWriter)
    {
        ULARGE_INTEGER zero = {};
        SharedBufferDataFlipChain data(m_tokenId, m_buffers.GetCount(), m_iDisplay, m_iRetire, m_cPending, m_tokenPending,
                                       zero, 0, m_pComposition->m_qpcFrameStart, this, (m_sharedFlags & 1) != 0,
                                       (m_sharedFlags & 2) != 0, m_luidFailed, m_hMonitorFailed);
        if (m_buffers.GetCount() > 1)
        {
            data.m_tokenComplete = BufferAt(m_iDisplay).token;
            data.m_qpcComplete = BufferAt(m_iDisplay).qpcComplete;
        }
        else
        {
            data.m_tokenComplete.HighPart = m_tokenId;
            data.m_tokenComplete.LowPart = m_tokenComplete.LowPart;
            data.m_qpcComplete = m_qpcComplete;
        }
        data.m_cEntries = m_surfaces.GetCount();
        data.m_pEntries = m_surfaces.GetDataBuffer();
        hr = m_pSharedWriter->UpdateData(&data);
        if (FAILED(hr))
            DoStackCapture(hr, 1876);
        data.m_pEntries = nullptr;
    }
    return hr;
}

// 0x7FF4E1130C0 CFlipChain::ProcessUpdateMargins
HRESULT CFlipChain::ProcessUpdateMargins(CMilSlaveHandleTable *pTable, const MILCMD_FLIPCHAIN_UPDATEMARGINS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_margins = pCmd->margins;
    return S_OK;
}

// 0x7FF4E113188 CFlipChain::DisplayBufferReady
bool CFlipChain::DisplayBufferReady()
{
    if (m_buffers.GetCount())
    {
        UINT state = BufferAt(m_iDisplay).state;
        if (state == BufferComplete || state == BufferDisplayPending)
            return true;
    }
    return false;
}

// 0x7FF4E1132FC CFlipChain::UpdateTimingInfo
// Called when the frame draws the flip chain.
void CFlipChain::UpdateTimingInfo()
{
    m_pFrameTime = m_pComposition->m_pFrame;
    if (!m_pFrameTime || m_buffers.GetCount() <= m_iDisplay)
        return;

    ReadSharedDataFromDwm();
    UINT cBuffers = m_buffers.GetCount();
    if (cBuffers == 1)
    {
        UINT64 cRefreshFrame = m_pFrameTime->m_pFrame->m_cRefreshFrame;
        if (m_cRefreshCurrent != cRefreshFrame)
        {
            Buffer &buffer = BufferAt(m_iDisplay);
            buffer.cRefreshDisplay = cRefreshFrame;
            buffer.qpcDisplay = m_pFrameTime->m_pFrame->m_qpcFrameTime;
            m_tokenDisplayed = buffer.token;
            m_qpcDisplayed = buffer.qpcDisplay;
            if ((UINT64)m_tokenDisplayed.LowPart != m_cFramesComplete)
            {
                m_cPixelsDrawn += (UINT)(m_width * m_height);
                IncrementFramesDisplayed();
            }
            if (m_cFramesComplete < m_cFramesDisplayed)
                m_cFramesMissed = 0;
            else
                m_cFramesMissed = m_cFramesComplete - m_cFramesDisplayed;
            goto Done;
        }
    }
    if (cBuffers)
        UpdateBufferState(m_iDisplay, BufferDisplayed, BufferAt(m_iDisplay).token);

Done:
    m_pFrameTime = nullptr;
    WriteSharedDataToDwm();
    WriteCompositionTimingInfo();
}

// 0x7FF4E113430 CFlipChain::IncrementFramesDisplayed
void CFlipChain::IncrementFramesDisplayed()
{
    if (++m_cFramesDisplayed == 1)
        m_cRefreshFirst = m_pFrameTime->m_pTimingInfo->info.cRefreshFrame;
}

// 0x7FF4E1134F0 CFlipChain::GetAvailableCompleteBuffers
UINT CFlipChain::GetAvailableCompleteBuffers()
{
    UINT cBuffers = m_buffers.GetCount();
    if (cBuffers > 1)
        return (cBuffers + m_iComplete - m_iDisplay) % cBuffers;
    return cBuffers;
}

// 0x7FF4E114000 CFlipChain::GetUnconfirmedBuffers
UINT CFlipChain::GetUnconfirmedBuffers()
{
    UINT cBuffers = m_buffers.GetCount();
    if (cBuffers > 1)
        return (cBuffers + m_iDisplay - m_iRetire) % cBuffers + 1;
    return 0;
}

// 0x7FF4E113600 CFlipChain::ProcessPresentHistoryToken
void CFlipChain::ProcessPresentHistoryToken(ULARGE_INTEGER token, void *hSurface, const CMilRectF *prc)
{
    ReadSharedDataFromDwm();
    bool fBuffers = m_buffers.GetCount() != 0;
    m_pFrameTime = m_pComposition->m_pFrame;
    if (fBuffers)
        MarkBufferComplete(token, hSurface, prc, m_pFrameTime ? BufferComplete : BufferCompleteNoFrame);
    m_pFrameTime = nullptr;
    WriteSharedDataToDwm();
    WriteCompositionTimingInfo();
}

// 0x7FF4E113694 CFlipChain::MarkBufferComplete
void CFlipChain::MarkBufferComplete(ULARGE_INTEGER token, void *hSurface, const CMilRectF *prc, BufferState state)
{
    UINT cBuffers = m_buffers.GetCount();
    if (!cBuffers || !m_cPending)
        return;

    if (cBuffers <= 1)
    {
        m_buffers[0].pBitmap->AddUpdateRect(hSurface, *prc);
        if (token.LowPart <= m_tokenComplete.LowPart)
        {
            m_cPending--;
            m_cFramesComplete++;
            return;
        }
        UpdateBufferState(0, state, token);
        return;
    }

    UINT index = (cBuffers + m_iComplete + 1) % cBuffers;
    UINT i = 0;
    do
    {
        if (BufferAt(index).token.LowPart == token.LowPart)
            break;
        i++;
        index = (cBuffers + index + 1) % cBuffers;
    } while (i < m_cPending);

    if (BufferAt(index).token.QuadPart == token.QuadPart)
    {
        // The earlier pending buffers complete with it.
        UINT iPrevious = (cBuffers + index - 1) % cBuffers;
        while (BufferAt(iPrevious).state == BufferPending)
        {
            UpdateBufferState(iPrevious, state, BufferAt(iPrevious).token);
            iPrevious = (m_buffers.GetCount() + iPrevious - 1) % m_buffers.GetCount();
        }
        BufferAt(index).pBitmap->AddUpdateRect(hSurface, *prc);
        UpdateBufferState(index, state, BufferAt(index).token);
    }
}

// 0x7FF4E113738 CFlipChain::UpdateBufferState
void CFlipChain::UpdateBufferState(UINT index, BufferState state, ULARGE_INTEGER token)
{
    CFrameInfo *pFrame = nullptr;
    switch (state)
    {
    case BufferFree:
    {
        CBitmapOfDeviceBitmaps *pBitmap = BufferAt(index).pBitmap;
        memset(&BufferAt(index), 0, sizeof(Buffer));
        BufferAt(index).pBitmap = pBitmap;
        BufferAt(index).state = BufferFree;
        break;
    }

    case BufferPending:
    {
        Buffer &buffer = BufferAt(index);
        buffer.qpcPending = m_pComposition->m_qpcFrameStart;
        pFrame = m_pFrameTime->m_pFrame;
        m_tokenPending = token;
        m_cPending++;
        m_qpcPending = pFrame->m_qpcStart;
        buffer.cRefreshAtPending = pFrame->m_cRefresh;
        m_iPending = index;
        buffer.state = BufferPending;
        break;
    }

    case BufferComplete:
    {
        Buffer &buffer = BufferAt(index);
        buffer.qpcComplete = m_pComposition->m_qpcFrameStart;
        m_tokenComplete.HighPart = m_cResets;
        m_tokenComplete.LowPart = m_buffers.GetCount() == 1 ? token.LowPart : buffer.token.LowPart;
        pFrame = m_pFrameTime->m_pFrame;
        m_cPending--;
        m_cFramesComplete++;
        m_qpcComplete = pFrame->m_qpcStart;
        buffer.cRefreshAtComplete = pFrame->m_cRefresh;
        m_iComplete = index;
        m_cPixelsReceived += m_width * m_height;
        buffer.state = BufferComplete;
        break;
    }

    case BufferDisplayPending:
    {
        Buffer &buffer = BufferAt(index);
        pFrame = m_pFrameTime->m_pFrame;
        buffer.qpcDisplay = pFrame->m_qpcFrameTime;
        m_tokenDisplayed.HighPart = m_cResets;
        m_tokenDisplayed.LowPart = m_buffers.GetCount() == 1 ? token.LowPart : buffer.token.LowPart;
        IncrementFramesDisplayed();
        if (m_pBitmap)
        {
            m_pBitmap->Release();
            m_pBitmap = nullptr;
        }
        buffer.pBitmap->AddRef();
        m_pBitmap = static_cast<IMILBitmap *>(buffer.pBitmap);
        buffer.cRefreshDisplay = pFrame->m_cRefreshFrame;
        buffer.cRefreshesLate = 0;
        NotifyOnChanged(NotificationEventArgs::None);
        pFrame = m_pFrameTime->m_pFrame;
        m_cRefreshCurrent = pFrame->m_cRefreshFrame;
        m_cRefreshLast = pFrame->m_cRefresh;
        m_utcVBlankLast = pFrame->m_utcVBlank;
        m_qpcVBlankLast = pFrame->m_qpcVBlank;
        m_qwF8 = m_qw100;
        m_qw100 = pFrame->m_utcFrameTime;
        m_cFramePrevious = m_cFrameCurrent;
        m_iDisplay = index;
        m_cFrameCurrent = BufferAt(index).token.LowPart;
        BufferAt(index).state = BufferDisplayPending;
        break;
    }

    case BufferDisplayed:
    {
        Buffer &buffer = BufferAt(index);
        pFrame = m_pFrameTime->m_pFrame;
        m_qpcDisplayed = pFrame->m_qpcFrameTime;
        buffer.cRefreshFrame = pFrame->m_cRefreshFrame;
        buffer.dxRefreshTarget = m_pFrameTime->m_pRateInfo->m_refreshesPerFrame + pFrame->m_dxRefreshCounts[0];
        buffer.cRefreshConfirmed = 0;
        buffer.dxRefreshConfirmed = 0;
        buffer.fConfirmed = false;
        m_cPixelsDrawn += m_width * m_height;
        buffer.state = BufferDisplayed;
        m_iPrevious = (int)index;
        break;
    }

    case BufferSkipped:
        BufferAt(index).fGlitch = true;
        BufferAt(index).state = BufferSkipped;
        break;

    case BufferLeavingDisplay:
    {
        Buffer &buffer = BufferAt(index);
        pFrame = m_pFrameTime->m_pFrame;
        if (buffer.state == BufferDisplayed)
        {
            buffer.cRefreshesLate = pFrame->m_cRefreshFrame - buffer.cRefreshDisplay;
            buffer.qpcLate = pFrame->m_qpcFrameTime - buffer.qpcDisplay;
        }
        else if (buffer.state == BufferDisplayPending)
        {
            buffer.fConfirmed = true;
        }
        buffer.state = BufferLeavingDisplay;
        break;
    }

    case BufferRetired:
    {
        Buffer &buffer = BufferAt(index);
        buffer.fGlitch |= buffer.dxRefreshConfirmed > buffer.dxRefreshTarget;
        if (buffer.fGlitch)
        {
            m_cFramesDropped++;
            UINT64 cZero = 0;
            UINT64 cOne = 1;
            TraceGlitch(cZero, cOne);
        }
        m_iRetire = (m_buffers.GetCount() + index + 1) % m_buffers.GetCount();
        buffer.state = BufferRetired;
        break;
    }

    case BufferCompleteNoFrame:
    {
        Buffer &buffer = BufferAt(index);
        QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER *>(&buffer.qpcComplete));
        m_tokenComplete.HighPart = m_cResets;
        m_tokenComplete.LowPart = m_buffers.GetCount() == 1 ? token.LowPart : buffer.token.LowPart;
        QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER *>(&m_qpcComplete));
        m_cPending--;
        m_cFramesComplete++;
        QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER *>(&buffer.cRefreshAtComplete));
        m_iComplete = index;
        buffer.state = BufferComplete;
        break;
    }
    }
    TraceBuffer(index, false);
}

// 0x7FF4E113BB0 CFlipChain::UpdatePending
void CFlipChain::UpdatePending(ULARGE_INTEGER token, int duration)
{
    ReadSharedDataFromDwm();
    m_pFrameTime = m_pComposition->m_pFrame;
    MarkBufferPending(token, duration);
    m_pFrameTime = nullptr;
    WriteSharedDataToDwm();
    WriteCompositionTimingInfo();
}

// 0x7FF4E113C1C CFlipChain::MarkBufferPending
void CFlipChain::MarkBufferPending(ULARGE_INTEGER token, int duration)
{
    UINT cBuffers = m_buffers.GetCount();
    if (cBuffers)
    {
        UINT index = (cBuffers + m_iPending + 1) % cBuffers;
        if (cBuffers > 1)
        {
            if (m_fUseSourceRate)
                ComputeSourceFrameTimesBasedOnRates(token, index);
            else
                ComputeSourceFrameTimesBasedOnDurations(token, index, duration);
        }
        UpdateBufferState(index, BufferPending, token);
    }
}

// 0x7FF4E113E9C CFlipChain::TraceBuffer
void CFlipChain::TraceBuffer(UINT index, bool fDuration)
{
    UINT64 cRefreshFrame = m_pFrameTime ? m_pFrameTime->m_pFrame->m_cRefreshFrame : 0;
    const Buffer &buffer = m_buffers[index];
    UINT64 hSurface = m_surfaces.GetCount() ? reinterpret_cast<UINT64>(m_surfaces[0].rgHandles[index]) : 0;
    UINT cComplete = GetAvailableCompleteBuffers();
    UINT cUnconfirmed = GetUnconfirmedBuffers();
    const EVENT_DESCRIPTOR &descriptor = fDuration ? EVTDESC_ETWGUID_FLIPCHAIN_DURATION : EVTDESC_ETWGUID_FLIPCHAIN_BUFFER;
    if (EtwEnabled(descriptor))
    {
        Template_xxxqqxqqqqqqqxxxxqqxxxx(Microsoft_Windows_Dwm_CoreHandle, &descriptor, m_tokenId, cRefreshFrame, buffer.token.LowPart, index, buffer.state, hSurface,
                                         cUnconfirmed, m_cPending, cComplete, m_iPending, m_iComplete, m_iDisplay, m_iRetire, buffer.cRefreshAtPending,
                                         buffer.cRefreshAtComplete, buffer.cRefreshFrame, buffer.cRefreshConfirmed, buffer.dxRefreshTarget, buffer.dxRefreshConfirmed,
                                         buffer.cRefreshSource, static_cast<__int64>(buffer.cRefreshesDuration), buffer.cRefreshDisplay, buffer.cRefreshesLate);
    }
}

// 0x7FF4E151020 CFlipChain::TraceGlitch
void CFlipChain::TraceGlitch(const UINT64 &a, const UINT64 &b)
{
    UINT64 cRefreshFrame = m_pFrameTime ? m_pFrameTime->m_pFrame->m_cRefreshFrame : 0;
    ETW_EVENT(Template_xxxxxxxx, EVTDESC_ETWGUID_FLIPCHAIN_GLITCH, m_tokenId, cRefreshFrame, a, b, m_cFramesMissed, m_cFramesDropped, m_cFramesComplete,
              m_cFramesDisplayed);
}

// 0x7FF4E114100 CFlipChain::ResetBuffers
HRESULT CFlipChain::ResetBuffers()
{
    HRESULT hr = S_OK;
    if (m_buffers.GetCount() > 1)
    {
        hr = m_pComposition->UnregisterAnimateResource(this);
        if (FAILED(hr))
            DoStackCapture(hr, 152);
    }
    for (UINT i = 0; i < m_buffers.GetCount(); i++)
    {
        if (BufferAt(i).pBitmap)
        {
            BufferAt(i).pBitmap->Release();
            BufferAt(i).pBitmap = nullptr;
        }
    }
    m_buffers.Reset();
    for (UINT i = 0; i < m_surfaces.GetCount(); i++)
    {
        m_surfaces[i].format = DXGI_FORMAT_UNKNOWN;
        memset(m_surfaces[i].rgHandles, 0, sizeof(m_surfaces[i].rgHandles));
    }
    if (m_pBitmap)
    {
        m_pBitmap->Release();
        m_pBitmap = nullptr;
    }
    return hr;
}

// 0x7FF4E1141F0 CFlipChain::ReleaseDeviceResources
void CFlipChain::ReleaseDeviceResources()
{
    ReadSharedDataFromDwm();
    for (UINT i = 0; i < m_surfaces.GetCount(); i++)
    {
        m_surfaces[i].format = DXGI_FORMAT_UNKNOWN;
        memset(m_surfaces[i].rgHandles, 0, sizeof(m_surfaces[i].rgHandles));
    }
    CDeviceDependentResource::ReleaseDeviceResources();
    WriteSharedDataToDwm();
    WriteCompositionTimingInfo();
}

// 0x7FF4E114294 CFlipChain::Reset
void CFlipChain::Reset()
{
    ResetBuffers();
    m_iPrevious = -1;
    m_iDisplay = 0;
    m_iNextWrite = 0;
    m_iClientRead = 0;
    m_iPending = 0;
    m_iComplete = 0;
    m_iRetire = 0;
    m_buffers.Reset();
    m_qwF8 = 0;
    m_qw100 = 0;
    m_cFramesMissed = 0;
    m_cFramesDropped = 0;
    m_cResets = 0;
    ResetSourceFrameCounters();
    m_surfaces.Reset();
    memset(&m_timing, 0, sizeof(m_timing));
    m_sharedFlags &= 0xFC;
    m_timing.info.cbSize = sizeof(m_timing);
    Dispose();
}

// 0x7FF4E114360 CFlipChain::ResetSourceFrameCounters
void CFlipChain::ResetSourceFrameCounters()
{
    if (m_tokenPending.LowPart == 0xFFFFFFFF)
        m_cResets++;
    InitializeSerialNumberCounters(0);
    m_cPending = 0;
    m_cFramesComplete = 0;
    m_cFramesDisplayed = 0;
    m_qpcPending = 0;
    m_qpcComplete = 0;
    m_qpcDisplayed = 0;
}

// 0x7FF4E1143AC CFlipChain::InitializeSerialNumberCounters
void CFlipChain::InitializeSerialNumberCounters(UINT value)
{
    ULARGE_INTEGER token;
    token.LowPart = value;
    token.HighPart = m_tokenId;
    m_tokenClient = token;
    m_tokenClient.LowPart++;
    m_tokenPending = token;
    m_tokenComplete = token;
    m_tokenDisplayed = token;
    m_tokenReset = m_tokenClient;
    UINT64 low = m_tokenDisplayed.LowPart;
    m_cFrameCurrent = low;
    m_cFrameDisplayedLast = low;
    m_cFramePrevious = low;
}

// 0x7FF4E114890 CFlipChain::CacheSharedHandle
HRESULT CFlipChain::CacheSharedHandle(LUID luidAdapter, HMONITOR hMonitor, bool fMonitor, UINT uBuffer)
{
    HRESULT hr;
    IRenderTargetInternal *pTarget = nullptr;
    IMILRenderTargetHWND *pHwndTarget = nullptr;
    void *hShared = nullptr;
    UINT uIndex = 0;

    hr = SurfaceIndexFromDisplayIds(luidAdapter, hMonitor, fMonitor, &uIndex);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredShared, 4, hr, 1947);
        goto Cleanup;
    }

    if (!m_buffers.GetCount())
    {
        CBitmapOfDeviceBitmaps *pBitmap;
        hr = CreateBitmap(&pBitmap);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(4, s_rgIgnoredShared, 4, hr, 1953);
            goto Cleanup;
        }
        hr = AddBuffer(&pBitmap);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(4, s_rgIgnoredShared, 4, hr, 1956);
            goto Cleanup;
        }
    }

    hShared = m_surfaces[uIndex].rgHandles[uBuffer];
    if (hShared)
        goto Cleanup;

    hr = GetRenderInterface(true, &pTarget);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredShared, 4, hr, 1963);
        goto Cleanup;
    }
    hr = pTarget->QueryInterface(IID_IMILRenderTargetHWND, reinterpret_cast<void **>(&pHwndTarget));
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(4, s_rgIgnoredShared, 4, hr, 1966);
        goto Cleanup;
    }

    {
        MilRectU rc = {0, 0, m_width, m_height};
        DXGI_FORMAT format = m_format;
        IMILBitmap *pBitmap = BufferAt(uBuffer).pBitmap;
        hr = pHwndTarget->GetBitmapSharedHandle(pBitmap, luidAdapter, uIndex, fMonitor ? hMonitor : nullptr,
                                                fMonitor ? &m_hMonitorFailed : nullptr, rc, true, &format, &hShared);
        if (SUCCEEDED(hr))
        {
            m_surfaces[uIndex].format = format;
            m_surfaces[uIndex].rgHandles[uBuffer] = hShared;
        }
        else
        {
            MilInstrumentationCheckHR(4, s_rgIgnoredShared, 4, hr, 1998);
        }
    }

Cleanup:
    if (hr == (HRESULT)0x8898009A)
        m_sharedFlags |= 1;
    if (fMonitor && hMonitor == m_hMonitorFailed && hr == E_INVALIDARG)
        m_sharedFlags |= 2;
    if (pHwndTarget)
        pHwndTarget->Release();
    if (pTarget)
        pTarget->Release();
    return hr;
}

// 0x7FF4E114ABC CFlipChain::SurfaceIndexFromDisplayIds
HRESULT CFlipChain::SurfaceIndexFromDisplayIds(LUID luidAdapter, HMONITOR hMonitor, bool fMonitor, UINT *puIndex)
{
    HRESULT hr = S_OK;
    UINT cEntries = m_surfaces.GetCount();
    UINT i;
    for (i = 0; i < cEntries; i++)
    {
        const SharedBufferDataFlipChain::SharedSurfaceEntry &entry = m_surfaces[i];
        if (entry.luidAdapter.LowPart == luidAdapter.LowPart && entry.luidAdapter.HighPart == luidAdapter.HighPart &&
            entry.hMonitor == hMonitor && entry.fMonitorSpecific == fMonitor)
        {
            *puIndex = i;
            break;
        }
    }
    if (i == cEntries)
    {
        hr = CreateSurfaceIndexForDisplayIds(luidAdapter, hMonitor, fMonitor, puIndex);
        if (FAILED(hr))
            DoStackCapture(hr, 2300);
    }
    return hr;
}

// 0x7FF4E114C98 CFlipChain::ProcessCreate
HRESULT CFlipChain::ProcessCreate(CMilSlaveHandleTable *pTable, const MILCMD_FLIPCHAIN_CREATE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    Reset();
    m_width = pCmd->width;
    m_height = pCmd->height;
    m_format = pCmd->format;
    m_fPremultiplied = HasAlphaChannel(pCmd->format);
    switch (pCmd->format)
    {
    case DXGI_FORMAT_R32G32B32A32_FLOAT:
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        m_colorSpace = static_cast<ColorSpace>(2);
        break;
    case DXGI_FORMAT_R16G16B16A16_UNORM:
    case DXGI_FORMAT_R10G10B10A2_UNORM:
    case DXGI_FORMAT_R8G8B8A8_UNORM:
    case DXGI_FORMAT_R8_UNORM:
    case DXGI_FORMAT_B8G8R8A8_UNORM:
    case DXGI_FORMAT_B8G8R8X8_UNORM:
        m_colorSpace = static_cast<ColorSpace>(1);
        break;
    default:
        return TraceHR((HRESULT)0x88982F48, 266);
    }
    return S_OK;
}

// 0x7FF4E114D28 CFlipChain::CreateBitmap
HRESULT CFlipChain::CreateBitmap(CBitmapOfDeviceBitmaps **ppBitmap)
{
    return TraceHR(CBitmapOfDeviceBitmaps::Create(m_width, m_height, m_format, m_fPremultiplied, m_colorSpace, ppBitmap),
                   966);
}

// 0x7FF4E114D68 CFlipChain::AddBuffer
// Takes over *ppBitmap.
HRESULT CFlipChain::AddBuffer(CBitmapOfDeviceBitmaps **ppBitmap)
{
    HRESULT hr;
    Buffer buffer = {};
    buffer.pBitmap = *ppBitmap;
    buffer.frameKey = 0;
    buffer.cRefreshesDuration = m_cRefreshesPerFrame;
    if (!m_buffers.GetCount())
    {
        if (m_pBitmap)
            m_pBitmap->Release();
        CBitmapOfDeviceBitmaps *pBitmap = *ppBitmap;
        m_pBitmap = pBitmap ? static_cast<IMILBitmap *>(pBitmap) : nullptr;
        if (pBitmap)
            pBitmap->AddRef();
    }
    hr = m_buffers.Add(buffer);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1361);
    }
    else
    {
        *ppBitmap = nullptr;
    }
    if (*ppBitmap)
    {
        (*ppBitmap)->Release();
        *ppBitmap = nullptr;
    }
    return hr;
}

// 0x7FF4E115220 CFlipChain::ProcessInitializeSharedDataObjects
HRESULT CFlipChain::ProcessInitializeSharedDataObjects(CMilSlaveHandleTable *pTable,
                                                       const MILCMD_FLIPCHAIN_INITIALIZESHAREDDATAOBJECTS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    CMrowReader<SharedBufferDataFlipChain> *pReader = nullptr;
    struct Counters
    {
        ULARGE_INTEGER token;
        UINT value08;
        UINT value0C;
        ULARGE_INTEGER tokenComplete;
    } *pCounters = static_cast<Counters *>(pCmd->pCounters);

    delete m_pSharedWriter;
    m_pSharedWriter = nullptr;
    hr = CLocalMrowWriter<SharedBufferDataFlipChain>::Create(nullptr, &m_pSharedWriter);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 857);
        goto Done;
    }

    ReadSharedDataFromDwm();
    delete m_pClientRow;
    m_pClientRow = nullptr;
    static_cast<CDeviceDependentResource *>(this)->ReleaseDeviceResources();
    m_pClientRow = static_cast<IFlipChainClientRow *>(pCmd->pReader);
    pCounters->token = m_tokenPending;
    pCounters->token.LowPart++;
    pCounters->tokenComplete = m_tokenComplete;
    pCounters->value08 = m_iClientRead;
    pCounters->value0C = m_iNextWrite;
    m_cPending = 0;
    *pCmd->ppSharedReader = nullptr;
    hr = m_pSharedWriter->GetReader(&pReader);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 885);
        goto Done;
    }
    *pCmd->ppSharedReader = pReader;
    CacheSharedHandlesForRect(pCmd->flags, &pCmd->rc);

Done:
    *pCmd->phr = hr;
    WriteSharedDataToDwm();
    WriteCompositionTimingInfo();
    return S_OK;
}

// 0x7FF4E115350 CFlipChain::CacheSharedHandlesForRect
void CFlipChain::CacheSharedHandlesForRect(UINT flags, const RECT *prc)
{
    IRenderTargetInternal *pTarget = nullptr;
    HRESULT hr = GetRenderInterface(true, &pTarget);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2193);
    }
    else
    {
        const CDisplaySet *pDisplaySet = pTarget->GetMetaRenderTarget()->m_pDisplaySet;
        UINT cDisplays = pDisplaySet->GetDisplayCount();
        m_surfaces.Reset();
        UINT cBuffers = m_buffers.GetCount();
        if (!cBuffers)
            cBuffers = 1;
        for (UINT i = 0; i < cDisplays; i++)
        {
            const CDisplay *pDisplay = pDisplaySet->Display(i);
            RECT rcDisplay = *reinterpret_cast<const RECT *>(&pDisplay->GetDisplayRect());
            RECT rcIntersection;
            if (IntersectRect(&rcIntersection, prc, &rcDisplay))
            {
                SharedBufferDataFlipChain::SharedSurfaceEntry entry = {};
                entry.luidAdapter = pDisplay->GetLuid();
                entry.hMonitor = (int)flags < 0 ? pDisplay->GetMonitor() : nullptr;
                entry.fMonitorSpecific = (flags & 8) != 0;
                hr = AddSharedSurfaceEntry(entry, nullptr);
                if (FAILED(hr))
                {
                    DoStackCapture(hr, 2239);
                    break;
                }
                for (UINT j = 0; j < cBuffers; j++)
                {
                    hr = CacheSharedHandle(entry.luidAdapter, entry.hMonitor, entry.fMonitorSpecific, j);
                    if (FAILED(hr))
                    {
                        DoStackCapture(hr, 2246);
                        goto Done;
                    }
                }
            }
        }
    }
Done:
    if (pTarget)
        pTarget->Release();
}

// 0x7FF4E1154D0 CFlipChain::AddSharedSurfaceEntry
HRESULT CFlipChain::AddSharedSurfaceEntry(const SharedBufferDataFlipChain::SharedSurfaceEntry &entry, UINT *puIndex)
{
    if (puIndex)
        *puIndex = m_surfaces.GetCount();
    return m_surfaces.Add(entry);
}

// 0x7FF4E116B9C CFlipChain::ProcessRequestSharedHandle
HRESULT CFlipChain::ProcessRequestSharedHandle(CMilSlaveHandleTable *pTable,
                                               const MILCMD_FLIPCHAIN_REQUESTSHAREDHANDLE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    ReadSharedDataFromDwm();
    HRESULT hr = CacheSharedHandle(pCmd->luidAdapter, pCmd->hMonitor, (pCmd->flags & 8) != 0, m_iNextWrite);
    if (FAILED(hr))
        DoStackCapture(hr, 315);
    WriteSharedDataToDwm();
    WriteCompositionTimingInfo();
    return S_OK;
}

// 0x7FF4E14FCC4 CFlipChain::CreateBuffers
HRESULT CFlipChain::CreateBuffers(UINT cBuffers)
{
    HRESULT hr = ResetBuffers();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 370);
    }
    else
    {
        UINT cCreate = cBuffers < c_cMaxBuffers ? cBuffers : c_cMaxBuffers;
        for (UINT i = 0; i < cCreate; i++)
        {
            CBitmapOfDeviceBitmaps *pBitmap = nullptr;
            hr = CreateBitmap(&pBitmap);
            if (FAILED(hr))
                DoStackCapture(hr, 380);
            if (pBitmap)
            {
                if (!i)
                    Initialize();
                hr = AddBuffer(&pBitmap);
                if (FAILED(hr))
                    DoStackCapture(hr, 394);
            }
            if (FAILED(hr))
                break;
        }
        delete m_pClientRow;
        m_pClientRow = nullptr;
        delete m_pSharedWriter;
        m_pSharedWriter = nullptr;
    }
    if (FAILED(hr) && m_buffers.GetCount())
        return S_OK;
    return hr;
}

// The refreshes each source frame lasts, rounded down.
// BUG FIX: here and in every other use of the source rate, the original multiplies in 32 bits. A client's rate can then
// make the denominator 0, and the division ends the DWM (a source denominator of 0x40000000 at 60 Hz does).
void CFlipChain::UpdateRefreshesPerFrame()
{
    const RATE_QUOTIENT refreshes = DivideRates(m_rateRefresh, m_rateSource);
    m_cRefreshesPerFrame = (UINT)(refreshes.numerator / refreshes.denominator);
}

// 0x7FF4E14FDD4 CFlipChain::InitializeBuffers
HRESULT CFlipChain::InitializeBuffers(const DWM_PRESENT_PARAMETERS_DWM *pParameters, bool fCreate)
{
    HRESULT hr = S_OK;
    UINT cBuffers = 1;
    if (pParameters->fQueue)
    {
        cBuffers = pParameters->cBuffer;
        m_cRefreshStart = pParameters->cRefreshStart;
        m_fUseSourceRate = pParameters->fUseSourceRate != 0;
        if (m_fUseSourceRate)
        {
            UINT64 period;
            hr = GetPrimaryVBlankRateAndPeriod(&m_rateRefresh, &period);
            if (FAILED(hr))
                return TraceHR(hr, 448);
            m_rateSource = pParameters->rateSource;
            UpdateRefreshesPerFrame();
        }
        else
        {
            m_cRefreshesPerFrame = pParameters->cRefreshesPerFrame;
            m_eSampling = pParameters->eSampling;
        }
    }
    else
    {
        m_cRefreshStart = 0;
        m_rateSource.uiNumerator = 0;
        m_rateSource.uiDenominator = 1;
        m_fUseSourceRate = false;
        m_cRefreshesPerFrame = 0;
    }

    if (fCreate)
    {
        hr = CreateBuffers(cBuffers);
        if (FAILED(hr))
            return TraceHR(hr, 472);
        m_iPrevious = -1;
        m_iDisplay = 0;
        m_iClientRead = 0;
        m_iRetire = 0;
        m_iComplete = 0;
        m_iPending = 0;
        BufferAt(0).token = m_tokenReset;
        BufferAt(m_iDisplay).token.LowPart--;
        m_iNextWrite = (m_buffers.GetCount() + m_iClientRead + 1) % m_buffers.GetCount();
        BufferAt(m_iDisplay).state = BufferDisplayPending;
    }
    else
    {
        ULARGE_INTEGER token = BufferAt(m_iPending).token;
        hr = m_pComposition->UnregisterAnimateResource(this);
        if (FAILED(hr))
            DoStackCapture(hr, 490);
        m_cRefreshCurrent = m_cRefreshStart;
        for (UINT i = 0; i < m_buffers.GetCount(); i++)
            UpdateBufferState(i, BufferFree, BufferAt(i).token);
        BufferAt(m_iPending).token = token;
        UpdateBufferState(m_iPending, BufferPending, BufferAt(m_iPending).token);
        UpdateBufferState(m_iPending, BufferComplete, BufferAt(m_iPending).token);
        UpdateBufferState(m_iComplete, BufferDisplayPending, BufferAt(m_iComplete).token);
        UINT value = m_tokenClient.LowPart - 1;
        m_iRetire = m_iDisplay;
        InitializeSerialNumberCounters(value);
    }

    m_qwF8 = 0;
    m_qw100 = 0;
    m_cRefreshCurrent = m_cRefreshStart;
    Buffer &buffer = BufferAt(m_iDisplay);
    buffer.cRefreshSource = m_cRefreshStart;
    buffer.cRefreshesDuration = 0;
    buffer.cRefreshConfirmed = 0;
    buffer.dxRefreshConfirmed = 0;
    buffer.fConfirmed = true;
    m_cFramesDisplayed = 0;
    m_cFramesComplete = 0;
    m_cPending = 0;
    m_cFramesMissed = 0;
    m_cFramesDropped = 0;
    if (m_buffers.GetCount() > 1)
    {
        hr = m_pComposition->RegisterAnimateResource(this);
        if (FAILED(hr))
            return TraceHR(hr, 539);
    }
    return hr;
}

// 0x7FF4E1501A0 CFlipChain::ProcessSetPresentParameters
HRESULT CFlipChain::ProcessSetPresentParameters(CMilSlaveHandleTable *pTable,
                                                const MILCMD_FLIPCHAIN_SETPRESENTPARAMETERS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    const DWM_PRESENT_PARAMETERS_DWM *pParameters =
        reinterpret_cast<const DWM_PRESENT_PARAMETERS_DWM *>(pCmd->parameters);
    HRESULT hr = S_OK;
    ReadSharedDataFromDwm();
    bool fCreated = true;
    bool fCreate = true;
    BOOL fUseSourceRate = pParameters->fUseSourceRate;
    bool fReinitialize = true;
    m_pFrameTime = m_pComposition->m_pFrame;

    if (m_pComposition->GetMarshalType() != 2)
    {
        hr = (HRESULT)0x88980093;
        DoStackCapture(hr, 581);
        goto Done;
    }

    if (pParameters->fQueue)
    {
        if (m_pComposition->m_schedulerType != 3)
        {
            hr = (HRESULT)0x88980093;
            DoStackCapture(hr, 591);
            goto Done;
        }
        if (fUseSourceRate)
        {
            if (!pParameters->rateSource.uiNumerator || !pParameters->rateSource.uiDenominator)
            {
                hr = E_INVALIDARG;
                DoStackCapture(hr, 599);
                goto Done;
            }
        }
        else
        {
            if ((int)pParameters->eSampling >= 2)
            {
                hr = E_INVALIDARG;
                DoStackCapture(hr, 606);
                goto Done;
            }
            if (!pParameters->cRefreshesPerFrame)
            {
                hr = E_INVALIDARG;
                DoStackCapture(hr, 611);
                goto Done;
            }
        }
        if (pParameters->cBuffer < 2)
        {
            hr = E_INVALIDARG;
            DoStackCapture(hr, 619);
            goto Done;
        }

        fReinitialize = !m_buffers.GetCount() || pParameters->cBuffer != m_presentParameters.cBuffer ||
                        fUseSourceRate != m_presentParameters.fUseSourceRate ||
                        pParameters->eSampling != m_presentParameters.eSampling;
        if (!fReinitialize)
        {
            if (fUseSourceRate)
                fReinitialize = (float)(int)pParameters->rateSource.uiNumerator /
                                    (float)(int)pParameters->rateSource.uiDenominator !=
                                (float)(int)m_presentParameters.rateSource.uiNumerator /
                                    (float)(int)m_presentParameters.rateSource.uiDenominator;
            else
                fReinitialize = pParameters->cRefreshesPerFrame != m_presentParameters.cRefreshesPerFrame;
        }

        if (!fReinitialize)
        {
            UINT64 cRefreshStart = pParameters->cRefreshStart;
            fCreated = false;
            if (cRefreshStart == m_presentParameters.cRefreshStart)
                goto Done;

            if (m_cRefreshCurrent == m_cRefreshStart)
            {
                m_cRefreshStart = cRefreshStart;
                m_cRefreshCurrent = cRefreshStart;
                BufferAt(m_iPending).cRefreshSource = cRefreshStart;
            }
            else
            {
                Buffer &buffer = BufferAt(m_iPending);
                UINT64 cDuration = cRefreshStart - buffer.cRefreshSource;
                if (fUseSourceRate || buffer.cRefreshSource > cRefreshStart || (cDuration >> 32))
                {
                    fCreate = false;
                    fReinitialize = true;
                }
                else
                {
                    buffer.cRefreshesDuration = (int)cDuration;
                }
            }
        }
    }

    if (fReinitialize)
    {
        fCreated = true;
        hr = InitializeBuffers(pParameters, fCreate);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 692);
            goto Done;
        }
    }

    memset(&m_presentParameters, 0, sizeof(DWM_PRESENT_PARAMETERS_DWM));
    if (pParameters->fQueue)
    {
        memcpy(&m_presentParameters, pParameters, sizeof(DWM_PRESENT_PARAMETERS_DWM));
        ULARGE_INTEGER token = m_tokenClient;
        m_tokenReset = token;
        UINT low = token.LowPart - 1;
        m_cFrameCurrent = low;
        m_cFrameDisplayedLast = low;
        m_cFramePrevious = low;
    }

Done:
    ETW_EVENT(Template_xxnqqqqqq, EVTDESC_ETWGUID_FLIPCHAIN_SETPRESENTPARAMETERS, m_tokenId, m_pFrameTime ? m_pFrameTime->m_pFrame->m_cRefreshFrame : 0, pParameters, hr,
              m_iDisplay, m_iComplete, m_iPending, m_iClientRead, m_iNextWrite);
    if (SUCCEEDED(hr))
    {
        if (fCreated && fCreate)
            hr = 0x08980004;
        *pCmd->pcBuffers = m_buffers.GetCount();
    }
    *pCmd->phr = hr;
    m_pFrameTime = nullptr;
    WriteSharedDataToDwm();
    WriteCompositionTimingInfo();
    return S_OK;
}

// 0x7FF4E150538 CFlipChain::ProcessGetCompositionTimingInfo
HRESULT CFlipChain::ProcessGetCompositionTimingInfo(CMilSlaveHandleTable *pTable,
                                                    const MILCMD_FLIPCHAIN_GETCOMPOSITIONTIMINGINFO *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    ReadSharedDataFromDwm();
    CMrowReader<_DWM_TIMING_INFO_EX> *pReader = nullptr;
    if (m_pComposition->GetMarshalType() != 2)
    {
        hr = (HRESULT)0x88980093;
        DoStackCapture(hr, 763);
    }
    else
    {
        hr = S_OK;
        if (!m_pTimingWriter)
        {
            hr = CLocalMrowWriter<_DWM_TIMING_INFO_EX>::Create(nullptr, &m_pTimingWriter);
            if (FAILED(hr))
                DoStackCapture(hr, 769);
        }
        if (SUCCEEDED(hr))
        {
            hr = m_pTimingWriter->GetReader(&pReader);
            if (FAILED(hr))
                DoStackCapture(hr, 772);
            else
                *pCmd->ppReader = pReader;
        }
    }
    *pCmd->phr = hr;
    WriteSharedDataToDwm();
    WriteCompositionTimingInfo();
    return S_OK;
}

// 0x7FF4E150608 CFlipChain::ProcessModifyFrameDuration
HRESULT CFlipChain::ProcessModifyFrameDuration(CMilSlaveHandleTable *pTable,
                                               const MILCMD_FLIPCHAIN_MODIFYFRAMEDURATION *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    bool fSingle = m_buffers.GetCount() <= 1;
    m_pFrameTime = m_pComposition->m_pFrame;
    if (!fSingle && !m_fUseSourceRate)
    {
        ReadSharedDataFromDwm();
        Buffer &buffer = BufferAt(m_iPending);
        if (buffer.state)
        {
            if (pCmd->fRelative)
                buffer.cRefreshesDuration += pCmd->duration;
            else
                buffer.cRefreshesDuration = pCmd->duration;
            if (buffer.cRefreshesDuration <= 0)
                buffer.cRefreshesDuration = 0;
            TraceBuffer(m_iPending, true);
        }
        WriteSharedDataToDwm();
        WriteCompositionTimingInfo();
    }
    return S_OK;
}

// 0x7FF4E1506C8 CFlipChain::ProcessResetSourceFrameCounters
HRESULT CFlipChain::ProcessResetSourceFrameCounters(CMilSlaveHandleTable *pTable,
                                                    const MILCMD_FLIPCHAIN_RESETSOURCEFRAMECOUNTERS *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    ReadSharedDataFromDwm();
    ReadSharedDataFromDwm();
    ResetSourceFrameCounters();
    WriteSharedDataToDwm();
    WriteCompositionTimingInfo();
    return S_OK;
}

// 0x7FF4E15070C CFlipChain::IsAnimate
bool CFlipChain::IsAnimate(bool *pfAnimate)
{
    bool fAnimate = m_buffers.GetCount() > 1;
    if (fAnimate && pfAnimate)
        *pfAnimate = GetAvailableCompleteBuffers() > 0 || GetUnconfirmedBuffers() > 1;
    return fAnimate;
}

// 0x7FF4E150760 CFlipChain::AdvanceFrame
void CFlipChain::AdvanceFrame(UINT cFrames)
{
    if (cFrames)
    {
        UpdateBufferState(m_iDisplay, BufferLeavingDisplay, BufferAt(m_iDisplay).token);
        UINT iDisplay = m_iDisplay;
        for (UINT i = 1; i < cFrames; i++)
        {
            UINT index = (i + m_buffers.GetCount() + iDisplay) % m_buffers.GetCount();
            UpdateBufferState(index, BufferSkipped, BufferAt(index).token);
        }
        UINT index = (cFrames + m_buffers.GetCount() + iDisplay) % m_buffers.GetCount();
        UpdateBufferState(index, BufferDisplayPending, BufferAt(index).token);
    }
}

// 0x7FF4E150830 CFlipChain::ComputeDisplayFrameDeltaBasedOnRates
UINT CFlipChain::ComputeDisplayFrameDeltaBasedOnRates(UINT64 *pcFrame)
{
    UINT64 cAvailable = GetAvailableCompleteBuffers();
    UINT64 cDelta;
    UINT64 cRefreshFrame = m_pFrameTime->m_pFrame->m_cRefreshFrame;
    if (cRefreshFrame < m_cRefreshStart)
    {
        cDelta = 0;
    }
    else
    {
        const RATE_QUOTIENT frames = DivideRates(m_rateSource, m_rateRefresh);
        UINT64 cFrame =
            m_tokenReset.LowPart + frames.numerator * (cRefreshFrame - m_cRefreshStart) / frames.denominator;
        *pcFrame = cFrame;
        cDelta = cFrame - m_cFrameCurrent;
    }
    if (cDelta > cAvailable)
        cDelta = cAvailable;
    return (UINT)cDelta;
}

// 0x7FF4E1508E4 CFlipChain::ComputeSourceFrameTimesBasedOnRates
void CFlipChain::ComputeSourceFrameTimesBasedOnRates(const ULARGE_INTEGER &token, UINT index)
{
    UINT64 cFrame = (UINT)-(int)m_cResets + (UINT64)(token.LowPart - m_tokenReset.LowPart);
    const RATE_QUOTIENT refreshes = DivideRates(m_rateRefresh, m_rateSource);
    Buffer &buffer = BufferAt(index);
    buffer.cRefreshSource = cFrame * refreshes.numerator / refreshes.denominator;
    buffer.cRefreshesDuration =
        (int)(refreshes.numerator * (cFrame + 1) / refreshes.denominator) - (int)buffer.cRefreshSource;
    buffer.cRefreshSource += m_cRefreshStart;
    buffer.token = token;
}

// 0x7FF4E1509AC CFlipChain::FindDisplayFrameDeltaBasedOnDurations
UINT CFlipChain::FindDisplayFrameDeltaBasedOnDurations(UINT64 *pcFrame)
{
    UINT cAvailable = GetAvailableCompleteBuffers();
    UINT delta = 0;
    UINT64 cStart = 0;
    UINT64 cEnd = 0;
    if (cAvailable)
    {
        UINT cBuffers = m_buffers.GetCount();
        UINT iDisplay = m_iDisplay;
        UINT index = (iDisplay + cBuffers + 1) % cBuffers;
        UINT64 cRefreshFrame = m_pFrameTime->m_pFrame->m_cRefreshFrame;
        do
        {
            if (BufferAt(index).cRefreshSource > cRefreshFrame)
                break;
            delta++;
            index = (iDisplay + cBuffers + delta + 1) % cBuffers;
        } while (delta < cAvailable);
        const Buffer &buffer = BufferAt((delta + iDisplay + cBuffers) % cBuffers);
        cStart = buffer.cRefreshSource;
        cEnd = cStart + buffer.cRefreshesDuration;
    }

    UINT64 cRefresh = m_pFrameTime->m_pFrame->m_cRefreshFrame;
    if ((cStart >= cRefresh || cEnd > cRefresh) && m_eSampling == 1)
    {
        // Sampling: the buffer covering most of the coming compose period.
        UINT64 cRefreshNext = cRefresh + m_pFrameTime->m_pRateInfo->m_refreshesPerFrame;
        UINT64 cFrom = cRefresh > cStart ? cRefresh : cStart;
        UINT64 cTo = cRefreshNext < cEnd ? cRefreshNext : cEnd;
        UINT64 cBest = cTo - cFrom;
        UINT candidate = delta + 1;
        UINT index = (m_buffers.GetCount() + m_iDisplay + delta + 1) % m_buffers.GetCount();
        for (; candidate < cAvailable; candidate++)
        {
            const Buffer &buffer = BufferAt(index);
            if (buffer.cRefreshDisplay >= cRefreshNext)
                break;
            UINT64 cBufferStart = buffer.cRefreshSource;
            UINT64 cBufferEnd = cBufferStart + buffer.cRefreshesDuration;
            UINT64 cOverlapStart = cBufferStart > cRefresh ? cBufferStart : cRefresh;
            UINT64 cOverlapEnd = cBufferEnd < cRefreshNext ? cBufferEnd : cRefreshNext;
            UINT64 cOverlap = cOverlapEnd - cOverlapStart;
            if (cOverlap > cBest)
            {
                cBest = cOverlap;
                delta = candidate;
            }
            index = (m_buffers.GetCount() + index + 1) % m_buffers.GetCount();
        }
    }

    UINT64 cFrame = m_cFrameCurrent + delta;
    if (cRefresh <= cEnd)
    {
        if (cStart > cRefresh)
            cFrame -= (cStart - cRefresh) / m_cRefreshesPerFrame;
    }
    else
    {
        cFrame += (cRefresh + (m_cRefreshesPerFrame - 1) - cEnd) / m_cRefreshesPerFrame;
    }
    *pcFrame = cFrame;
    return delta;
}

// 0x7FF4E150BB0 CFlipChain::ComputeSourceFrameTimesBasedOnDurations
void CFlipChain::ComputeSourceFrameTimesBasedOnDurations(const ULARGE_INTEGER &token, UINT index, int duration)
{
    Buffer &buffer = BufferAt(index);
    buffer.cRefreshSource = BufferAt(m_iPending).cRefreshSource;
    buffer.cRefreshSource += BufferAt(m_iPending).cRefreshesDuration;
    if (duration == -1)
        duration = m_cRefreshesPerFrame;
    buffer.cRefreshesDuration = duration > 0 ? duration : 0;
    buffer.token = token;
}

// 0x7FF4E150C34 CFlipChain::GetDisplayFrameDelta
UINT CFlipChain::GetDisplayFrameDelta(UINT64 *pcFrame)
{
    if (m_pFrameTime->m_schedulerType != 3)
        AssertW(nullptr, L"m_pFrameTimeInfo->schedType == MilScheduleType::Adaptive", L"CFlipChain::GetDisplayFrameDelta",
                L"d:\\w7rtm\\windows\\dwm\\core\\resources\\flipchain.cpp", 0x69A);
    if (m_fUseSourceRate)
        return ComputeDisplayFrameDeltaBasedOnRates(pcFrame);
    return FindDisplayFrameDeltaBasedOnDurations(pcFrame);
}

// 0x7FF4E150CA0 CFlipChain::UpdateAnimateValues
// The composition calls this at the start of each frame while the chain has more than one buffer.
bool CFlipChain::UpdateAnimateValues(FRAME_TIME_INFO *pFrameTime)
{
    bool fChanged = false;
    ReadSharedDataFromDwm();
    m_pFrameTime = pFrameTime;
    const DWM_TIMING_INFO &info = pFrameTime->m_pTimingInfo->info;
    m_rateCompose = info.rateCompose;
    if ((float)(int)m_rateRefresh.uiNumerator / (float)(int)m_rateRefresh.uiDenominator !=
        (float)(int)info.rateRefresh.uiNumerator / (float)(int)info.rateRefresh.uiDenominator)
    {
        m_rateRefresh = info.rateRefresh;
        if (m_fUseSourceRate)
            UpdateRefreshesPerFrame();
    }

    UINT64 cRefreshCurrent = m_cRefreshCurrent;
    if (cRefreshCurrent == m_cRefreshStart)
    {
        UINT64 cStep;
        if (m_fUseSourceRate)
        {
            const RATE_QUOTIENT frames = DivideRates(m_rateCompose, m_rateSource);
            cStep = 1;
            __int64 cRatio = (int)((float)frames.numerator / (float)frames.denominator);
            if (cRatio > 1)
                cStep = cRatio;
        }
        else
        {
            cStep = m_cRefreshesPerFrame;
            if (cRefreshCurrent < cStep)
                cStep = cRefreshCurrent;
        }
        m_cRefreshCurrent = cRefreshCurrent - cStep;
    }

    if (GetAvailableCompleteBuffers())
    {
        UINT64 cFrame = 0;
        UINT64 cDropped = 0;
        UINT delta = GetDisplayFrameDelta(&cFrame);
        fChanged = delta != 0;
        if (delta)
            AdvanceFrame(delta);
        UINT64 cLast = m_cFrameDisplayedLast;
        if (cLast <= cFrame)
        {
            UINT64 cCurrent = m_cFrameCurrent;
            if (cCurrent < cFrame)
            {
                if (cCurrent > cLast)
                    cLast = cCurrent;
                cDropped = cFrame - cLast;
            }
        }
        m_cFramesMissed += cDropped;
        m_cFrameDisplayedLast = cFrame;
        if (cDropped)
        {
            UINT64 cZero = 0;
            TraceGlitch(cDropped, cZero);
        }
    }

    RetireFrames();
    m_pFrameTime = nullptr;
    WriteSharedDataToDwm();
    WriteCompositionTimingInfo();
    return fChanged;
}

// 0x7FF4E150EC8 CFlipChain::CreateSurfaceIndexForDisplayIds
HRESULT CFlipChain::CreateSurfaceIndexForDisplayIds(LUID luidAdapter, HMONITOR hMonitor, bool fMonitor, UINT *puIndex)
{
    IRenderTargetInternal *pTarget = nullptr;
    HRESULT hr = GetRenderInterface(true, &pTarget);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 2330);
    }
    else
    {
        const CDisplaySet *pDisplaySet = pTarget->GetMetaRenderTarget()->m_pDisplaySet;
        UINT uDisplay = 0;
        hr = pDisplaySet->GetDisplayIndexFromAdapterLUID(luidAdapter, &uDisplay);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 2341);
            m_luidFailed = luidAdapter;
            goto Cleanup;
        }
        if (hMonitor)
        {
            hr = pDisplaySet->GetDisplayIndexFromMonitor(hMonitor, &uDisplay);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 2354);
                m_hMonitorFailed = hMonitor;
                goto Cleanup;
            }
        }
        {
            SharedBufferDataFlipChain::SharedSurfaceEntry entry = {};
            entry.luidAdapter = luidAdapter;
            entry.hMonitor = hMonitor;
            entry.fMonitorSpecific = fMonitor;
            hr = AddSharedSurfaceEntry(entry, puIndex);
            if (FAILED(hr))
                DoStackCapture(hr, 2374);
        }
    }
Cleanup:
    if (pTarget)
        pTarget->Release();
    return hr;
}

// 0x7FF4E151140 CFlipChain::RetireFrames
void CFlipChain::RetireFrames()
{
    UINT cBuffers = m_buffers.GetCount();
    UINT index = (m_iRetire + cBuffers - 1) % cBuffers;
    const DWM_TIMING_INFO &info = m_pFrameTime->m_pTimingInfo->info;
    do
    {
        index = (cBuffers + index + 1) % cBuffers;
        Buffer &buffer = BufferAt(index);
        if (!buffer.fConfirmed && (buffer.state == BufferSkipped || buffer.cRefreshFrame <= info.cRefreshConfirmed))
        {
            buffer.cRefreshConfirmed = info.cRefreshConfirmed;
            buffer.dxRefreshConfirmed = info.cDXRefreshConfirmed;
            buffer.fConfirmed = true;
        }
        if (index == m_iDisplay)
            break;
        if (index == m_iRetire)
        {
            if (buffer.fConfirmed)
                UpdateBufferState(index, BufferRetired, buffer.token);
            if (buffer.state == BufferRetired)
                UpdateBufferState(index, BufferFree, buffer.token);
        }
    } while (index != m_iDisplay);
}
