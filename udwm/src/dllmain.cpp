// Globals.md section 2: DLL entry, process heap and ETW provider registration.

#include "Globals.h"
#include "WPF.h"
#include "UdwmEtw.h"

extern "C" {
ULONG NTAPI EtwEventRegister(LPCGUID ProviderId, PENABLECALLBACK EnableCallback, PVOID CallbackContext,
                             PREGHANDLE RegHandle);
ULONG NTAPI EtwEventUnregister(REGHANDLE RegHandle);

// The CRT's DLL entry (msvcrt.lib): initializes the /GS cookie and the CRT, then calls DllMain.
BOOL WINAPI _DllMainCRTStartup(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved);
}

HINSTANCE g_hInstance;

static int avalonutil_proc_attached;
static BOOL g_fAlwaysDetach;

// {98583AF0-FC93-4E71-96D5-9F8DA716C6B8} Microsoft-Windows-Dwm-Udwm (0x7FF72FE3EB8)
extern "C" const GUID Microsoft_Windows_Dwm_Udwm_Provider =
    { 0x98583AF0, 0xFC93, 0x4E71, { 0x96, 0xD5, 0x9F, 0x8D, 0xA7, 0x16, 0xC6, 0xB8 } };

// 0x7FF72FBA660 McGenControlCallbackV2
static void NTAPI McGenControlCallbackV2(LPCGUID SourceId, ULONG ControlCode, UCHAR Level, ULONGLONG MatchAnyKeyword,
                                         ULONGLONG MatchAllKeyword, PEVENT_FILTER_DESCRIPTOR FilterData,
                                         PVOID CallbackContext)
{
    UNREFERENCED_PARAMETER(SourceId);
    UNREFERENCED_PARAMETER(FilterData);

    MCGEN_TRACE_CONTEXT *pContext = (MCGEN_TRACE_CONTEXT *)CallbackContext;
    if (!pContext)
        return;

    switch (ControlCode)
    {
    case EVENT_CONTROL_CODE_ENABLE_PROVIDER:
        pContext->Level = Level;
        pContext->MatchAnyKeyword = MatchAnyKeyword;
        pContext->MatchAllKeyword = MatchAllKeyword;
        pContext->IsEnabled = 1;
        break;
    case EVENT_CONTROL_CODE_DISABLE_PROVIDER:
        pContext->IsEnabled = 0;
        pContext->Level = 0;
        pContext->MatchAnyKeyword = 0;
        pContext->MatchAllKeyword = 0;
        break;
    }
}

// 0x7FF72FBA618 McGenEventRegister
static ULONG McGenEventRegister(LPCGUID ProviderId, PENABLECALLBACK EnableCallback, PVOID CallbackContext,
                                PREGHANDLE RegHandle)
{
    if (*RegHandle)
        return ERROR_SUCCESS;
    return EtwEventRegister(ProviderId, EnableCallback, CallbackContext, RegHandle);
}

// 0x7FF72FD8FC0 McGenEventUnregister
static ULONG McGenEventUnregister(PREGHANDLE RegHandle)
{
    if (!*RegHandle)
        return ERROR_SUCCESS;
    ULONG status = EtwEventUnregister(*RegHandle);
    *RegHandle = 0;
    return status;
}

// 0x7FF72FBA5C4 DllMain
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved)
{
    UNREFERENCED_PARAMETER(lpReserved);

    if (fdwReason == DLL_PROCESS_ATTACH)
    {
        g_hInstance = hinstDLL;
        DisableThreadLibraryCalls(hinstDLL);
        McGenEventRegister(&Microsoft_Windows_Dwm_Udwm_Provider, McGenControlCallbackV2,
                           &Microsoft_Windows_Dwm_Udwm_Provider_Context, &Microsoft_Windows_Dwm_UdwmHandle);
    }
    else if (fdwReason == DLL_PROCESS_DETACH)
    {
        McGenEventUnregister(&Microsoft_Windows_Dwm_UdwmHandle);
    }
    return TRUE;
}

// 0x7FF72FBA444 _DllMainStartup
// The PE entry point (/ENTRY). The process heap must exist before the CRT runs the static initializers,
// and is destroyed after the CRT's atexit handlers. Process-termination detach does nothing.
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
