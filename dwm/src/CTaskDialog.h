#pragma once

// docs/CTaskDialog.md: a task dialog on its own thread. The subclasses are the three dialogs of CDwmAppHost.

#include <windows.h>
#include <commctrl.h>

#include "CThreadHandle.h"

class CTaskDialog
{
public:
    CTaskDialog();

    void Deactivate();
    bool IsActive();
    HRESULT Activate(HINSTANCE hInstance);
    HRESULT GetExitCode(DWORD *pdwExitCode);

    // The order is the vtable's, 0x100015010.
    virtual void Cleanup();

protected:
    virtual DWORD ThreadProc() = 0;
    virtual const WCHAR *GetHelpLink() = 0;
    virtual const WCHAR *GetSqmTopic() = 0;
    virtual int GetLinkResourceID() = 0;
    virtual void OnTimer();

    void InitializeConfig(TASKDIALOGCONFIG *pConfig);

private:
    static DWORD RawThreadProc(void *pvParameter);
    static HRESULT CALLBACK TaskDialogCallback(HWND hWnd, UINT uNotification, WPARAM wParam, LPARAM lParam, LONG_PTR lpRefData);

public:
    HWND m_hWnd;                // +0x08 set by the dialog's thread, cleared by Deactivate
    HINSTANCE m_hInstance;      // +0x10
    CThreadHandle m_hThread;    // +0x18 a wait handle of CDwmAppHost while the shutdown or sysmem dialog runs
};
static_assert(sizeof(CTaskDialog) == 0x20, "CTaskDialog layout");
