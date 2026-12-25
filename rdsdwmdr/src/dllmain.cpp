// DLL entry (docs/Globals.md §7). msvcrt.lib's _DllMainCRTStartup runs the CRT's initialization, then this.

#include <windows.h>

// 0x180001888 DllMain
// The original registers and unregisters its WPP trace providers here; OpenDWM's rdsdwmdr has no traces.
extern "C" BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpReserved)
{
    UNREFERENCED_PARAMETER(hinstDLL);
    UNREFERENCED_PARAMETER(fdwReason);
    UNREFERENCED_PARAMETER(lpReserved);
    return TRUE;
}
