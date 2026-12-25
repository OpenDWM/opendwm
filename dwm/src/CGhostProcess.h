#pragma once

// docs/CGhostProcess.md: what the ghosts of one process share: the WER dialog and the frosted siblings.

#include "CDynamicCountedObjectArray.h"
#include "CGhostWindow.h"
#include "CLock.h"

class CGhostProcess : public CCountedObject
{
public:
    explicit CGhostProcess(DWORD dwProcessId);
    ~CGhostProcess() override;

    BOOL IsValid();
    DWORD GetProcessId() const { return m_dwProcessId; }
    BOOL IsInWerDlgChange() const { return m_fInWerDlgChange; }

    LONG AddGhostWindow(CGhostWindow *pGhost);
    LONG RemoveGhostWindow(CGhostWindow *pGhost);
    BOOL NotifyHideGhost(CGhostWindow *pGhost);
    BOOL SetErrorReportingHwnd(HWND hWnd);
    BOOL MarkAsCrashedProcess(HWND hWnd);
    BOOL CallReportHang(HWND hWnd);
    BOOL FrostSiblings();
    BOOL UnfrostSiblings();
    HRESULT ShowWerDlg(CGhostWindow *pGhost, WERDLGSHOW show);
    BOOL IsWerDlgVisible();
    BOOL HasErrorReportingStarted();
    BOOL FlashWerDlg();
    BOOL EndProcess(HWND hWnd);
    BOOL HandleWerDlgMsg(WPARAM wParam, LPARAM lParam);

private:
    BOOL IsCurrentWerDlgOwner(CGhostWindow *pGhost);
    BOOL DestroySiblingFrostWindows();
    BOOL ReleaseCurrentWerDlgOwner();
    BOOL SetCurrentWerDlgOwner(CGhostWindow *pGhost);
    HRESULT IsCurrentWerDlgOwnerValid(HWND *phWndOwner);
    HRESULT WerDlg_SetWindowOwner(HWND hWndOwner);
    HRESULT WerDlg_ShowWindow(BOOL fShow);
    HRESULT WerDlg_PositionWindow();
    HRESULT SetWerDlgOwnerHwnd(HWND hWndOwner);
    BOOL CancelHangReporting();
    BOOL ShowAndPositionWerDlg(BOOL fShow, BOOL fPosition);
    BOOL CreateSiblingFrostWindow(HWND hWnd);

    static BOOL CALLBACK s_FrostSiblingsEnumProc(HWND hWnd, LPARAM lParam);
    static BOOL CALLBACK s_FindWerDlgOwnerEnumProc(HWND hWnd, LPARAM lParam);

    CLock m_lock;                       // +0x10
    DWORD m_dwProcessId;                // +0x38
    volatile LONG m_cGhosts;            // +0x3C
    BOOL m_fEnding;                     // +0x40 crashed, or being ended
    BOOL m_fSiblingsFrosted;            // +0x44
    CDynamicCountedObjectArray m_rgSiblings;    // +0x48
    CGhostWindow *m_pWerDlgOwner;       // +0x68 holds a reference
    BOOL m_fHangReported;               // +0x70
    BOOL m_fWerDlgHidden;               // +0x74
    BOOL m_fReportingStarted;           // +0x78
    BOOL m_fReportingDone;              // +0x7C
    HWND m_hWndWerDlg;                  // +0x80
    BOOL m_fInWerDlgChange;             // +0x88
};
static_assert(sizeof(CGhostProcess) == 0x90, "CGhostProcess layout");
