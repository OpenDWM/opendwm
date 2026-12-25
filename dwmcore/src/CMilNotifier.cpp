// docs/CMilNotifier.md (OpenDWM; 10240's CNotificationResource)

#include "CMilNotifier.h"

#include "IMilServerChannel.h"

// 10240's CNotificationResource::ProcessSetCallbackId (0x180111AA8): the id, and the conversation of the channel the
// command came on. 10240 copies the conversation the channel has then; ours posts to the channel, which sends to the one
// it has when the message comes (as CMilAnimationDuce's).
void CMilNotifier::SetCallbackId(IMilServerChannel *pChannel, UINT callbackId)
{
    m_callbackId = callbackId;
    pChannel->AddRef();
    if (m_pChannel)
        m_pChannel->Release();
    m_pChannel = pChannel;
}

void CMilNotifier::Post(MIL_MESSAGE *pMessage) const
{
    if (!ShouldNotify())
        return;
    *reinterpret_cast<UINT *>(pMessage->data) = m_callbackId;
    m_pChannel->PostMessageToChannel(pMessage);
}

void CMilNotifier::Reset()
{
    if (m_pChannel)
        m_pChannel->Release();
    m_pChannel = nullptr;
    m_callbackId = 0;
}
