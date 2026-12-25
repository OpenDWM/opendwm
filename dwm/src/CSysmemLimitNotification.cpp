#include "CSysmemLimitNotification.h"

#include "Globals.h"

namespace
{
    const UINT c_uFirstIconId = 9900;

    // 0x100015390, 0x100015398, 0x1000153A0
    const DWORD c_rgdwTip[] = {1400, 1410};
    const DWORD c_rgdwInfoTitle[] = {1401, 1411};
    const DWORD c_rgdwInfo[] = {1402, 1412};
}

// 0x10000F2E0 CSysmemLimitNotification::ShowMemoryLimitNotification
void CSysmemLimitNotification::ShowMemoryLimitNotification(Action action)
{
    RemoveNotification(m_uCurrentId);
    m_uCurrentId = c_uFirstIconId + action;
    ShowNotification(m_uCurrentId, IDI_WARNING, c_rgdwTip[action], c_rgdwInfoTitle[action], c_rgdwInfo[action]);
}

// 0x10000F34C CSysmemLimitNotification::ProcessNotificationAction
bool CSysmemLimitNotification::ProcessNotificationAction(UINT uId, UINT uMessage)
{
    bool fShowChoices = false;
    if (Clicked(uMessage))
    {
        if (uId == c_uFirstIconId + ActionChoices)
            fShowChoices = true;
        else
            InvokeHelpTopic(c_szWhySomeVisualLink, c_szWhySomeVisualTopic);
    }
    else if (!TimedOut(uMessage))
    {
        return false;
    }
    RemoveNotification(uId);
    return fShowChoices;
}

// 0x10000F3C0 CSysmemLimitNotification::OwnsIconId
bool CSysmemLimitNotification::OwnsIconId(UINT uId)
{
    return uId - c_uFirstIconId <= 1;
}
