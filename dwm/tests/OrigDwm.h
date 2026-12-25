#pragma once

// The original dwm.exe mapped by hand for differential tests (docs/plan.md, "Testing").
//
// Load() maps ../shared/dll/dwm/dwm.exe (or DWM_ORIGINAL_EXE) into this process: headers and sections, base relocations
// when the preferred base 0x100000000 is taken, and the .pdata function table (so SEH and stack walks work through
// original code). Then it runs the C++ part of the original's __xc_a..__xc_z list, the constructors of CDwmAppHost's
// statics, but not the CRT's own entries (pre_c_init, pre_cpp_init, __CxxSetUnhandledExceptionFilter). WinMain does not
// run, and neither do the destructors: _onexit only returns its argument.
//
// Normal and delay-load imports are resolved the same way, at load time, so the original's delay helper never runs:
// - msvcrt.dll and the few system functions in c_rgRealImports go to this machine's real functions;
// - everything else resolves to a stub that prints "UNMAPPED_IMPORT <dll>!<name>" and ends the process with exit code 3,
//   because the test has strayed into code that needs Windows 7 or that no fake covers.
// SetImport() replaces any import, at any time, so a test can record calls and inject failures.

#include <windows.h>

namespace OrigDwm
{
    const ULONGLONG c_ImageBase = 0x100000000;    // the IDA addresses in the docs are relative to this

    // Maps the original once; false (with a message) when the file is missing or cannot be mapped.
    bool Load();

    // The mapped address of an IDA address (0x1000...).
    void *Address(ULONGLONG ea);

    // Points an import at pfn and returns what it pointed at before, or nullptr if the original has no such import.
    // pszDll is compared without case. pszName is the imported name, or "#118" for an import by ordinal.
    void *SetImport(const char *pszDll, const char *pszName, void *pfn);

    // Makes the function at ea jump to pfn, for what a layer's stub stands in for: the test sees the same call on both
    // sides. Overwrites c_cbDetour bytes, which it saves in pbSaved for RemoveDetour.
    const int c_cbDetour = 12;
    void SetDetour(ULONGLONG ea, void *pfn, BYTE *pbSaved);
    void RemoveDetour(ULONGLONG ea, const BYTE *pbSaved);

    // The same at any address, for a function of this executable.
    void SetDetourAt(void *pTarget, void *pfn, BYTE *pbSaved);
    void RemoveDetourAt(void *pTarget, const BYTE *pbSaved);

    template <typename TFn>
    TFn Function(ULONGLONG ea)
    {
        return reinterpret_cast<TFn>(Address(ea));
    }
}
