// Manual loader of the original dwmcore.dll for differential tests; see OrigDwmcore.h.

#include "OrigDwmcore.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef DWMCORE_ORIGINAL_DLL_PATH
#error DWMCORE_ORIGINAL_DLL_PATH must name the original dwmcore.dll (tests/CMakeLists.txt)
#endif

using OrigDwmcore::c_ImageBase;

namespace
{
    BYTE *s_pImage;         // the mapped image, or nullptr
    SIZE_T s_cbImage;
    bool s_fTried;

    // The imports that only exist (or only mean the same) on Windows 7. Imports by ordinal are always unmapped too:
    // GDI32 #1000..#1011 and USER32 #1553 are other functions on later Windows versions.
    const char *const c_rgWin7Only[] =
    {
        "SfmDxOpenSwapChain", "SfmDxQuerySwapChainBindingStatus", "SfmDxReleaseSwapChain",
        "SfmDxReportPendingBindingsToDwm", "SfmDxSetSwapChainBindingStatus", "SfmDxSetSwapChainStats",
        "GdiEntry13", "D3DKMTGetPresentHistory",
    };

    // ---- unmapped-import stubs: `mov rcx, index; mov rax, UnmappedImport; jmp rax` -----------------------------

    const int c_cchStubName = 96;
    const int c_cMaxStubs = 64;
    char s_rgStubNames[c_cMaxStubs][c_cchStubName];
    int s_cStubs;
    BYTE *s_pStubCode;

    void UnmappedImport(ULONGLONG index)
    {
        printf("UNMAPPED_IMPORT %s: the original dwmcore called an import that needs Windows 7\n",
               index < (ULONGLONG)s_cStubs ? s_rgStubNames[index] : "?");
        fflush(stdout);
        ExitProcess(3);
    }

    void *MakeStub(const char *pszDll, const char *pszName, WORD ordinal)
    {
        if (s_cStubs == c_cMaxStubs)
        {
            printf("OrigDwmcore: too many unmapped imports\n");
            return nullptr;
        }
        if (!s_pStubCode)
        {
            s_pStubCode = (BYTE *)VirtualAlloc(nullptr, c_cMaxStubs * 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (!s_pStubCode)
                return nullptr;
        }
        int index = s_cStubs++;
        if (pszName)
            _snprintf_s(s_rgStubNames[index], c_cchStubName, _TRUNCATE, "%s!%s", pszDll, pszName);
        else
            _snprintf_s(s_rgStubNames[index], c_cchStubName, _TRUNCATE, "%s!#%u", pszDll, ordinal);

        BYTE *p = s_pStubCode + index * 32;
        ULONGLONG uIndex = (ULONGLONG)index, uTarget = (ULONGLONG)&UnmappedImport;
        p[0] = 0x48; p[1] = 0xB9; memcpy(p + 2, &uIndex, 8);      // mov rcx, imm64
        p[10] = 0x48; p[11] = 0xB8; memcpy(p + 12, &uTarget, 8);  // mov rax, imm64
        p[20] = 0xFF; p[21] = 0xE0;                                // jmp rax
        return p;
    }

    bool IsWin7Only(const char *pszName)
    {
        for (const char *psz : c_rgWin7Only)
        {
            if (strcmp(psz, pszName) == 0)
                return true;
        }
        return false;
    }

    // ---- mapping ----------------------------------------------------------------------------------------------

    BYTE *ReadFileBytes(const wchar_t *pszPath, DWORD *pcb)
    {
        HANDLE hFile = CreateFileW(pszPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (hFile == INVALID_HANDLE_VALUE)
            return nullptr;
        DWORD cb = GetFileSize(hFile, nullptr), cbRead = 0;
        BYTE *pb = (BYTE *)malloc(cb);
        if (pb && (!ReadFile(hFile, pb, cb, &cbRead, nullptr) || cbRead != cb))
        {
            free(pb);
            pb = nullptr;
        }
        CloseHandle(hFile);
        *pcb = cb;
        return pb;
    }

    bool ApplyRelocations(BYTE *pImage, const IMAGE_NT_HEADERS64 *pNt, LONGLONG delta)
    {
        const IMAGE_DATA_DIRECTORY &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
        BYTE *p = pImage + dir.VirtualAddress, *pEnd = p + dir.Size;
        while (p < pEnd)
        {
            const IMAGE_BASE_RELOCATION *pBlock = (const IMAGE_BASE_RELOCATION *)p;
            if (pBlock->SizeOfBlock < sizeof(IMAGE_BASE_RELOCATION))
                return false;
            const WORD *pEntry = (const WORD *)(pBlock + 1);
            UINT cEntries = (pBlock->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(WORD);
            for (UINT i = 0; i < cEntries; ++i)
            {
                switch (pEntry[i] >> 12)
                {
                case IMAGE_REL_BASED_ABSOLUTE:
                    break;
                case IMAGE_REL_BASED_DIR64:
                    *(LONGLONG *)(pImage + pBlock->VirtualAddress + (pEntry[i] & 0xFFF)) += delta;
                    break;
                default:
                    printf("OrigDwmcore: unexpected relocation type %u\n", pEntry[i] >> 12);
                    return false;
                }
            }
            p += pBlock->SizeOfBlock;
        }
        return true;
    }

    bool ResolveThunks(BYTE *pImage, const char *pszDll, ULONGLONG *pName, ULONGLONG *pIat)
    {
        HMODULE hModule = LoadLibraryA(pszDll);
        for (; *pName; ++pName, ++pIat)
        {
            void *pfn = nullptr;
            if (IMAGE_SNAP_BY_ORDINAL64(*pName))
            {
                pfn = MakeStub(pszDll, nullptr, (WORD)IMAGE_ORDINAL64(*pName));
            }
            else
            {
                const char *pszName = (const char *)((const IMAGE_IMPORT_BY_NAME *)(pImage + (DWORD)*pName))->Name;
                if (hModule && !IsWin7Only(pszName))
                    pfn = (void *)GetProcAddress(hModule, pszName);
                if (!pfn)
                    pfn = MakeStub(pszDll, pszName, 0);
            }
            if (!pfn)
                return false;
            *pIat = (ULONGLONG)pfn;
        }
        return true;
    }

    bool ResolveImports(BYTE *pImage, const IMAGE_NT_HEADERS64 *pNt)
    {
        const IMAGE_DATA_DIRECTORY &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        for (const IMAGE_IMPORT_DESCRIPTOR *pDesc = (const IMAGE_IMPORT_DESCRIPTOR *)(pImage + dir.VirtualAddress);
             pDesc->Name; ++pDesc)
        {
            DWORD rvaNames = pDesc->OriginalFirstThunk ? pDesc->OriginalFirstThunk : pDesc->FirstThunk;
            if (!ResolveThunks(pImage, (const char *)(pImage + pDesc->Name), (ULONGLONG *)(pImage + rvaNames),
                               (ULONGLONG *)(pImage + pDesc->FirstThunk)))
                return false;
        }
        // Delay-load imports (ole32!CoGetObjectContext) resolve themselves through the original's
        // __delayLoadHelper2 and its LoadLibraryExA/GetProcAddress imports.
        return true;
    }

    DWORD SectionProtection(DWORD characteristics)
    {
        bool x = (characteristics & IMAGE_SCN_MEM_EXECUTE) != 0, w = (characteristics & IMAGE_SCN_MEM_WRITE) != 0;
        return x ? (w ? PAGE_EXECUTE_READWRITE : PAGE_EXECUTE_READ) : (w ? PAGE_READWRITE : PAGE_READONLY);
    }

    bool Map()
    {
        DWORD cbFile = 0;
        BYTE *pFile = ReadFileBytes(_CRT_WIDE(DWMCORE_ORIGINAL_DLL_PATH), &cbFile);
        if (!pFile)
        {
            printf("OrigDwmcore: cannot read %s\n", DWMCORE_ORIGINAL_DLL_PATH);
            return false;
        }
        const IMAGE_DOS_HEADER *pDos = (const IMAGE_DOS_HEADER *)pFile;
        const IMAGE_NT_HEADERS64 *pNtFile = (const IMAGE_NT_HEADERS64 *)(pFile + pDos->e_lfanew);
        if (pDos->e_magic != IMAGE_DOS_SIGNATURE || pNtFile->Signature != IMAGE_NT_SIGNATURE ||
            pNtFile->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            pNtFile->OptionalHeader.ImageBase != c_ImageBase)
        {
            printf("OrigDwmcore: %s is not the expected x64 dwmcore.dll\n", DWMCORE_ORIGINAL_DLL_PATH);
            free(pFile);
            return false;
        }

        // At the preferred base the IDA addresses are the real ones; otherwise relocate.
        SIZE_T cbImage = pNtFile->OptionalHeader.SizeOfImage;
        BYTE *pImage = (BYTE *)VirtualAlloc((void *)c_ImageBase, cbImage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!pImage)
            pImage = (BYTE *)VirtualAlloc(nullptr, cbImage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!pImage)
        {
            printf("OrigDwmcore: cannot reserve %Iu bytes\n", cbImage);
            free(pFile);
            return false;
        }

        memcpy(pImage, pFile, pNtFile->OptionalHeader.SizeOfHeaders);
        const IMAGE_NT_HEADERS64 *pNt = (const IMAGE_NT_HEADERS64 *)(pImage + pDos->e_lfanew);
        const IMAGE_SECTION_HEADER *pSections = IMAGE_FIRST_SECTION(pNt);
        for (WORD i = 0; i < pNt->FileHeader.NumberOfSections; ++i)
        {
            memcpy(pImage + pSections[i].VirtualAddress, pFile + pSections[i].PointerToRawData,
                   pSections[i].SizeOfRawData);
        }
        free(pFile);

        LONGLONG delta = (LONGLONG)((ULONGLONG)pImage - c_ImageBase);
        bool fOk = (delta == 0 || ApplyRelocations(pImage, pNt, delta)) && ResolveImports(pImage, pNt);

        if (fOk)
        {
            DWORD dwOld;
            VirtualProtect(pImage, pNt->OptionalHeader.SizeOfHeaders, PAGE_READONLY, &dwOld);
            for (WORD i = 0; i < pNt->FileHeader.NumberOfSections; ++i)
            {
                DWORD cb = pSections[i].Misc.VirtualSize > pSections[i].SizeOfRawData ? pSections[i].Misc.VirtualSize
                                                                                     : pSections[i].SizeOfRawData;
                VirtualProtect(pImage + pSections[i].VirtualAddress, cb, SectionProtection(pSections[i].Characteristics),
                               &dwOld);
            }
            FlushInstructionCache(GetCurrentProcess(), pImage, cbImage);

            const IMAGE_DATA_DIRECTORY &pdata = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
            fOk = RtlAddFunctionTable((PRUNTIME_FUNCTION)(pImage + pdata.VirtualAddress),
                                      pdata.Size / sizeof(RUNTIME_FUNCTION), (DWORD64)pImage) != FALSE;
        }
        if (!fOk)
        {
            printf("OrigDwmcore: mapping failed\n");
            VirtualFree(pImage, 0, MEM_RELEASE);
            return false;
        }

        s_pImage = pImage;
        s_cbImage = cbImage;

        // WPF::g_pProcessHeap (0x7FF4E189120) and g_hProcessHeap (0x7FF4E189138), as _DllMainStartup would.
        HRESULT hr = OrigDwmcore::Function<HRESULT (*)()>(0x7FF4E106120)();     // AvCreateProcessHeap
        if (FAILED(hr))
        {
            printf("OrigDwmcore: AvCreateProcessHeap failed (0x%08lX)\n", hr);
            return false;
        }

        // The CRT's static initializers that the geometry code depends on (Globals.md 5.3): 0x7FF4E106FAC/FCC/FEC set
        // the exact-arithmetic thresholds to 2^33 * 2^20 = 2^53.
        const ULONGLONG rgThresholds[] = {0x7FF4E189180, 0x7FF4E189188, 0x7FF4E189190};
        for (ULONGLONG ea : rgThresholds)
            *(double *)OrigDwmcore::Address(ea) = 9007199254740992.0;
        return true;
    }
}

bool OrigDwmcore::Load()
{
    if (!s_fTried)
    {
        s_fTried = true;
        Map();
    }
    return s_pImage != nullptr;
}

void *OrigDwmcore::Address(ULONGLONG ea)
{
    if (!Load() || ea < c_ImageBase || ea - c_ImageBase >= s_cbImage)
        return nullptr;
    return s_pImage + (ea - c_ImageBase);
}

void *OrigDwmcore::Export(const char *pszName)
{
    if (!Load())
        return nullptr;
    const IMAGE_NT_HEADERS64 *pNt = (const IMAGE_NT_HEADERS64 *)(s_pImage + ((const IMAGE_DOS_HEADER *)s_pImage)->e_lfanew);
    const IMAGE_DATA_DIRECTORY &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    const IMAGE_EXPORT_DIRECTORY *pExports = (const IMAGE_EXPORT_DIRECTORY *)(s_pImage + dir.VirtualAddress);
    const DWORD *pNames = (const DWORD *)(s_pImage + pExports->AddressOfNames);
    const WORD *pOrdinals = (const WORD *)(s_pImage + pExports->AddressOfNameOrdinals);
    const DWORD *pFunctions = (const DWORD *)(s_pImage + pExports->AddressOfFunctions);
    for (DWORD i = 0; i < pExports->NumberOfNames; ++i)
    {
        if (strcmp((const char *)(s_pImage + pNames[i]), pszName) == 0)
            return s_pImage + pFunctions[pOrdinals[i]];
    }
    return nullptr;
}
