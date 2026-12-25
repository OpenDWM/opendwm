#pragma once

// docs/CSysmemLimitNotification.md: the two system memory balloons. Icon 9900 + Action.

#include "CSystrayNotification.h"

class CSysmemLimitNotification : public CSystrayNotification
{
public:
    enum Action
    {
        ActionDisabled = 0,     // (guess: name) composition was turned off
        ActionChoices = 1,      // (guess: name) a click opens CSysmemLimitChoicesUI
    };

    void ShowMemoryLimitNotification(Action action);
    bool ProcessNotificationAction(UINT uId, UINT uMessage);
    bool OwnsIconId(UINT uId) override;

private:
    UINT m_uCurrentId = 0;      // +0x08
};
static_assert(sizeof(CSysmemLimitNotification) == 0x10, "CSysmemLimitNotification layout");
