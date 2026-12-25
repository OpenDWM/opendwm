// The built dwmcore.dll loaded for real: _DllMainStartup (process heap, CRT), DwmCoreDllMain (Startup, the shader
// blobs, ETW registration), a few exports, and the unload.

#include "Test.h"
#include <windows.h>

#ifndef DWMCORE_BUILT_DLL_PATH
#error DWMCORE_BUILT_DLL_PATH must name the built dwmcore.dll (tests/CMakeLists.txt)
#endif

TEST(Dll_LoadAndExports)
{
    HMODULE hModule = LoadLibraryExA(DWMCORE_BUILT_DLL_PATH, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    CHECK(hModule != nullptr);
    if (!hModule)
        return;

    typedef HRESULT (*PFNHWND)(HWND);
    PFNHWND pfnAttach = (PFNHWND)GetProcAddress(hModule, "MilVisualTarget_AttachToHwnd");
    PFNHWND pfnDetach = (PFNHWND)GetProcAddress(hModule, "MilVisualTarget_DetachFromHwnd");
    CHECK(pfnAttach && pfnDetach);
    if (pfnAttach && pfnDetach)
    {
        HWND hwnd = (HWND)(UINT_PTR)0x1234;
        CHECK_EQ(pfnAttach(hwnd), S_OK);
        CHECK_EQ(pfnAttach(hwnd), E_ACCESSDENIED);
        CHECK_EQ(pfnDetach(hwnd), S_OK);
        CHECK_EQ(pfnDetach(hwnd), E_INVALIDARG);
    }

    // The shader blobs the loaders lock are the DLL's own RT_RCDATA resources.
    HRSRC hResource = FindResourceW(hModule, MAKEINTRESOURCEW(2281), RT_RCDATA);
    CHECK(hResource != nullptr);

    CHECK(FreeLibrary(hModule));
}
