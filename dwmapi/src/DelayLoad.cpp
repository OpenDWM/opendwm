// The delay-load helper, in place of delayimp.lib. The original links an older helper than the current toolset's: it
// never raises an exception, and every failure goes to KERNEL32's DelayLoadFailureHook, whose result is the import.
// The current delayimp.lib would also add VirtualProtect, VirtualQuery and the CFG dispatch pointer.

#include <windows.h>

extern "C" IMAGE_DOS_HEADER __ImageBase;
extern "C" FARPROC WINAPI DelayLoadFailureHook(LPCSTR pszDllName, LPCSTR pszProcName);

// 0x7FF70F69584 __delayLoadHelper2
// Called by the linker's __tailMerge_* thunks on the first call through a delay-load IAT entry. The original's
// __pfnDliNotifyHook2 is never set, so its one notification is left out. A DLL that cannot be found leaves -1 in the
// descriptor's module slot, which makes the failure permanent; so does a missing export, because the hook's result
// stays in the IAT. Any other error, such as out of memory, is retried on the next call.
extern "C" FARPROC WINAPI __delayLoadHelper2(const IMAGE_DELAYLOAD_DESCRIPTOR *pidd, FARPROC *ppfnIATEntry)
{
    BYTE *pbImage = reinterpret_cast<BYTE *>(&__ImageBase);
    const HMODULE hmodFailed = reinterpret_cast<HMODULE>(static_cast<INT_PTR>(-1));

    LPCSTR pszDll = reinterpret_cast<LPCSTR>(pbImage + pidd->DllNameRVA);
    PVOID volatile *phmod = reinterpret_cast<PVOID volatile *>(pbImage + pidd->ModuleHandleRVA);
    FARPROC *pIat = reinterpret_cast<FARPROC *>(pbImage + pidd->ImportAddressTableRVA);
    const IMAGE_THUNK_DATA64 *pInt = reinterpret_cast<const IMAGE_THUNK_DATA64 *>(pbImage + pidd->ImportNameTableRVA);
    const IMAGE_THUNK_DATA64 *pThunk = pInt + static_cast<DWORD>(ppfnIATEntry - pIat);

    LPCSTR pszProc;
    if (IMAGE_SNAP_BY_ORDINAL64(pThunk->u1.Ordinal))
    {
        pszProc = MAKEINTRESOURCEA(IMAGE_ORDINAL64(pThunk->u1.Ordinal));
    }
    else
    {
        pszProc = reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>(pbImage + static_cast<DWORD>(pThunk->u1.AddressOfData))->Name;
    }

    HMODULE hmod = static_cast<HMODULE>(*phmod);
    if (hmod == nullptr)
    {
        hmod = LoadLibraryExA(pszDll, nullptr, 0);
        if (hmod != nullptr)
        {
            HMODULE hmodOther = static_cast<HMODULE>(InterlockedCompareExchangePointer(phmod, hmod, nullptr));
            if (hmodOther != nullptr)
            {
                FreeLibrary(hmod);
                hmod = hmodOther;
            }
        }
        else
        {
            DWORD dwError = GetLastError();
            if (dwError == ERROR_MOD_NOT_FOUND || dwError == ERROR_BAD_EXE_FORMAT)
            {
                HMODULE hmodOther = static_cast<HMODULE>(InterlockedCompareExchangePointer(phmod, hmodFailed, nullptr));
                hmod = hmodOther != nullptr ? hmodOther : hmodFailed;
            }
        }
    }

    FARPROC pfn = nullptr;
    bool fStore = false;
    if (hmod == hmodFailed)
    {
        fStore = true;
    }
    else if (hmod != nullptr)
    {
        pfn = GetProcAddress(hmod, pszProc);
        if (pfn != nullptr)
        {
            fStore = true;
        }
        else
        {
            DWORD dwError = GetLastError();
            fStore = dwError == ERROR_PROC_NOT_FOUND || dwError == ERROR_INVALID_ORDINAL;
        }
    }

    if (pfn == nullptr)
    {
        pfn = DelayLoadFailureHook(pszDll, pszProc);
    }
    if (fStore)
    {
        *ppfnIATEntry = pfn;
    }
    return pfn;
}
