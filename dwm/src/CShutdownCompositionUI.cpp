#include "CShutdownCompositionUI.h"

#include "CDwmAppHost.h"
#include "Globals.h"
#include "Instrumentation.h"

namespace
{
    // 0x1000157E0
    const TASKDIALOG_BUTTON c_rgButtons[] = {
        {1202, MAKEINTRESOURCEW(1202)},
        {1203, MAKEINTRESOURCEW(1203)},
        {1204, MAKEINTRESOURCEW(1204)},
    };
}

// 0x10000E758 CShutdownCompositionUI::GetLinkResourceID
int CShutdownCompositionUI::GetLinkResourceID()
{
    return 1205;
}

// 0x10000E764 folded with CSysmemLimitChoicesUI::GetSqmTopic
const WCHAR *CShutdownCompositionUI::GetSqmTopic()
{
    return c_szHowToDecideTopic;
}

// 0x10000E774 folded with CSysmemLimitChoicesUI::GetHelpLink
const WCHAR *CShutdownCompositionUI::GetHelpLink()
{
    return c_szHowToDecideLink;
}

// 0x10000FA34 CShutdownCompositionUI::ThreadProc
DWORD CShutdownCompositionUI::ThreadProc()
{
    TASKDIALOGCONFIG config = {};
    m_ullLastCheck = GetTickCount64();
    InitializeConfig(&config);
    config.dwFlags |= TDF_USE_COMMAND_LINKS | TDF_CALLBACK_TIMER;
    int nButton = 0;
    config.pszMainInstruction = MAKEINTRESOURCEW(1200);
    config.pButtons = c_rgButtons;
    config.pszContent = MAKEINTRESOURCEW(1201);
    config.pszMainIcon = TD_WARNING_ICON;
    config.cButtons = ARRAYSIZE(c_rgButtons);
    HRESULT hr = TaskDialogIndirect(&config, &nButton, nullptr, nullptr);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x17D);
        nButton = 1202;
    }
    Sleep(500);
    return nButton;
}

// 0x10000FB10 CShutdownCompositionUI::OnTimer
void CShutdownCompositionUI::OnTimer()
{
    ULONGLONG ullNow = GetTickCount64();
    if (ullNow - m_ullLastCheck > 15000)
    {
        if (CDwmAppHost::IsCompositionBackOnSchedule())
        {
            SetWindowPos(m_hWnd, HWND_BOTTOM, -10000, -10000, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
            Deactivate();
        }
        else
        {
            m_ullLastCheck = ullNow;
        }
    }
}
