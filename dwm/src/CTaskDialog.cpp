#include "CTaskDialog.h"

#include "Globals.h"
#include "Instrumentation.h"

// 0x100006114 CTaskDialog::CTaskDialog
CTaskDialog::CTaskDialog() : m_hWnd(nullptr)
{
}

// 0x100003A94 CTaskDialog::Deactivate
void CTaskDialog::Deactivate()
{
    if (IsActive())
    {
        PostMessageW(m_hWnd, WM_CLOSE, 0, 0);
        m_hWnd = nullptr;
    }
}

// 0x100003AC0 CTaskDialog::IsActive
bool CTaskDialog::IsActive()
{
    DWORD dwExitCode;
    if (m_hThread.IsValid() && SUCCEEDED(GetExitCode(&dwExitCode)))
        return dwExitCode == STILL_ACTIVE;
    return false;
}

// 0x10000E784 CTaskDialog::OnTimer
void CTaskDialog::OnTimer()
{
}

// 0x10000F5BC CTaskDialog::TaskDialogCallback
HRESULT CALLBACK CTaskDialog::TaskDialogCallback(HWND hWnd, UINT uNotification, WPARAM, LPARAM, LONG_PTR lpRefData)
{
    CTaskDialog *pThis = reinterpret_cast<CTaskDialog *>(lpRefData);
    switch (uNotification)
    {
    case TDN_CREATED:
        pThis->m_hWnd = hWnd;
        SetWindowPos(hWnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_HIDEWINDOW);
        SetWindowPos(hWnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_SHOWWINDOW);
        break;

    case TDN_HYPERLINK_CLICKED:
    {
        const WCHAR *pszTopic = pThis->GetSqmTopic();
        InvokeHelpTopic(pThis->GetHelpLink(), pszTopic);
        break;
    }

    case TDN_TIMER:
        pThis->OnTimer();
        break;
    }
    return S_OK;
}

// 0x10000F670 CTaskDialog::InitializeConfig
void CTaskDialog::InitializeConfig(TASKDIALOGCONFIG *pConfig)
{
    pConfig->hwndParent = nullptr;
    pConfig->cbSize = sizeof(TASKDIALOGCONFIG);
    pConfig->hInstance = m_hInstance;
    pConfig->pszWindowTitle = MAKEINTRESOURCEW(1100);
    pConfig->dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION;
    WORD wLink = static_cast<WORD>(GetLinkResourceID());
    pConfig->lpCallbackData = reinterpret_cast<LONG_PTR>(this);
    pConfig->pfCallback = TaskDialogCallback;
    pConfig->pszFooter = MAKEINTRESOURCEW(wLink);
}

// 0x10000F6DC CTaskDialog::RawThreadProc
DWORD CTaskDialog::RawThreadProc(void *pvParameter)
{
    return static_cast<CTaskDialog *>(pvParameter)->ThreadProc();
}

// 0x10000F6EC CTaskDialog::Activate
// The original has CDwmAppHost::s_hInstance built in, which is what every caller passes.
HRESULT CTaskDialog::Activate(HINSTANCE hInstance)
{
    HRESULT hr = S_OK;
    if (!IsActive())
    {
        m_hInstance = hInstance;
        // BUG FIX (dwm.md section 10.6): the original clears the field, which leaks the disabled dialog's last thread.
        m_hThread.Close();
        hr = m_hThread.Create(RawThreadProc, this);
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, nullptr, 0, hr, 0xA2);
    }
    return hr;
}

// 0x10000F760 CTaskDialog::GetExitCode
HRESULT CTaskDialog::GetExitCode(DWORD *pdwExitCode)
{
    SetLastError(0);
    if (GetExitCodeThread(m_hThread.Get(), pdwExitCode))
        return S_OK;

    HRESULT hr = HrFromLastError();
    MilInstrumentationCheckHR(5, nullptr, 0, hr, 0xD9);
    return hr;
}

// 0x10000F7E0 CTaskDialog::Cleanup
void CTaskDialog::Cleanup()
{
    Deactivate();
}
