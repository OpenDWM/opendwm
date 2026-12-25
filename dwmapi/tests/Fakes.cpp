// The ordered trace and import patching (Fakes.h). Copied from ../dwm/tests/Fakes.cpp.

#include "Fakes.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "OrigDwmapi.h"
#include "Test.h"
#include "platform/Platform.h"

namespace
{
    void MissingPlatformImport() {}

    const size_t c_cchTrace = 256 * 1024;

    char s_szTrace[c_cchTrace];
    char s_szFirst[c_cchTrace];
    size_t s_cchTrace;
    CRITICAL_SECTION s_cs;
    INIT_ONCE s_initOnce = INIT_ONCE_STATIC_INIT;

    BOOL CALLBACK InitLock(PINIT_ONCE, PVOID, PVOID *)
    {
        InitializeCriticalSection(&s_cs);
        return TRUE;
    }

    CRITICAL_SECTION *Lock()
    {
        InitOnceExecuteOnce(&s_initOnce, InitLock, nullptr, nullptr);
        return &s_cs;
    }

    void PatchSlot(void **ppSlot, void *pfn)
    {
        DWORD dwOld;
        VirtualProtect(ppSlot, sizeof(*ppSlot), PAGE_READWRITE, &dwOld);
        *ppSlot = pfn;
        VirtualProtect(ppSlot, sizeof(*ppSlot), dwOld, &dwOld);
    }

    // pszName is a name, or "#345" for an import by ordinal.
    void **FindSlot(BYTE *pBase, DWORD rvaNames, DWORD rvaSlots, const char *pszName)
    {
        ULONG_PTR *pName = reinterpret_cast<ULONG_PTR *>(pBase + rvaNames);
        void **ppSlot = reinterpret_cast<void **>(pBase + rvaSlots);
        for (; *pName; ++pName, ++ppSlot)
        {
            if (*pName & IMAGE_ORDINAL_FLAG64)
            {
                if (pszName[0] == '#' && (WORD)atoi(pszName + 1) == IMAGE_ORDINAL64(*pName))
                    return ppSlot;
            }
            else if (strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME *>(pBase + *pName)->Name, pszName) == 0)
            {
                return ppSlot;
            }
        }
        return nullptr;
    }

    void PrintFirstDifference(const char *pszA, const char *pszB)
    {
        size_t i = 0;
        while (pszA[i] && pszA[i] == pszB[i])
            ++i;
        while (i && pszA[i - 1] != '\n')
            --i;
        printf("  traces differ at:\n    orig: %.300s\n    ours: %.300s\n", pszA + i, pszB + i);
    }
}

void Fakes::Reset()
{
    EnterCriticalSection(Lock());
    s_cchTrace = 0;
    s_szTrace[0] = 0;
    LeaveCriticalSection(Lock());
}

void Fakes::Add(const char *pszFormat, ...)
{
    EnterCriticalSection(Lock());
    va_list args;
    va_start(args, pszFormat);
    int cch = vsnprintf(s_szTrace + s_cchTrace, c_cchTrace - s_cchTrace - 2, pszFormat, args);
    va_end(args);
    if (cch > 0)
    {
        s_cchTrace = strlen(s_szTrace);
        s_szTrace[s_cchTrace++] = '\n';
        s_szTrace[s_cchTrace] = 0;
    }
    LeaveCriticalSection(Lock());
}

const char *Fakes::Text()
{
    return s_szTrace;
}

void *Fakes::SetOwnImport(const char *pszName, void *pfn)
{
    BYTE *pBase = reinterpret_cast<BYTE *>(GetModuleHandleW(nullptr));
    IMAGE_NT_HEADERS *pNt = reinterpret_cast<IMAGE_NT_HEADERS *>(pBase + reinterpret_cast<IMAGE_DOS_HEADER *>(pBase)->e_lfanew);
    const IMAGE_DATA_DIRECTORY &dir = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (IMAGE_IMPORT_DESCRIPTOR *pImport = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(pBase + dir.VirtualAddress);
         pImport->Name; ++pImport)
    {
        if (void **ppSlot = FindSlot(pBase, pImport->OriginalFirstThunk, pImport->FirstThunk, pszName))
        {
            void *pfnOld = *ppSlot;
            PatchSlot(ppSlot, pfn);
            return pfnOld;
        }
    }

    const IMAGE_DATA_DIRECTORY &delay = pNt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT];
    if (delay.VirtualAddress)
    {
        for (IMAGE_DELAYLOAD_DESCRIPTOR *pDelay = reinterpret_cast<IMAGE_DELAYLOAD_DESCRIPTOR *>(pBase + delay.VirtualAddress);
             pDelay->DllNameRVA; ++pDelay)
        {
            if (void **ppSlot = FindSlot(pBase, pDelay->ImportNameTableRVA, pDelay->ImportAddressTableRVA, pszName))
            {
                void *pfnOld = *ppSlot;
                PatchSlot(ppSlot, pfn);
                return pfnOld;
            }
        }
    }

    // PORT10: an import the platform layer binds at runtime has no slot in the import table: its slot is the
    // platform layer's (src/platform/Bindings.inl). An unresolved slot is null; Scoped gets a stand-in for it and
    // restores null with it.
    if (void **ppSlot = Platform::SlotForTests(pszName))
    {
        void *pfnOld = *ppSlot;
        *ppSlot = pfn == reinterpret_cast<void *>(&MissingPlatformImport) ? nullptr : pfn;
        return pfnOld ? pfnOld : reinterpret_cast<void *>(&MissingPlatformImport);
    }
    return nullptr;
}

Fakes::Scoped::Scoped(const char *pszDll, const char *pszName, void *pfn) : m_pszDll(pszDll), m_pszName(pszName)
{
    m_pfnOrig = OrigDwmapi::SetImport(pszDll, pszName, pfn);
    m_pfnOwn = SetOwnImport(pszName, pfn);
    if (!m_pfnOrig || !m_pfnOwn)
    {
        printf("  no import %s!%s: orig %p, ours %p\n", pszDll, pszName, m_pfnOrig, m_pfnOwn);
        ++g_cFailures;
    }
}

Fakes::Scoped::~Scoped()
{
    if (m_pfnOrig)
        OrigDwmapi::SetImport(m_pszDll, m_pszName, m_pfnOrig);
    if (m_pfnOwn)
        SetOwnImport(m_pszName, m_pfnOwn);
}

bool Fakes::SameTrace(const char *pszTest, void (*fnOrig)(void *), void (*fnOurs)(void *), void *pv)
{
    Reset();
    fnOrig(pv);
    strcpy_s(s_szFirst, s_szTrace);
    Reset();
    fnOurs(pv);
    // DWMAPI_TRACE=1 prints each compared trace, to see what a test covers.
    char szTrace[4];
    if (GetEnvironmentVariableA("DWMAPI_TRACE", szTrace, sizeof(szTrace)))
        printf("---- %s\n%s", pszTest, s_szTrace);
    if (strcmp(s_szFirst, s_szTrace) == 0)
        return true;

    printf("  FAILED %s\n", pszTest);
    PrintFirstDifference(s_szFirst, s_szTrace);
    ++g_cFailures;
    return false;
}
