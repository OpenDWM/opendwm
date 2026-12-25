#include "CSiblingFrostWindow.h"

#include "CGhostProcess.h"
#include "DwmImports.h"

// 0x1000110F4 CSiblingFrostWindow::CSiblingFrostWindow
CSiblingFrostWindow::CSiblingFrostWindow(HWND hWnd, CGhostProcess *pProcess) : CGhostWindow(hWnd, pProcess)
{
    m_nType = 3;
}

// 0x100011164 CSiblingFrostWindow::~CSiblingFrostWindow
CSiblingFrostWindow::~CSiblingFrostWindow()
{
}

// 0x10001117C CSiblingFrostWindow::RegisterGhost
BOOL CSiblingFrostWindow::RegisterGhost(HWND hWndGhost, HWND hWndHung)
{
    FrostBitmap();
    return RegisterFrostWindow(hWndGhost, hWndHung);
}

// 0x100006030 the vtable's folded return 0
BOOL CSiblingFrostWindow::HandleButtonOrKeyDown(UINT, WPARAM, LPARAM)
{
    return FALSE;
}

// 0x1000111B0 CSiblingFrostWindow::HandleActivate
BOOL CSiblingFrostWindow::HandleActivate(WORD wState, HWND)
{
    if ((wState == WA_ACTIVE || wState == WA_CLICKACTIVE) && !m_pProcess->HasErrorReportingStarted())
    {
        ShowErrorReportingDlg(WerDlgTransfer);
        DestroyGhostWindow();
        m_pProcess->UnfrostSiblings();
    }
    return TRUE;
}

// 0x100006030 the vtable's folded return 0
BOOL CSiblingFrostWindow::HandleClose()
{
    return FALSE;
}
