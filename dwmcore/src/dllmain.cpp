// DLL entry (Globals.md sections 1.1 and 1.2): the process heap around the CRT, then DwmCoreDllMain's startup and
// shutdown order.

#include "Startup.h"
#include "WPF.h"
#include "Instrumentation.h"
#include "Etw.h"

extern "C" {
// The CRT's DLL entry (msvcrt.lib): initializes the /GS cookie and the CRT, then calls DllMain.
BOOL WINAPI _DllMainCRTStartup(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved);
}

static int avalonutil_proc_attached;    // 0x7FF4E1890E0
static BOOL g_fAlwaysDetach;            // 0x7FF4E195340 (never set: detach work is skipped at process exit)

// 0x7FF4E107190 DwmCoreDllMain
BOOL DwmCoreDllMain(HINSTANCE hinstDLL, DWORD fdwReason)
{
    if (fdwReason == DLL_PROCESS_ATTACH)
    {
        g_DllInstance = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);

        HRESULT hr = g_csCompositionEngine.Init();
        UINT line = 96;
        if (SUCCEEDED(hr))
        {
            hr = Startup();
            line = 98;
            if (SUCCEEDED(hr))
            {
                hr = HwStartup();
                line = 99;
                if (SUCCEEDED(hr))
                {
                    McGenEventRegister(&Microsoft_Windows_Dwm_Core_Provider, McGenControlCallbackV2,
                                       &Microsoft_Windows_Dwm_Core_Provider_Context, &Microsoft_Windows_Dwm_CoreHandle);
                    McGenEventRegister(&Microsoft_Windows_DesktopWindowManager_Diag_Tracing_Provider,
                                       McGenControlCallbackV2,
                                       &Microsoft_Windows_DesktopWindowManager_Diag_Tracing_Provider_Context,
                                       &Microsoft_Windows_DesktopWindowManager_DiagHandle);
                    return TRUE;
                }
            }
        }
        DoStackCapture(hr, line);
        return FALSE;
    }

    if (fdwReason == DLL_PROCESS_DETACH)
    {
        McGenEventUnregister(&Microsoft_Windows_DesktopWindowManager_DiagHandle);
        McGenEventUnregister(&Microsoft_Windows_Dwm_CoreHandle);
        HwShutdown();
        Shutdown();
        g_csCompositionEngine.DeInit();
    }
    return TRUE;
}

// 0x7FF4E107184 DllMain
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved)
{
    UNREFERENCED_PARAMETER(lpReserved);
    return DwmCoreDllMain(hinstDLL, fdwReason);
}

// 0x7FF4E10700C _DllMainStartup
// The PE entry point (/ENTRY): the process heap exists before the CRT starts (static constructors allocate) and goes
// away after its atexit handlers. At process exit (lpReserved set) nothing is torn down.
extern "C" BOOL WINAPI _DllMainStartup(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved)
{
    if (fdwReason == DLL_PROCESS_DETACH)
    {
        if (!g_fAlwaysDetach && lpReserved)
            return TRUE;
        if (avalonutil_proc_attached <= 0)
            return FALSE;

        --avalonutil_proc_attached;
        BOOL fResult = _DllMainCRTStartup(hinstDLL, DLL_PROCESS_DETACH, lpReserved);
        if (FAILED(AvDestroyProcessHeap()))
            return FALSE;
        return fResult;
    }

    if (fdwReason == DLL_PROCESS_ATTACH)
    {
        ++avalonutil_proc_attached;
        if (FAILED(AvCreateProcessHeap()))
            return FALSE;
    }
    else if (fdwReason > DLL_THREAD_DETACH)
    {
        return TRUE;
    }
    return _DllMainCRTStartup(hinstDLL, fdwReason, lpReserved);
}
