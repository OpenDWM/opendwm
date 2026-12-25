#include "CDisabledCompositionUI.h"

#include "Globals.h"
#include "Instrumentation.h"
#include "platform/UserKeys.h"

// 0x10000E790 CDisabledCompositionUI::GetLinkResourceID
int CDisabledCompositionUI::GetLinkResourceID()
{
    return 1306;
}

// 0x10000E79C CDisabledCompositionUI::GetSqmTopic
const WCHAR *CDisabledCompositionUI::GetSqmTopic()
{
    return c_szWhySomeVisualTopic;
}

// 0x10000E7AC CDisabledCompositionUI::GetHelpLink
const WCHAR *CDisabledCompositionUI::GetHelpLink()
{
    return c_szWhySomeVisualLink;
}

// 0x10000F7EC CDisabledCompositionUI::SetInfo
// The original has CDwmAppHost::s_hInstance built in, which is what every caller passes.
void CDisabledCompositionUI::SetInfo(HINSTANCE hInstance, DISABLEREASON reason, WCHAR *pszProgram, WCHAR *pszPublisher, WCHAR *pszProcessId)
{
    if (reason != ReasonApplication)
    {
        // BUG FIX (dwm.md section 10.5): the original returns here without storing the reason, so string 1303 never shows.
        m_reason = reason;
        return;
    }

    m_fHasInfo = false;
    m_reason = reason;

    WCHAR szUnavailable[128];
    WCHAR szFormat[1024];
    if (LoadStringW(hInstance, 1304, szUnavailable, ARRAYSIZE(szUnavailable)) &&
        LoadStringW(hInstance, 1301, szFormat, ARRAYSIZE(szFormat)))
    {
        DWORD_PTR rgArguments[3];
        rgArguments[0] = reinterpret_cast<DWORD_PTR>(pszProgram ? pszProgram : szUnavailable);
        rgArguments[1] = reinterpret_cast<DWORD_PTR>(pszPublisher ? pszPublisher : szUnavailable);
        rgArguments[2] = reinterpret_cast<DWORD_PTR>(pszProcessId);
        if (FormatMessageW(FORMAT_MESSAGE_FROM_STRING | FORMAT_MESSAGE_ARGUMENT_ARRAY, szFormat, 0, GetUserDefaultLangID(), m_szInfo,
                           ARRAYSIZE(m_szInfo), reinterpret_cast<va_list *>(rgArguments)))
        {
            m_fHasInfo = true;
        }
    }
}

// 0x10000F934 CDisabledCompositionUI::ThreadProc
DWORD CDisabledCompositionUI::ThreadProc()
{
    TASKDIALOGCONFIG config = {};
    InitializeConfig(&config);
    config.dwCommonButtons = TDCBF_OK_BUTTON;
    config.pszMainInstruction = MAKEINTRESOURCEW(1300);
    config.pszMainIcon = TD_INFORMATION_ICON;
    config.pszVerificationText = MAKEINTRESOURCEW(1305);
    if (m_reason == ReasonMirrorDriver)
        config.pszContent = MAKEINTRESOURCEW(1303);
    else if (m_fHasInfo)
        config.pszContent = m_szInfo;
    else
        config.pszContent = MAKEINTRESOURCEW(1302);

    BOOL fVerificationChecked;
    HRESULT hr = TaskDialogIndirect(&config, nullptr, nullptr, &fVerificationChecked);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, nullptr, 0, hr, 0x144);
        fVerificationChecked = FALSE;
    }
    if (fVerificationChecked)
        UserKeys::SetDword(c_szDwmRegistryKey, L"SuppressDisableCompositionUI", 1);     // PORT10: the user's key
    return 0;
}
