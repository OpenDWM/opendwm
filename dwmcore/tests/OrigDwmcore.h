#pragma once

// The original dwmcore.dll mapped by hand for differential tests (docs/Plan.md, "Testing").
//
// Load() maps ../shared/dll/dwmcore/dwmcore.dll (or DWMCORE_ORIGINAL_DLL) into this process: headers and sections,
// base relocations when the preferred base 0x7FF4E0B0000 is taken, the .pdata function table (so SEH and stack walks
// work through original code), and the imports from this machine's system DLLs. The Windows 7-only imports
// (SfmDx*, DwmGetDxRgn, DwmHLSurf*, DwmGet*, DwmQueryCompositionId, DrvQueryAdapterPopulationUniqueness, GdiEntry13,
// D3DKMTGetPresentHistory) and anything imported by ordinal or missing here resolve to stubs that print
// "UNMAPPED_IMPORT <dll>!<name>" and end the process with exit code 3: the test strayed into code that needs Windows 7.
//
// DllMain does not run: the CRT, the static initializers and Startup() (registry settings, the D3D module loader,
// the display manager, the shader tables) are not initialized. Load() only creates the process heap object through
// the original AvCreateProcessHeap, so code that allocates through WPF::g_pProcessHeap works. Tests call pure
// functions and self-contained objects, and initialize any other global they need themselves.

#include <windows.h>

namespace OrigDwmcore
{
    const ULONGLONG c_ImageBase = 0x7FF4E0B0000;    // the IDA addresses in the docs are relative to this

    // Maps the original once; false (with a message) when the file is missing or cannot be mapped.
    bool Load();

    // The mapped address of an IDA address (0x7FF4E...), or of an export by name.
    void *Address(ULONGLONG ea);
    void *Export(const char *pszName);

    template <typename TFn>
    TFn Function(ULONGLONG ea)
    {
        return reinterpret_cast<TFn>(Address(ea));
    }
}
