// PORT10: the later builds' exports (10240's, 19041's) that the portable dwmapi.dll has no implementation for
// (docs/win10-plan.md, Phase 2: our dwmapi may replace theirs). The list is Stubs.inl, generated with the export table
// (dwmapi_portable.def) by tools/gen_portable_exports.py. A stub never blocks and never touches the DWM: it fails with
// a documented code.
//
//   HRESULT      E_NOTIMPL. Every later-build-only Dwm*/Dwmp* export returns an HRESULT (their 10240 and 19041
//                pseudocode).
//                The arguments are not read: x64 callers clean up their own stack, so one body fits every signature.
//   CANUNLOAD    DllCanUnloadNow: S_FALSE (the DLL stays loaded).
//   CLASSOBJECT  DllGetClassObject: *ppv = nullptr, CLASS_E_CLASSNOTAVAILABLE.
//
// What the stubs stand for, and the plan for each: docs/dwmapi-stubs-plan.md.
//
// /OPT:NOICF (src/CMakeLists.txt) keeps every stub at its own address.

#include <windows.h>

#define DWMAPI_STUB_HRESULT(name)                                                                                     \
    extern "C" HRESULT WINAPI DwmpStub_##name() { return E_NOTIMPL; }
#define DWMAPI_STUB_CANUNLOAD(name)                                                                                   \
    extern "C" HRESULT WINAPI DwmpStub_##name() { return S_FALSE; }
#define DWMAPI_STUB_CLASSOBJECT(name)                                                                                 \
    extern "C" HRESULT WINAPI DwmpStub_##name(REFCLSID, REFIID, void **ppv)                                         \
    {                                                                                                                 \
        if (ppv)                                                                                                      \
            *ppv = nullptr;                                                                                           \
        return CLASS_E_CLASSNOTAVAILABLE;                                                                             \
    }

#define DWMAPI_STUB(name, kind) DWMAPI_STUB_##kind(name)
#include "platform/Stubs.inl"
#undef DWMAPI_STUB
