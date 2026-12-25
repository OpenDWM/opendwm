#include "CSysmemLimitChoicesUI.h"

#include "Globals.h"
#include "Instrumentation.h"

namespace
{
    // 0x100015808
    const TASKDIALOG_BUTTON c_rgButtons[] = {
        {1431, MAKEINTRESOURCEW(1431)},
        {1430, MAKEINTRESOURCEW(1430)},
    };
}

// 0x10000E74C CSysmemLimitChoicesUI::GetLinkResourceID
int CSysmemLimitChoicesUI::GetLinkResourceID()
{
    return 1434;
}

// 0x10000E764 CSysmemLimitChoicesUI::GetSqmTopic
const WCHAR *CSysmemLimitChoicesUI::GetSqmTopic()
{
    return c_szHowToDecideTopic;
}

// 0x10000E774 CSysmemLimitChoicesUI::GetHelpLink
const WCHAR *CSysmemLimitChoicesUI::GetHelpLink()
{
    return c_szHowToDecideLink;
}

// 0x10000FB90 CSysmemLimitChoicesUI::ThreadProc
DWORD CSysmemLimitChoicesUI::ThreadProc()
{
    TASKDIALOGCONFIG config = {};
    InitializeConfig(&config);
    config.dwFlags |= TDF_USE_COMMAND_LINKS;
    int nButton = 0;
    config.pszMainInstruction = MAKEINTRESOURCEW(1432);
    config.pButtons = c_rgButtons;
    config.pszContent = MAKEINTRESOURCEW(1433);
    config.pszMainIcon = TD_WARNING_ICON;
    config.cButtons = ARRAYSIZE(c_rgButtons);
    HRESULT hr = TaskDialogIndirect(&config, &nButton, nullptr, nullptr);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x1D2);
        nButton = 1431;
    }
    Sleep(500);
    return nButton;
}
