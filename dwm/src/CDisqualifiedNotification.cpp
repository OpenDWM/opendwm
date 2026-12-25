#include "CDisqualifiedNotification.h"

namespace
{
    const UINT c_uIconId = 9906;
}

// 0x10000784C CDisqualifiedNotification::Show
void CDisqualifiedNotification::Show(bool fTransparency)
{
    ShowNotification(c_uIconId, IDI_INFORMATION, fTransparency ? 1460 : 1450, fTransparency ? 1461 : 1451, fTransparency ? 1462 : 1452);
}

// 0x10000F45C CDisqualifiedNotification::Remove
void CDisqualifiedNotification::Remove()
{
    RemoveNotification(c_uIconId);
}

// 0x10000F474 CDisqualifiedNotification::OwnsIconId
bool CDisqualifiedNotification::OwnsIconId(UINT uId)
{
    return uId == c_uIconId;
}
