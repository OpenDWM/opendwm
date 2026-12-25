// Loads a dwmapi.dll by path on the Windows 7 VM and reports what the loader said (docs/plan.md, layer 1): the proof that
// every import of a build resolves there (dwmapi_allimports.dll), and that a build attaches and detaches.
//
//   dwmapiload <dll path>
//
// Prints one line per step: LoadLibrary's result and error (126 a missing DLL, 127 a missing export, 182 a missing
// ordinal), the module's base, the retired exports #109 and #104 (constants on every build), #144, and FreeLibrary.
// Error dialogs are suppressed, so a failed load cannot block the VM. Exit code 0 when the DLL loaded and unloaded.
//
// Build (x64, from a VS developer prompt; the static CRT runs on Windows 7):
//   cl /O2 /MT /W4 dwmapiload.cpp /Fe:dwmapiload.exe
#include <windows.h>
#include <stdio.h>

typedef HRESULT(WINAPI *PFN_RETIRED)(void *, void *);
typedef HRESULT(WINAPI *PFN_ISCOMPOSITIONENABLED)(BOOL *);

int wmain(int argc, wchar_t **argv)
{
    if (argc != 2)
    {
        printf("usage: dwmapiload <dll path>\n");
        return 2;
    }
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);

    HMODULE hDll = LoadLibraryW(argv[1]);
    DWORD dwError = GetLastError();
    printf("LoadLibrary %ls: %s, error %lu, base %p\n", argv[1], hDll ? "loaded" : "FAILED", hDll ? 0 : dwError,
           (void *)hDll);
    if (!hDll)
        return 1;

    PFN_RETIRED pfn109 = (PFN_RETIRED)GetProcAddress(hDll, MAKEINTRESOURCEA(109));
    PFN_RETIRED pfn104 = (PFN_RETIRED)GetProcAddress(hDll, MAKEINTRESOURCEA(104));
    PFN_ISCOMPOSITIONENABLED pfn144 = (PFN_ISCOMPOSITIONENABLED)GetProcAddress(hDll, MAKEINTRESOURCEA(144));
    printf("#109 %s 0x%08lX\n", pfn109 ? "->" : "missing", pfn109 ? (ULONG)pfn109(nullptr, nullptr) : 0);
    printf("#104 %s 0x%08lX\n", pfn104 ? "->" : "missing", pfn104 ? (ULONG)pfn104(nullptr, nullptr) : 0);
    BOOL fEnabled = 2;
    printf("#144 %s 0x%08lX enabled %d\n", pfn144 ? "->" : "missing", pfn144 ? (ULONG)pfn144(&fEnabled) : 0, fEnabled);

    BOOL fFreed = FreeLibrary(hDll);
    printf("FreeLibrary: %s\n", fFreed ? "ok" : "FAILED");
    return fFreed ? 0 : 1;
}
