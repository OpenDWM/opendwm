#pragma once

// 10240's rdsdwmdr.dll mapped by hand for differential tests (docs/plan.md, "Testing"). Modelled on
// ../dwmapi/tests/OrigDwmapi.
//
// Load() maps ../shared/dll/win10_10240/rdsdwmdr/rdsdwmdr.dll (RDSDWMDR_ORIGINAL_DLL) into this process: headers and
// sections, base relocations when the preferred base 0x180000000 is taken, and the .pdata function table. Imports are
// resolved at load time, by function name (the original imports through API-set names, which this machine resolves
// too):
// - msvcrt, and the functions in c_rgRealImports (synchronization, threads, counters, CRT startup, regions, memory DCs
//   and DIB sections, DXGI) go to this machine's real functions;
// - the WPP tracing and WinStation calls go to default fakes in OrigRdsdwmdr.cpp: no provider is registered and no
//   connection property is found (the processor then keeps the properties it has);
// - everything else resolves to a stub that prints "UNMAPPED_IMPORT <dll>!<name>" and ends the process with exit code
//   3, until a test points it at a fake (SetImport).
// Attach() runs the original's entry point, _DllMainCRTStartup(image, DLL_PROCESS_ATTACH, NULL): the CRT's startup,
// g_Processor's initializer and DllMain.

#include <windows.h>

namespace OrigRdsdwmdr
{
    const ULONGLONG c_ImageBase = 0x180000000;      // the IDA addresses in the docs are relative to this

    // Maps the original once, then runs its process attach once; false (with a message) on failure.
    bool Attach();

    // The mapped address of an IDA address (0x18000....), or of an export by ordinal.
    void *Address(ULONGLONG ea);
    void *Export(WORD ordinal);

    // Points every import named pszName ("#2000" for gdi32's ordinal 2000) at pfn and returns what the first pointed at,
    // or nullptr if the original has no such import.
    void *SetImport(const char *pszName, void *pfn);
}
