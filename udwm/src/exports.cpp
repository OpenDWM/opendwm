#include "CDesktopManager.h"
#include "Globals.h"
#include "dwmredir.h"

// The three ordinal exports dwm.exe calls (Globals.md section 1). All of them hold the DWM lock.

// The udwm <-> dwmredir interface version (DwmVersionCheck).
const UINT c_dwmVersion = 0x1EB79ED4;

// 0x7FF72FEA110: failures not reported by DwmClientStartup.
static const LONG c_rgIgnoreStartup[] = { HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED), (LONG)0x88980701 };

// 0x7FF72FB8DE0 DwmClientStartup
// Composition needs the licensing feature, else ERROR_NOT_SUPPORTED. A second start while an instance exists
// fails. BUG FIX (udwm.md §16.10): the original would create a second instance and leak the first.
HRESULT DwmClientStartup(const StartupInfo *pStartupInfo, CompositionInfo *pCompositionInfo)
{
    HRESULT hr = HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    CDesktopManager::s_csDwmInstance.Enter();
    if (g_pdmInstance)
    {
        hr = HRESULT_FROM_WIN32(ERROR_ALREADY_INITIALIZED);
    }
    else if (CDesktopManager::IsFeatureEnabled(DwmFeatureComposition))
    {
        hr = DwmVersionCheck(c_dwmVersion);
        if (FAILED(hr))
        {
            MilInstrumentationCheckHR(5, c_rgIgnoreStartup, ARRAYSIZE(c_rgIgnoreStartup), hr, 0x4C);
        }
        else
        {
            hr = CDesktopManager::Create(pStartupInfo, pCompositionInfo, &g_pdmInstance);
            if (FAILED(hr))
                MilInstrumentationCheckHR(5, c_rgIgnoreStartup, ARRAYSIZE(c_rgIgnoreStartup), hr, 0x4F);
        }
    }
    CDesktopManager::s_csDwmInstance.Leave();
    return hr;
}

// 0x7FF72FBFD10 DwmClientNotifyRedirectionShutdown
// Without an instance there is nothing to stop. BUG FIX (udwm.md §16.10): the original dereferences NULL.
HRESULT DwmClientNotifyRedirectionShutdown()
{
    CDesktopManager::s_csDwmInstance.Enter();
    HRESULT hr = g_pdmInstance ? g_pdmInstance->NotifyRedirectionShutdown() : S_OK;
    CDesktopManager::s_csDwmInstance.Leave();
    return hr;
}

// 0x7FF72FC002C DwmClientShutdown
HRESULT DwmClientShutdown()
{
    CDesktopManager::s_csDwmInstance.Enter();
    if (g_pdmInstance)
    {
        g_pdmInstance->Release();
        g_pdmInstance = nullptr;
    }
    CDesktopManager::s_csDwmInstance.Leave();
    return S_OK;
}
