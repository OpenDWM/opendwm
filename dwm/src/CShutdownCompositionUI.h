#pragma once

// docs/CShutdownCompositionUI.md: the performance dialog, MIL_MESSAGE 7.

#include "CTaskDialog.h"

class CShutdownCompositionUI : public CTaskDialog
{
protected:
    DWORD ThreadProc() override;
    const WCHAR *GetHelpLink() override;
    const WCHAR *GetSqmTopic() override;
    int GetLinkResourceID() override;
    void OnTimer() override;

private:
    ULONGLONG m_ullLastCheck = 0;   // +0x20
};
static_assert(sizeof(CShutdownCompositionUI) == 0x28, "CShutdownCompositionUI layout");
