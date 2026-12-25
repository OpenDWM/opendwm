// The frame protocol of the process's remote surfaces (RdsDWMDirectUpdateProcessor.h).

#include "RdsDWMDirectUpdateProcessor.h"

#include "RdsDWMDirectDriverIO.h"

// 0x18000E030 g_Processor
// Zero-initialized, with no constructor or destructor (the original's atexit destructor releases the driver IO, which
// the last Release has done already).
static RdsDWMDirectUpdateProcessor g_Processor;

// 0x1800079C8 RdsDWMDirectUpdateProcessor::Initialize, and its caller's AddRef (DWMIndirect::Init 0x1800024B0)
// The original also refreshes its connection properties here when a reconnect left them stale
// (ResetStateOnSessionReconnect 0x180007AE8, RefreshWTSConnectionProperties 0x18000927C): only RemoteApp and its traces
// read them.
HRESULT RdsDWMDirectUpdateProcessor::Acquire(RdsDWMDirectUpdateProcessor **ppProcessor)
{
    *ppProcessor = nullptr;
    HRESULT hr = g_Processor.Initialize();
    if (FAILED(hr))
        return hr;
    InterlockedIncrement(&g_Processor.m_cRef);
    *ppProcessor = &g_Processor;
    return S_OK;
}

// 0x1800079C8 RdsDWMDirectUpdateProcessor::Initialize
// The driver IO lives from the first surface to the last (Terminate); a new one looks the device up again.
HRESULT RdsDWMDirectUpdateProcessor::Initialize()
{
    if (m_pDriverIO)
        return S_OK;

    // 0x180004FB8 RdsDwmDirectDriverIO_CreateInstance
    RdsDWMDirectDriverIO *pDriverIO = new RdsDWMDirectDriverIO;
    if (!pDriverIO)
        return E_OUTOFMEMORY;
    HRESULT hr = pDriverIO->Initialize();
    if (FAILED(hr))
    {
        delete pDriverIO;
        return hr;
    }
    m_pDriverIO = pDriverIO;
    return S_OK;
}

// 0x180007950 RdsDWMDirectUpdateProcessor::Release
void RdsDWMDirectUpdateProcessor::Release()
{
    if (InterlockedDecrement(&m_cRef) == 0)
        Terminate();
}

// 0x180007C5C RdsDWMDirectUpdateProcessor::Terminate
// The original also drops RemoteApp's window contexts.
void RdsDWMDirectUpdateProcessor::Terminate()
{
    delete m_pDriverIO;
    m_pDriverIO = nullptr;
}

// 0x180007FC0 RdsDWMDirectUpdateProcessor::SetUpdateContext
void RdsDWMDirectUpdateProcessor::SetUpdateContext(HDC hdcMem, HDC hdcDisplay)
{
    m_hdcDisplay = hdcDisplay;
    m_hdcMem = hdcMem;
}

// 0x180009260 RdsDWMDirectUpdateProcessor::SendMonitorStartOfFrame -> 0x180008E34 ProcessStartOfFrame
// A frame whose end did not go out has no new start (S_OK). After a refused start the original also marks its
// connection properties stale and refreshes them (see Acquire).
HRESULT RdsDWMDirectUpdateProcessor::SendMonitorStartOfFrame(BOOL *pfReconnect)
{
    *pfReconnect = FALSE;
    if (m_fInFrame)
        return S_OK;

    HRESULT hr = m_pDriverIO->SendGfxStartOfFrame(++m_iFrame, ProbeCheckReconnect);
    if (FAILED(hr))
    {
        *pfReconnect = TRUE;
        hr = m_pDriverIO->SendGfxStartOfFrame(m_iFrame, ProbeAckReconnect);
    }
    if (SUCCEEDED(hr))
        m_fInFrame = TRUE;
    return hr;
}

// 0x180009270 RdsDWMDirectUpdateProcessor::SendMonitorEndOfFrame -> 0x180009074 ProcessEndOfFrame
// The original also clears its "this frame has HiDef RemoteApp updates" flag (+0x68).
void RdsDWMDirectUpdateProcessor::SendMonitorEndOfFrame()
{
    if (!m_fInFrame)
        return;
    if (SUCCEEDED(m_pDriverIO->SendGfxEndOfFrame(m_hdcDisplay, m_iFrame, 1)))
        m_fInFrame = FALSE;
}
