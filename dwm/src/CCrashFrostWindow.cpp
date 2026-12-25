#include "CCrashFrostWindow.h"

#include <string.h>

#include "DwmImports.h"
#include "GhostGlobals.h"

// 0x100011200 CCrashFrostWindow::CCrashFrostWindow
CCrashFrostWindow::CCrashFrostWindow(const GHOSTMSG *pMsg, CGhostProcess *pProcess) : CGhostWindow(pMsg->info.hWnd, pProcess), m_fReplied(FALSE)
{
    memcpy(&m_msg, pMsg, sizeof(m_msg));
    m_nType = 2;
}

// 0x10001129C CCrashFrostWindow::~CCrashFrostWindow
CCrashFrostWindow::~CCrashFrostWindow()
{
    if (!m_fReplied)
        ReplyToLPCMsg(nullptr);
}

// 0x1000112E0 CCrashFrostWindow::RegisterGhost
BOOL CCrashFrostWindow::RegisterGhost(HWND hWndGhost, HWND hWndHung)
{
    HWND hWndReply = nullptr;
    FrostBitmap();
    BOOL fRegistered = RegisterFrostWindow(hWndGhost, hWndHung);
    if (fRegistered)
    {
        AddGhostToProcess();
        hWndReply = hWndGhost;
    }
    else
    {
        hWndReply = GhostWindowFromHungWindow(hWndHung);
    }
    if (hWndReply)
        PostMessageW(hWndReply, c_uMsgWerDlgReady, 0, 0);
    ReplyToLPCMsg(hWndReply);
    return fRegistered;
}

// 0x100006030 the vtable's folded return 0
BOOL CCrashFrostWindow::HandleButtonOrKeyDown(UINT, WPARAM, LPARAM)
{
    return FALSE;
}

// 0x100011384 CCrashFrostWindow::HandleActivate
BOOL CCrashFrostWindow::HandleActivate(WORD, HWND)
{
    return TRUE;
}

// 0x100006030 the vtable's folded return 0
BOOL CCrashFrostWindow::HandleClose()
{
    return FALSE;
}

// 0x100011390 CCrashFrostWindow::ReplyToLPCMsg
BOOL CCrashFrostWindow::ReplyToLPCMsg(HWND hWnd)
{
    m_fReplied = TRUE;
    m_msg.info.ullReply = reinterpret_cast<ULONGLONG>(hWnd);
    return ReplyToSyncGhostMsg(&m_msg);
}
