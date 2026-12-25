// The retired exports, on the built DLL and on the original. The export table is checked by
// tools/gen_portable_exports.py --dll, the resources by tools/extract_rsrc.py and the imports by
// ../tools/win10/audit_imports.py, ctest entries of their own.

#include <windows.h>

#include "Exports.h"
#include "OrigDwmapi.h"
#include "Test.h"

#ifndef DWMAPI_BUILT_DLL_PATH
#error DWMAPI_BUILT_DLL_PATH must name the built dwmapi.dll (tests/CMakeLists.txt)
#endif

namespace
{
    // Ordinal classes of the export table (docs/dwmapi.md section 2.1).
    // PORT10: in the portable table only the NONAME members keep their ordinals; the named ones (111 and 117
    // DwmAttach/DetachMilContent, 139 and 140 DwmGetGraphicsStream*) moved for 10240's NONAME entries
    // (tools/gen_portable_exports.py).
    const WORD c_rgRetiredCompositionDisabled[] = {109, 110, 112};
    const WORD c_rgRetiredNotImpl[] = {104, 108};

    // The retired bodies ignore their arguments; called with the most the public prototypes pass.
    typedef HRESULT(WINAPI *PFN_RETIRED)(void *, void *, void *, void *);
}

// The retired exports, on both sides: the built DLL and the original return the same constant (docs/dwmapi.md 2.2).
TEST(RetiredExports_MatchTheOriginal)
{
    CHECK(OrigDwmapi::Attach());
    HMODULE hDll = LoadLibraryW(_CRT_WIDE(DWMAPI_BUILT_DLL_PATH));
    CHECK(hDll != nullptr);
    if (!hDll)
        return;

    for (WORD ordinal : c_rgRetiredCompositionDisabled)
    {
        PFN_RETIRED pfnOrig = reinterpret_cast<PFN_RETIRED>(OrigDwmapi::Export(ordinal));
        HRESULT hrOrig = pfnOrig(nullptr, nullptr, nullptr, nullptr);
        CHECK_EQ(hrOrig, DWM_E_COMPOSITIONDISABLED);
        PFN_RETIRED pfnOurs = reinterpret_cast<PFN_RETIRED>(GetProcAddress(hDll, MAKEINTRESOURCEA(ordinal)));
        CHECK_EQ(pfnOurs(nullptr, nullptr, nullptr, nullptr), hrOrig);
    }
    for (WORD ordinal : c_rgRetiredNotImpl)
    {
        PFN_RETIRED pfnOrig = reinterpret_cast<PFN_RETIRED>(OrigDwmapi::Export(ordinal));
        HRESULT hrOrig = pfnOrig(nullptr, nullptr, nullptr, nullptr);
        CHECK_EQ(hrOrig, E_NOTIMPL);
        PFN_RETIRED pfnOurs = reinterpret_cast<PFN_RETIRED>(GetProcAddress(hDll, MAKEINTRESOURCEA(ordinal)));
        CHECK_EQ(pfnOurs(nullptr, nullptr, nullptr, nullptr), hrOrig);
    }

    // The same bodies, linked into this executable from dwmapi_core.
    CHECK_EQ(DwmGetGraphicsStreamClient(0, nullptr), DWM_E_COMPOSITIONDISABLED);
    CHECK_EQ(DwmpSetColorizationColor(), E_NOTIMPL);

    CHECK(FreeLibrary(hDll));
}
