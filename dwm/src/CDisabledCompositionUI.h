#pragma once

// docs/CDisabledCompositionUI.md: why composition went away. Runs from the tray icon, and nothing waits for it.

#include "CTaskDialog.h"

class CDisabledCompositionUI : public CTaskDialog
{
public:
    enum DISABLEREASON
    {
        ReasonApplication = 0,      // (guess: name) an application's DwmEnableComposition
        ReasonMirrorDriver = 1,     // (guess: name) string 1303
    };

    void SetInfo(HINSTANCE hInstance, DISABLEREASON reason, WCHAR *pszProgram, WCHAR *pszPublisher, WCHAR *pszProcessId);

protected:
    DWORD ThreadProc() override;
    const WCHAR *GetHelpLink() override;
    const WCHAR *GetSqmTopic() override;
    int GetLinkResourceID() override;

private:
    bool m_fHasInfo = false;    // +0x20 m_szInfo is formatted
    DISABLEREASON m_reason = ReasonApplication;     // +0x24
    WCHAR m_szInfo[0x378];      // +0x28
};
static_assert(sizeof(CDisabledCompositionUI) == 0x718, "CDisabledCompositionUI layout");
