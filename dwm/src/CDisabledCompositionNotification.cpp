#include "CDisabledCompositionNotification.h"

#include "Globals.h"

namespace
{
    const UINT c_uIconId = 9905;
}

// 0x10000F3D4 CDisabledCompositionNotification::Show
void CDisabledCompositionNotification::Show()
{
    DWORD dwSuppress;
    if (DwmRegGetPreferenceDword(L"SuppressDisableCompositionUI", &dwSuppress) != ERROR_SUCCESS)
        dwSuppress = 0;
    if (!dwSuppress)
        ShowNotification(c_uIconId, IDI_INFORMATION, 1310, 1311, 1312);
}

// 0x10000F434 CDisabledCompositionNotification::Remove
void CDisabledCompositionNotification::Remove()
{
    RemoveNotification(c_uIconId);
}

// 0x10000F44C CDisabledCompositionNotification::OwnsIconId
bool CDisabledCompositionNotification::OwnsIconId(UINT uId)
{
    return uId == c_uIconId;
}
