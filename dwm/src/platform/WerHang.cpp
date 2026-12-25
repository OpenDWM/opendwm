#include "platform/WerHang.h"

#include <dwmapi.h>

#include <string.h>

#include "platform/Platform.h"

namespace
{
const DWORD c_dwTypeHang = 0x10000000;
const LONG c_statusNoMemory = static_cast<LONG>(0xC0000017);

// Both messages: the ALPC sizes, the type at +0x28, the process id at +0x30; in a reply, the dialog's window at +0x30.
const ULONG c_offType = 0x28;
const ULONG c_offProcess = 0x30;
const ULONG c_offReplyWindow = 0x30;

// Windows 7's (GhostGlobals.cpp, WERSVC_MSG).
const ULONG c_offThreadWin7 = 0x34;
const ULONG c_offWindowWin7 = 0x38;
const ULONG c_offDesktopWin7 = 0x40;
const ULONG c_offTickWin7 = 0x454;

// Windows 10's (dwmghost ReportHangInternal, 10240 0x180009C00, 19041 0x180009468; CGhostProcess::CancelHangReporting,
// 10240 0x180009EF0, 19041 0x180007CA0): 16 process ids at +0x30, the thread, 16 snapshot handles at +0x78, their flags,
// 16 snapshot results at +0x108.
const ULONG c_offThread = 0x70;
const ULONG c_offSnapshotResults = 0x108;
const ULONG c_cbSnapshotResults = 0x40;
const ULONG c_offWindow = 0x148;
const ULONG c_offDesktop = 0x150;
const ULONG c_offFlags = 0x560;
const DWORD c_dwFlags = 0x1000;     // what dwmghost always sends
const ULONG c_offTick = 0x564;
const ULONG c_offReplyFirst = 0x568;
const ULONG c_offReplySecond = 0x570;
const ULONG c_cbDesktop = 0x208;

// WerHangRepMessage's wParam to Windows 10's dialog.
const WPARAM c_wpShow = 6;
const WPARAM c_wpPlaced = 7;

template <typename T> T Read(const BYTE *p, ULONG off)
{
    T value;
    memcpy(&value, p + off, sizeof(value));
    return value;
}

template <typename T> void Write(BYTE *p, ULONG off, T value)
{
    memcpy(p + off, &value, sizeof(value));
}
}

bool WerHang::IsWin10()
{
    return Platform::GetOsBuild() >= Platform::c_build10240;
}

void WerHang::ToMessageWin10(const BYTE *pWin7, BYTE *pWin10)
{
    memset(pWin10, 0, c_cbMessageWin10);
    Write<USHORT>(pWin10, 0, c_cbMessageWin10 - 0x28);
    Write<USHORT>(pWin10, 2, c_cbMessageWin10);
    const DWORD dwType = Read<DWORD>(pWin7, c_offType);
    Write(pWin10, c_offType, dwType);
    Write(pWin10, c_offProcess, Read<DWORD>(pWin7, c_offProcess));
    if (dwType != c_dwTypeHang)
        return;     // a cancellation names the process only

    Write(pWin10, c_offThread, Read<DWORD>(pWin7, c_offThreadWin7));
    // No snapshot of the process, said as dwmghost says it when memory is short (19041 RhpCaptureSnapshots
    // 0x180009BB8): WER then reads the hung process itself, as on Windows 7.
    memset(pWin10 + c_offSnapshotResults, 0xFF, c_cbSnapshotResults);
    Write(pWin10, c_offSnapshotResults, c_statusNoMemory);
    Write(pWin10, c_offWindow, Read<HWND>(pWin7, c_offWindowWin7));
    memcpy(pWin10 + c_offDesktop, pWin7 + c_offDesktopWin7, c_cbDesktop);
    Write(pWin10, c_offFlags, c_dwFlags);
    Write(pWin10, c_offTick, Read<DWORD>(pWin7, c_offTickWin7));
}

void WerHang::FromReplyWin10(const BYTE *pWin10, BYTE *pWin7, HANDLE *phFirst, HANDLE *phSecond)
{
    memset(pWin7, 0, c_cbMessageWin7);
    Write(pWin7, c_offType, Read<DWORD>(pWin10, c_offType));
    Write(pWin7, c_offReplyWindow, Read<ULONGLONG>(pWin10, c_offReplyWindow));
    *phFirst = Read<HANDLE>(pWin10, c_offReplyFirst);
    *phSecond = Read<HANDLE>(pWin10, c_offReplySecond);
}

// dwmghost CGhostProcess::WerDlg_SetWindowOwner (10240 0x180007EA4, 19041 0x1800076A0). It calls releasing the dialog a
// failure, which leaves it on the screen without its ghost; here it is a success, so that the dialog is hidden as on
// Windows 7.
HRESULT WerHang::SetDialogOwner(HWND hWndDialog, HWND hWndOwner)
{
    if (GetWindow(hWndDialog, GW_OWNER) == hWndOwner)
        return S_OK;

    SetLastError(0);
    SetWindowLongPtrW(hWndDialog, GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(hWndOwner));
    if (GetLastError())
        return E_FAIL;
    if (hWndOwner)
    {
        // As topmost as its owner.
        const BOOL fTopmost = (GetWindowLongPtrW(hWndOwner, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
        SetWindowPos(hWndDialog, fTopmost ? HWND_TOPMOST : HWND_TOP, 0, 0, 0, 0,
                     SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    }
    return S_OK;
}

// dwmghost CGhostProcess::WerDlg_ShowWindow (10240 0x180007F58, 19041 0x18000777C)
void WerHang::ShowDialog(HWND hWndDialog, UINT uMsg, BOOL fShow)
{
    SendMessageW(hWndDialog, uMsg, c_wpShow, static_cast<LPARAM>(fShow));
}

// dwmghost CGhostProcess::WerDlg_PositionWindow (10240 0x180007FE0, 19041 0x180007830): over the middle of its owner,
// below the owner's caption, in the work area; in the middle of the work area for a minimized owner.
//
// All in pixels, from the DWM's frames: on 10240 user32 gives the rectangles of the ghost and of the dialog in each
// window's own coordinates, and takes the dialog's new place in them (docs/dpi-plan.md).
HRESULT WerHang::PlaceDialog(HWND hWndDialog, UINT uMsg)
{
    HWND hWndOwner = GetWindow(hWndDialog, GW_OWNER);
    RECT rcWindow;
    RECT rcDialog;
    RECT rcOwner;
    MONITORINFO info;
    info.cbSize = sizeof(info);
    if (!hWndOwner || !GetWindowRect(hWndDialog, &rcWindow) || !GetWindowRect(hWndOwner, &rcOwner) ||
        !GetMonitorInfoW(MonitorFromWindow(hWndOwner, MONITOR_DEFAULTTONEAREST), &info))
    {
        return E_FAIL;
    }

    if (FAILED(DwmGetWindowAttribute(hWndDialog, DWMWA_EXTENDED_FRAME_BOUNDS, &rcDialog, sizeof(rcDialog))) ||
        IsRectEmpty(&rcDialog))
    {
        rcDialog = rcWindow;
    }
    const BOOL fIconic = IsIconic(hWndOwner);
    if (fIconic)
        rcOwner = info.rcWork;
    else
        DwmGetWindowAttribute(hWndOwner, DWMWA_EXTENDED_FRAME_BOUNDS, &rcOwner, sizeof(rcOwner));
    const int cx = rcDialog.right - rcDialog.left;
    const int cy = rcDialog.bottom - rcDialog.top;
    int x = rcOwner.left + (rcOwner.right - rcOwner.left - cx) / 2;
    int y = rcOwner.top + (rcOwner.bottom - rcOwner.top - cy) / 2;
    if (!fIconic)
    {
        const int cxBorder = GetSystemMetrics(SM_CXBORDER);
        const int cyBorder = GetSystemMetrics(SM_CYBORDER);
        if (GetWindowLongPtrW(hWndOwner, GWL_STYLE) & WS_CAPTION)
        {
            const int yMin = rcOwner.top + 2 * GetSystemMetrics(SM_CYCAPTION);
            if (y < yMin)
                y = yMin;
        }
        if (x + cx > info.rcWork.right - cxBorder)
            x = info.rcWork.right - cxBorder - cx;
        if (x < info.rcWork.left + cxBorder)
            x = info.rcWork.left + cxBorder;
        if (y + cy > info.rcWork.bottom - cyBorder)
            y = info.rcWork.bottom - cyBorder - cy;
        if (y < info.rcWork.top + cyBorder)
            y = info.rcWork.top + cyBorder;
    }
    if (x != rcDialog.left || y != rcDialog.top)
    {
        x = rcWindow.left + MulDiv(x - rcDialog.left, rcWindow.right - rcWindow.left, cx);
        y = rcWindow.top + MulDiv(y - rcDialog.top, rcWindow.bottom - rcWindow.top, cy);
        if (!SetWindowPos(hWndDialog, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER))
            return E_FAIL;
    }
    return SendMessageW(hWndDialog, uMsg, c_wpPlaced, 0) ? S_OK : E_FAIL;
}
