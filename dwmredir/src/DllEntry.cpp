// The DLL's entry. Not in dwmredir_core: the host tests have their own entry.

#include <windows.h>

#include "Etw.h"
#include "Globals.h"
#include "WPF.h"

// The CRT's DLL entry (msvcrt.lib): initializes the /GS cookie and the CRT, then calls DllMain.
extern "C" BOOL WINAPI _DllMainCRTStartup(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved);

namespace
{
    int avalonutil_proc_attached;       // 0x7FF7199C050
    bool g_fAlwaysDetach;               // 0x7FF7199F400, never set
}

// 0x7FF71987254 _DllMainStartup
// The PE entry point (/ENTRY). The process heap must exist before the CRT runs the static initializers, and is
// destroyed after the CRT's atexit handlers. Process-termination detach does nothing.
extern "C" BOOL WINAPI _DllMainStartup(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved)
{
    switch (fdwReason)
    {
    case DLL_PROCESS_ATTACH:
        ++avalonutil_proc_attached;
        if (FAILED(AvCreateProcessHeap()))
            return FALSE;
        return _DllMainCRTStartup(hinstDLL, fdwReason, lpReserved);

    case DLL_PROCESS_DETACH:
    {
        if (!g_fAlwaysDetach && lpReserved)
            return TRUE;
        if (avalonutil_proc_attached <= 0)
            return FALSE;
        --avalonutil_proc_attached;
        BOOL fResult = _DllMainCRTStartup(hinstDLL, fdwReason, lpReserved);
        if (FAILED(AvDestroyProcessHeap()))
            return FALSE;
        return fResult;
    }

    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
        return _DllMainCRTStartup(hinstDLL, fdwReason, lpReserved);

    default:
        return TRUE;
    }
}

// 0x7FF719873D4 DllMain
extern "C" BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID)
{
    if (fdwReason == DLL_PROCESS_ATTACH)
    {
        g_hInstance = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);
        McGenEventRegister(&Microsoft_Windows_Dwm_Redir_Provider, McGenControlCallbackV2,
                           &Microsoft_Windows_Dwm_Redir_Provider_Context, &Microsoft_Windows_Dwm_RedirHandle);
    }
    else if (fdwReason == DLL_PROCESS_DETACH)
    {
        McGenEventUnregister(&Microsoft_Windows_Dwm_RedirHandle);
    }
    return TRUE;
}
