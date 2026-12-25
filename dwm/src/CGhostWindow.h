#pragma once

// docs/CGhostWindow.md: the window that stands in for a hung one, on the ghost thread of the hung window's desktop.

#include <windows.h>
#include <dwmapi.h>

#include "CCountedObject.h"

class CGhostProcess;

enum GHOSTSTATE
{
    GhostNotCreated = 0,    // (guess: names)
    GhostCreating = 1,
    GhostActive = 2,
    GhostDestroying = 3,
    GhostDestroyed = 4,
};

// What CGhostProcess::ShowWerDlg is asked for (guess: names).
enum WERDLGSHOW
{
    WerDlgHide = 0,
    WerDlgShow = 1,
    WerDlgShowAndReport = 2,
    WerDlgTransfer = 3,
};

class CGhostWindow : public CCountedObject
{
public:
    CGhostWindow(HWND hWndHung, CGhostProcess *pProcess);
    ~CGhostWindow() override;

    BOOL CreateGhostWindow();
    BOOL DestroyGhostWindow();
    GHOSTSTATE GetState() const;
    HWND GetGhostHwnd();

    static LRESULT CALLBACK s_GhostWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

protected:
    // The order is the vtable's, 0x100015168, after the destructor.
    virtual BOOL RegisterGhost(HWND hWndGhost, HWND hWndHung);
    virtual BOOL HandleButtonOrKeyDown(UINT uMsg, WPARAM wParam, LPARAM lParam);
    virtual BOOL HandleActivate(WORD wState, HWND hWndOther);
    virtual BOOL HandleClose();

    BOOL AddGhostToProcess();
    HRESULT ShowErrorReportingDlg(WERDLGSHOW show);
    BOOL IsErrorReportingDlgVisible();
    BOOL FrostBitmap();

    CGhostProcess *m_pProcess;      // +0x10 holds a reference
    int m_nType;                    // +0x18 1 ghost, 2 crash frost, 3 sibling frost
    GHOSTSTATE m_state;             // +0x1C
    BOOL m_fInProcess;              // +0x20 counted by CGhostProcess::AddGhostWindow
    HWND m_hWndHung;                // +0x28

private:
    LRESULT GhostWndProcWorker(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
    GHOSTSTATE SetState(GHOSTSTATE state);
    void CleanupGhost();
    BOOL RemoveGhostFromProcess();
    void PaintGhost(HDC hdc, const RECT *prcPaint);
    BOOL GetHungWindowStuff();
    BOOL OnWerDlgMsg(WPARAM wParam, LPARAM lParam);
    BOOL UpdateThumbnailRect();
    BOOL AddWarningText();
    HRESULT ShowTerminateDlg();
    LRESULT TerminateDlgProcWorker(HWND hWnd, UINT uMsg, WPARAM wParam);

    static INT_PTR CALLBACK s_TerminateDlgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

    HWND m_hWndGhost;               // +0x30
    DWORD m_dwGhostThreadId;        // +0x38
    HWND m_hWndTerminateDlg;        // +0x40
    WINDOWINFO m_hungInfo;          // +0x48 of the hung window, when the ghost was created
    HBITMAP m_hBitmap;              // +0x88 the hung window's image, when there is no thumbnail
    HTHUMBNAIL m_hThumbnail;        // +0x90
    BOOL m_fThumbnailRectPending;   // +0x98
    UINT_PTR m_uFadeTimer;          // +0xA0
    BYTE m_bOpacity;                // +0xA8
    int m_cxBitmap;                 // +0xAC
    int m_cyBitmap;                 // +0xB0
    HICON m_hIconSmall;             // +0xB8
    HICON m_hIconBig;               // +0xC0
    BOOL m_fCanClose;               // +0xC8 the hung window's close button is available
    BOOL m_fStartButton;            // +0xCC
    BOOL m_fTray;                   // +0xD0
    BOOL m_fFrosted;                // +0xD4
    BOOL m_fInSizeMove;             // +0xD8
    BOOL m_fMinimized;              // +0xDC
    BOOL m_fWarningAdded;           // +0xE0
};
static_assert(sizeof(CGhostWindow) == 0xE8, "CGhostWindow layout");
