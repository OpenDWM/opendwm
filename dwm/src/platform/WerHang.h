#pragma once

// PORT10: Windows Error Reporting's side of a hung window, as Windows 10 has it: 10240 and 19041 alike (read from their
// dwmghost.dll, where Windows 10 keeps the ghost classes). Two things changed since Windows 7, both between the DWM and
// WER:
//   - The message to WER's service (_WERSVC_MSG) is 0x578 bytes, not 0x458, with room for process snapshots.
//     GhostGlobals.cpp keeps making Windows 7's; WersvcSendMessage converts it and its reply here.
//   - The hang dialog no longer sets its owner and place itself. The DWM does, and WerHangRepMessage's wParams to the
//     dialog were renumbered (6 show, 7 placed; Windows 7: 6 owner, 7 show, 8 place). The dialog's messages to the ghost
//     are the same (CGhostWindow::OnWerDlgMsg).

#include <windows.h>

namespace WerHang
{
// Windows 7's message, and Windows 10's.
const USHORT c_cbMessageWin7 = 0x458;
const USHORT c_cbMessageWin10 = 0x578;

// Whether the running build's WER takes Windows 10's message and dialog protocol.
bool IsWin10();

// Windows 7's message in Windows 10's form (c_cbMessageWin10 bytes), without process snapshots.
void ToMessageWin10(const BYTE *pWin7, BYTE *pWin10);

// Windows 10's reply in Windows 7's form: the type, and the dialog's window or the result. *phFirst and *phSecond are the
// handles the reply gives this process (0: none); the caller closes them.
void FromReplyWin10(const BYTE *pWin10, BYTE *pWin7, HANDLE *phFirst, HANDLE *phSecond);

// Windows 10's dialog. uMsg is WerHangRepMessage. SetDialogOwner takes null to release the dialog.
HRESULT SetDialogOwner(HWND hWndDialog, HWND hWndOwner);
void ShowDialog(HWND hWndDialog, UINT uMsg, BOOL fShow);
HRESULT PlaceDialog(HWND hWndDialog, UINT uMsg);
}
