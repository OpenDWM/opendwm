#pragma once

// docs/CSysmemLimitChoicesUI.md: the system memory dialog, from balloon 9901.

#include "CTaskDialog.h"

class CSysmemLimitChoicesUI : public CTaskDialog
{
protected:
    DWORD ThreadProc() override;
    const WCHAR *GetHelpLink() override;
    const WCHAR *GetSqmTopic() override;
    int GetLinkResourceID() override;
};
static_assert(sizeof(CSysmemLimitChoicesUI) == 0x20, "CSysmemLimitChoicesUI layout");
