#pragma once

// docs/CMilNotifier.md: OpenDWM's notification part of a resource, 10240's CNotificationResource (type 92): the callback
// id an application gave the resource (NOTIFICATIONRESOURCE_SETCALLBACKID) and the channel the command came on, which
// its messages go through (MilMessageClass::ExpressionStateChange, PropertyChange). Base expressions and visuals hold
// one (OpenDWM's abstract type TYPE_NOTIFICATIONRESOURCE). Not in the original.

#include "milcore.h"

class IMilServerChannel;

class CMilNotifier
{
public:
    CMilNotifier() : m_pChannel(nullptr), m_callbackId(0) {}
    ~CMilNotifier() { Reset(); }

    void SetCallbackId(IMilServerChannel *pChannel, UINT callbackId);
    // Whether the application is told (10240's ShouldNotify 0x180083A50: a callback id, and the channel's
    // conversation, which our channel checks when it sends).
    bool ShouldNotify() const { return m_pChannel && m_callbackId; }
    // The message, with the callback id at +0x08, to the channel. 10240 does not check what became of it.
    void Post(MIL_MESSAGE *pMessage) const;
    void Reset();

    IMilServerChannel *m_pChannel;      // a reference, or nullptr
    UINT m_callbackId;                  // 0: none
};
