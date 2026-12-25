#include "CDesktopManager.h"
#include "CTopLevelWindow.h"
#include "CTopLevelWindow3D.h"
#include "CWindowData.h"
#include "CWindowList.h"
#include "Globals.h"

// Globals.md section 10: hiding and restoring a window's visuals (Flip3D and live preview use them).

// 0x7FF72FD22D0 HideWindow
// The shell window always stays.
HRESULT HideWindow(CWindowData *pWindowData)
{
    HRESULT hr = S_OK;
    if (pWindowData->m_hwnd == CDesktopManager::s_pDesktopManagerInstance->m_pWindowList->m_hwndShell)
        return hr;
    if (pWindowData->m_pTopLevel)
    {
        hr = pWindowData->m_pTopLevel->ShowWindow(false);
        if (FAILED(hr))
        {
            MilTrace(hr, 0x11B);
            return hr;
        }
    }
    if (pWindowData->m_p3D)
    {
        hr = pWindowData->m_p3D->ShowWindow(false, false);
        if (FAILED(hr))
            MilTrace(hr, 0x11F);
    }
    return hr;
}

// 0x7FF72FD2364 RestoreWindow
void RestoreWindow(CWindowData *pWindowData)
{
    if (pWindowData->m_pTopLevel)
        pWindowData->m_pTopLevel->ShowWindow(pWindowData->IsVisible());
}
