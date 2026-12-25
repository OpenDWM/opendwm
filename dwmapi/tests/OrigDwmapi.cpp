// Manual loader of the original dwmapi.dll for differential tests; see OrigDwmapi.h.

#include "OrigDwmapi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef DWMAPI_ORIGINAL_DLL_PATH
#error DWMAPI_ORIGINAL_DLL_PATH must name the original dwmapi.dll (tests/CMakeLists.txt)
#endif

using OrigDwmapi::c_ImageBase;

namespace
{
    const ULONGLONG c_eaDllMainStartup = 0x7FF70F61130;    // _DllMainStartup, the PE entry point

    // Functions of KERNEL32 and ntdll with no observable effect outside this process.
    const char *const c_rgRealImports[] =
    {
        "GetCurrentProcess", "GetCurrentProcessId", "GetCurrentThread", "GetCurrentThreadId", "GetLastError",
        "SetLastError", "GetProcessHeap", "HeapAlloc", "HeapFree", "HeapReAlloc",
        "InitializeCriticalSection", "DeleteCriticalSection", "EnterCriticalSection", "LeaveCriticalSection",
        "GetSystemTimeAsFileTime", "GetTickCount", "QueryPerformanceCounter",
        "RtlInitializeGenericTable", "RtlInsertElementGenericTable", "RtlDeleteElementGenericTable",
        "RtlLookupElementGenericTable", "RtlNumberGenericTableElements", "RtlEnumerateGenericTableWithoutSplaying",
        "RtlInitUnicodeString", "RtlCaptureContext", "RtlLookupFunctionEntry", "RtlVirtualUnwind",
    };

    BYTE *s_pImage;         // the mapped image, or nullptr
    SIZE_T s_cbImage;
    bool s_fTried;
    bool s_fAttached;

    struct ImportSlot
    {
        char szDll[32];
        char szName[64];
        ULONGLONG *pSlot;
    };

    const int c_cMaxImports = 256;
    ImportSlot s_rgImports[c_cMaxImports];
    int s_cImports;
    BYTE *s_pStubCode;

    // ---- default fakes ----------------------------------------------------------------------------------------

    BOOL WINAPI FakeDisableThreadLibraryCalls(HMODULE)
    {
        return TRUE;
    }

    ULONG NTAPI FakeEtwEventRegister(LPCGUID, PVOID, PVOID, PREGHANDLE pRegHandle)
    {
        static REGHANDLE s_hLast = 0x0E7700;    // recognizable fake handles
        *pRegHandle = ++s_hLast;
        return ERROR_SUCCESS;
    }

    struct DefaultFake
    {
        const char *pszName;
        void *pfn;
    };
    const DefaultFake c_rgDefaultFakes[] =
    {
        {"DisableThreadLibraryCalls", (void *)&FakeDisableThreadLibraryCalls},
        {"EtwEventRegister", (void *)&FakeEtwEventRegister},
    };

    // ---- unmapped-import stubs: `mov rcx, index; mov rax, UnmappedImport; jmp rax` -----------------------------

    void UnmappedImport(ULONGLONG index)
    {
        printf("UNMAPPED_IMPORT %s!%s: the original called an import that no fake covers\n",
               s_rgImports[index].szDll, s_rgImports[index].szName);
        fflush(stdout);
        ExitProcess(3);
    }

    void *MakeStub(int index)
    {
        BYTE *p = s_pStubCode + index * 32;
        ULONGLONG uIndex = (ULONGLONG)index, uTarget = (ULONGLONG)&UnmappedImport;
        p[0] = 0x48; p[1] = 0xB9; memcpy(p + 2, &uIndex, 8);      // mov rcx, imm64
        p[10] = 0x48; p[11] = 0xB8; memcpy(p + 12, &uTarget, 8);  // mov rax, imm64
        p[20] = 0xFF; p[21] = 0xE0;                                // jmp rax
        return p;
    }

    bool IsRealImport(const char *pszDll, const char *pszName)
    {
        if (_stricmp(pszDll, "msvcrt.dll") == 0)
            return true;
        for (const char *psz : c_rgRealImports)
        {
            if (strcmp(psz, pszName) == 0)
                return true;
        }
        return false;
    }

    void *DefaultFakeFor(const char *pszName)
    {
        for (const DefaultFake &fake : c_rgDefaultFakes)
        {
            if (strcmp(fake.pszName, pszName) == 0)
                return fake.pfn;
        }
        return nullptr;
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
                    printf("OrigDwmapi: unexpected relocation type %u\n", pEntry[i] >> 12);
                    return false;
                }
            }
            p += pBlock->SizeOfBlock;
        }
        return true;
    }

    bool ResolveThunks(BYTE *pImage, const char *pszDll, const ULONGLONG *pName, ULONGLONG *pIat)
    {
        bool fRealDll = _stricmp(pszDll, "KERNEL32.dll") == 0 || _stricmp(pszDll, "ntdll.dll") == 0 ||
                        _stricmp(pszDll, "msvcrt.dll") == 0;
        HMODULE hModule = fRealDll ? LoadLibraryA(pszDll) : nullptr;
        for (; *pName; ++pName, ++pIat)
        {
            if (s_cImports == c_cMaxImports)
            {
                printf("OrigDwmapi: too many imports\n");
                return false;
            }
            int index = s_cImports++;
            ImportSlot &import = s_rgImports[index];
            strcpy_s(import.szDll, pszDll);
            import.pSlot = pIat;

            void *pfn = nullptr;
            if (IMAGE_SNAP_BY_ORDINAL64(*pName))
            {
                sprintf_s(import.szName, "#%u", (UINT)IMAGE_ORDINAL64(*pName));
            }
            else
            {
                const char *pszName = (const char *)((const IMAGE_IMPORT_BY_NAME *)(pImage + (DWORD)*pName))->Name;
                strcpy_s(import.szName, pszName);
                pfn = DefaultFakeFor(pszName);
                if (!pfn && hModule && IsRealImport(pszDll, pszName))
                    pfn = (void *)GetProcAddress(hModule, pszName);
            }
            *pIat = (ULONGLONG)(pfn ? pfn : MakeStub(index));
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
        const IMAGE_DATA_DIRECTORY &delay = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT];
        for (const IMAGE_DELAYLOAD_DESCRIPTOR *pDesc = (const IMAGE_DELAYLOAD_DESCRIPTOR *)(pImage + delay.VirtualAddress);
             pDesc->DllNameRVA; ++pDesc)
        {
            if (!ResolveThunks(pImage, (const char *)(pImage + pDesc->DllNameRVA),
                               (ULONGLONG *)(pImage + pDesc->ImportNameTableRVA),
                               (ULONGLONG *)(pImage + pDesc->ImportAddressTableRVA)))
                return false;
        }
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
        BYTE *pFile = ReadFileBytes(_CRT_WIDE(DWMAPI_ORIGINAL_DLL_PATH), &cbFile);
        if (!pFile)
        {
            printf("OrigDwmapi: cannot read %s\n", DWMAPI_ORIGINAL_DLL_PATH);
            return false;
        }
        const IMAGE_DOS_HEADER *pDos = (const IMAGE_DOS_HEADER *)pFile;
        const IMAGE_NT_HEADERS64 *pNtFile = (const IMAGE_NT_HEADERS64 *)(pFile + pDos->e_lfanew);
        if (pDos->e_magic != IMAGE_DOS_SIGNATURE || pNtFile->Signature != IMAGE_NT_SIGNATURE ||
            pNtFile->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
            pNtFile->OptionalHeader.ImageBase != c_ImageBase)
        {
            printf("OrigDwmapi: %s is not the expected x64 dwmapi.dll\n", DWMAPI_ORIGINAL_DLL_PATH);
            free(pFile);
            return false;
        }

        // At the preferred base the IDA addresses are the real ones; otherwise relocate.
        SIZE_T cbImage = pNtFile->OptionalHeader.SizeOfImage;
        BYTE *pImage = (BYTE *)VirtualAlloc((void *)c_ImageBase, cbImage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!pImage)
            pImage = (BYTE *)VirtualAlloc(nullptr, cbImage, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        s_pStubCode = (BYTE *)VirtualAlloc(nullptr, c_cMaxImports * 32, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!pImage || !s_pStubCode)
        {
            printf("OrigDwmapi: cannot reserve %Iu bytes\n", cbImage);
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
            printf("OrigDwmapi: mapping failed\n");
            VirtualFree(pImage, 0, MEM_RELEASE);
            return false;
        }

        s_pImage = pImage;
        s_cbImage = cbImage;
        return true;
    }

    typedef BOOL(WINAPI *PFN_DLLMAIN)(HINSTANCE, DWORD, LPVOID);
}

bool OrigDwmapi::Load()
{
    if (!s_fTried)
    {
        s_fTried = true;
        Map();
    }
    return s_pImage != nullptr;
}

bool OrigDwmapi::Attach()
{
    if (!Load())
        return false;
    if (!s_fAttached)
    {
        PFN_DLLMAIN pfnEntry = Function<PFN_DLLMAIN>(c_eaDllMainStartup);
        if (!pfnEntry(Image(), DLL_PROCESS_ATTACH, nullptr))
        {
            printf("OrigDwmapi: the entry point failed the process attach\n");
            return false;
        }
        s_fAttached = true;
    }
    return true;
}

bool OrigDwmapi::AttachForTests()
{
    static bool s_fDone;
    if (!Attach())
        return false;
    if (!s_fDone)
    {
        static const char *const s_rgKernel32[] = {
            "GetModuleHandleW", "GetProcAddress", "CloseHandle", "IsWow64Process", "CreateEventW", "OpenEventW",
            "WaitForSingleObject", "IsDebuggerPresent",
        };
        static const char *const s_rgNtdll[] = {
            "RtlCaptureStackBackTrace", "NtConnectPort", "NtRequestPort", "NtRequestWaitReplyPort", "NtCreateSection",
            "NtMapViewOfSection", "NtUnmapViewOfSection",
        };
        for (const char *pszName : s_rgKernel32)
        {
            if (!UseRealImport("KERNEL32.dll", pszName))
                return false;
        }
        for (const char *pszName : s_rgNtdll)
        {
            if (!UseRealImport("ntdll.dll", pszName))
                return false;
        }
        s_fDone = true;
    }
    return true;
}

void *OrigDwmapi::Address(ULONGLONG ea)
{
    if (!Load() || ea < c_ImageBase || ea - c_ImageBase >= s_cbImage)
        return nullptr;
    return s_pImage + (ea - c_ImageBase);
}

HMODULE OrigDwmapi::Image()
{
    return Load() ? (HMODULE)s_pImage : nullptr;
}

void *OrigDwmapi::Export(WORD ordinal)
{
    if (!Load())
        return nullptr;
    const IMAGE_NT_HEADERS64 *pNt =
        (const IMAGE_NT_HEADERS64 *)(s_pImage + ((const IMAGE_DOS_HEADER *)s_pImage)->e_lfanew);
    const IMAGE_DATA_DIRECTORY &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    const IMAGE_EXPORT_DIRECTORY *pExports = (const IMAGE_EXPORT_DIRECTORY *)(s_pImage + dir.VirtualAddress);
    if (ordinal < pExports->Base || ordinal - pExports->Base >= pExports->NumberOfFunctions)
        return nullptr;
    DWORD rva = ((const DWORD *)(s_pImage + pExports->AddressOfFunctions))[ordinal - pExports->Base];
    return rva ? s_pImage + rva : nullptr;
}

void *OrigDwmapi::SetImport(const char *pszDll, const char *pszName, void *pfn)
{
    if (!Load())
        return nullptr;
    for (int i = 0; i < s_cImports; ++i)
    {
        ImportSlot &import = s_rgImports[i];
        if (_stricmp(import.szDll, pszDll) == 0 && strcmp(import.szName, pszName) == 0)
        {
            DWORD dwOld;
            void *pfnOld = (void *)*import.pSlot;
            VirtualProtect(import.pSlot, sizeof(*import.pSlot), PAGE_READWRITE, &dwOld);
            *import.pSlot = (ULONGLONG)pfn;
            VirtualProtect(import.pSlot, sizeof(*import.pSlot), dwOld, &dwOld);
            return pfnOld;
        }
    }
    return nullptr;
}

bool OrigDwmapi::UseRealImport(const char *pszDll, const char *pszName)
{
    HMODULE hModule = LoadLibraryA(pszDll);
    void *pfn = hModule ? (void *)GetProcAddress(hModule, pszName) : nullptr;
    if (!pfn || !SetImport(pszDll, pszName, pfn))
    {
        printf("OrigDwmapi: no real import %s!%s\n", pszDll, pszName);
        return false;
    }
    return true;
}
