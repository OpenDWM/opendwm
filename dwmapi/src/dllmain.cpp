// DLL entry (docs/Globals.md sections 1.1 and 1.2, docs/dwmapi.md section 3.7): the process heap around the CRT, then
// DllMain. Nothing here connects, loads or blocks: it all runs under the caller's loader lock.

#include "Etw.h"
#include "Globals.h"
#include "Instrumentation.h"
#include "WPF.h"

extern "C" {
// The CRT's DLL entry (msvcrt.lib): initializes the /GS cookie and the CRT (_CRT_INIT: the static constructors, which
// build g_PortClient, g_PortClientWithData and CDwmHwndData's statics), then calls DllMain.
BOOL WINAPI _DllMainCRTStartup(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved);
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved);
BOOL WINAPI _DllMainStartup(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved);
}

static int avalonutil_proc_attached;    // 0x7FF70F6E160
static BOOL g_fAlwaysDetach;            // 0x7FF70F6E7B0 (never set: detach work is skipped at process exit)

// 0x7FF70F61B10 DllMain
// The process detach does not look at lpReserved: _DllMainStartup has already filtered process exit out.
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved)
{
    UNREFERENCED_PARAMETER(lpReserved);
    if (fdwReason == DLL_PROCESS_DETACH)
    {
        McGenEventUnregister(&Microsoft_Windows_Dwm_ApiHandle);
        McGenEventUnregister(&Microsoft_Windows_Shell_CoreHandle);
    }
    else if (fdwReason == DLL_PROCESS_ATTACH)
    {
        g_hDwmApiInstance = hinstDLL;
        MilDisableInstrumentationBreaks();
        DisableThreadLibraryCalls(hinstDLL);
        McGenEventRegister(&Microsoft_Windows_Dwm_Api_Provider, McGenControlCallbackV2,
                           &Microsoft_Windows_Dwm_Api_Provider_Context, &Microsoft_Windows_Dwm_ApiHandle);
        McGenEventRegister(&Microsoft_Windows_Shell_Core_Provider, McGenControlCallbackV2,
                           &Microsoft_Windows_Shell_Core_Provider_Context, &Microsoft_Windows_Shell_CoreHandle);
    }
    return TRUE;
}

// 0x7FF70F61130 _DllMainStartup
// The PE entry point (/ENTRY), avalonutil's: the process heap exists before the CRT starts (static constructors
// allocate) and goes away after its atexit handlers. At process exit (lpReserved set) nothing is torn down, so neither
// DllMain nor the CRT sees the detach. Reasons above DLL_THREAD_DETACH return TRUE without the CRT.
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
