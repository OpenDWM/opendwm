#pragma once

// docs/CPortMessage.md: one received message and the buffer it arrived in. IPortMessage is what dwmredir gets, so its
// slots and the lifetime rules are a contract: dwmredir may keep a message and reply after the port thread has moved on.

#include <stddef.h>

#include "CMILRefCountBase.h"
#include "LpcTypes.h"

class CPortBase;

struct IPortMessage
{
    virtual ULONG AddRef() = 0;                     // +0x00
    virtual ULONG Release() = 0;                    // +0x08
    virtual PORT_MESSAGE *GetPortMessage() = 0;     // +0x10
    virtual HRESULT ReplyToRequest() = 0;           // +0x18
    virtual HRESULT SetMessageReplyAsync() = 0;     // +0x20
};

class CPortMessage : public IPortMessage, public CMILRefCountBase
{
public:
    static HRESULT Create(CPortBase *pPort, CPortMessage **ppMessage);

    ULONG AddRef() override;
    ULONG Release() override;
    PORT_MESSAGE *GetPortMessage() override;
    HRESULT ReplyToRequest() override;
    HRESULT SetMessageReplyAsync() override;

    bool ReuseMessage();
    bool IsReplyAsync() const { return m_fReplyAsync; }

protected:
    ~CPortMessage() override;

private:
    explicit CPortMessage(CPortBase *pPort);

    static void LayoutCheck();

    bool m_fReplyAsync;                 // +0x18
    CPortBase *m_pPort;                 // +0x20
    BYTE m_rgbMessage[c_cbMaxMessage];  // +0x28
};
static_assert(sizeof(CPortMessage) == 0x228, "CPortMessage layout");
