#pragma once

// docs/CCrashFrostWindow.md: the frosted window of a crashed process. Holds the sync request of win32k until it is registered.

#include "CGhostMgr.h"
#include "CGhostWindow.h"

class CCrashFrostWindow : public CGhostWindow
{
public:
    CCrashFrostWindow(const GHOSTMSG *pMsg, CGhostProcess *pProcess);
    ~CCrashFrostWindow() override;

private:
    BOOL RegisterGhost(HWND hWndGhost, HWND hWndHung) override;
    BOOL HandleButtonOrKeyDown(UINT uMsg, WPARAM wParam, LPARAM lParam) override;
    BOOL HandleActivate(WORD wState, HWND hWndOther) override;
    BOOL HandleClose() override;

    BOOL ReplyToLPCMsg(HWND hWnd);

    GHOSTMSG m_msg;     // +0xE8
    BOOL m_fReplied;    // +0x138
};
static_assert(sizeof(CCrashFrostWindow) == 0x140, "CCrashFrostWindow layout");
