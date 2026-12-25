#include "CPortMessage.h"

#include <string.h>

#include "CPortBase.h"
#include "Instrumentation.h"

void CPortMessage::LayoutCheck()
{
    static_assert(offsetof(CPortMessage, m_fReplyAsync) == 0x18, "CPortMessage layout");
    static_assert(offsetof(CPortMessage, m_pPort) == 0x20, "CPortMessage layout");
    static_assert(offsetof(CPortMessage, m_rgbMessage) == 0x28, "CPortMessage layout");
}

// 0x100001F88 CPortMessage::Create
HRESULT CPortMessage::Create(CPortBase *pPort, CPortMessage **ppMessage)
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CPortMessage));
    if (!pv)
    {
        MilInstrumentationCheckHR(5, nullptr, 0, E_OUTOFMEMORY, 0x2B);
        return E_OUTOFMEMORY;
    }
    *ppMessage = new (pv) CPortMessage(pPort);
    return S_OK;
}

// 0x100001FE0 CPortMessage::CPortMessage
// Starts with one reference, the creator's.
CPortMessage::CPortMessage(CPortBase *pPort) : m_fReplyAsync(false), m_pPort(pPort)
{
    memset(m_rgbMessage, 0, sizeof(m_rgbMessage));
    CMILRefCountBase::AddRef();
}

// 0x100006A50 CPortMessage::~CPortMessage
CPortMessage::~CPortMessage()
{
}

// 0x1000069C0 CPortMessage::AddRef
ULONG CPortMessage::AddRef()
{
    return CMILRefCountBase::AddRef();
}

// 0x1000069D0 CPortMessage::Release
ULONG CPortMessage::Release()
{
    return CMILRefCountBase::Release();
}

// 0x100001060 CPortMessage::GetPortMessage
PORT_MESSAGE *CPortMessage::GetPortMessage()
{
    return reinterpret_cast<PORT_MESSAGE *>(m_rgbMessage);
}

// 0x100001694 CPortMessage::ReplyToRequest
// A deferred reply ends the message here, so the port writes the ETW stop event that ProcessCommand skipped.
HRESULT CPortMessage::ReplyToRequest()
{
    HRESULT hr = m_pPort->ReplyToSyncMsg(GetPortMessage(), m_fReplyAsync);
    if (FAILED(hr))
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x6B);
    return hr;
}

// 0x1000069B0 CPortMessage::SetMessageReplyAsync
HRESULT CPortMessage::SetMessageReplyAsync()
{
    m_fReplyAsync = true;
    return S_OK;
}

// 0x1000011B0 CPortMessage::ReuseMessage
// False if someone else now owns this message's reply: the port thread must take a new one.
bool CPortMessage::ReuseMessage()
{
    if (m_fReplyAsync)
        return false;
    memset(m_rgbMessage, 0, sizeof(m_rgbMessage));
    return true;
}
