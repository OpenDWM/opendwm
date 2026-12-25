#pragma once

// The original dwmapi.dll mapped by hand for differential tests (docs/plan.md, "Testing"). Modelled on
// ../dwm/tests/OrigDwm.
//
// Load() maps ../shared/dll/dwmapi/dwmapi.dll (or DWMAPI_ORIGINAL_DLL) into this process: headers and sections, base
// relocations when the preferred base 0x7FF70F60000 is taken, and the .pdata function table (so SEH and stack walks
// work through original code). Normal and delay-load imports are resolved at load time, so the original's delay helper
// never runs:
// - msvcrt.dll and the system functions in c_rgRealImports (heap, critical sections, generic tables, the /GS cookie's
//   inputs) go to this machine's real functions;
// - DisableThreadLibraryCalls and EtwEventRegister go to default fakes in OrigDwmapi.cpp: the image is not a loaded
//   module, and the original must not register its providers in this process;
// - everything else resolves to a stub that prints "UNMAPPED_IMPORT <dll>!<name>" and ends the process with exit code 3,
//   because the test has strayed into code that needs Windows 7 or that no fake covers.
// SetImport() replaces any import, at any time, so a test can record calls and inject failures.
//
// Attach() then runs the original's own entry point, _DllMainStartup(image, DLL_PROCESS_ATTACH, NULL), as the loader
// would: AvCreateProcessHeap, the /GS cookie, _CRT_INIT (the static constructors of g_PortClient, g_PortClientWithData
// and CDwmHwndData's statics) and DllMain.

#include <windows.h>
#include <evntprov.h>

namespace OrigDwmapi
{
    const ULONGLONG c_ImageBase = 0x7FF70F60000;    // the IDA addresses in the docs are relative to this

    // Maps the original once; false (with a message) when the file is missing or cannot be mapped.
    bool Load();

    // Load(), then the entry point's process attach, once. Returns the entry point's result (TRUE), or false.
    bool Attach();
    // Attach(), then the imports that layers 2 and 3 let through to this machine: the stack capture's lookups, the
    // event, wait and handle functions, and the LPC and section calls (FakeDwm serves the ports). Once.
    bool AttachForTests();

    // The mapped address of an IDA address (0x7FF70F6...), or of an export by ordinal.
    void *Address(ULONGLONG ea);
    void *Export(WORD ordinal);
    HMODULE Image();

    // Points an import at pfn and returns what it pointed at before, or nullptr if the original has no such import.
    // pszDll is compared without case. pszName is the imported name, or "#1554" for an import by ordinal.
    void *SetImport(const char *pszDll, const char *pszName, void *pfn);
    // Points an import at this machine's real function of that name (for the layers whose imports the tests let
    // through: LPC, sections, events). Returns false if either side is missing.
    bool UseRealImport(const char *pszDll, const char *pszName);

    template <typename TFn>
    TFn Function(ULONGLONG ea)
    {
        return reinterpret_cast<TFn>(Address(ea));
    }
}
