#include "Fakes.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Test.h"

namespace
{
    const size_t c_cchTrace = 8 * 1024 * 1024;

    char s_szTrace[c_cchTrace];
    size_t s_cchTrace;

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
}

void Fakes::Reset()
{
    s_cchTrace = 0;
    s_szTrace[0] = 0;
}

void Fakes::Add(const char *pszFormat, ...)
{
    va_list args;
    va_start(args, pszFormat);
    int cch = vsnprintf(s_szTrace + s_cchTrace, c_cchTrace - s_cchTrace - 2, pszFormat, args);
    va_end(args);
    if (cch > 0)
    {
        s_cchTrace += strlen(s_szTrace + s_cchTrace);
        s_szTrace[s_cchTrace++] = '\n';
        s_szTrace[s_cchTrace] = 0;
    }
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
    return nullptr;
}

Fakes::Scoped::Scoped(const char *pszDll, const char *pszName, void *pfn) : m_pszName(pszName)
{
    m_pfnOwn = SetOwnImport(pszName, pfn);
    if (!m_pfnOwn)
    {
        printf("  no import %s!%s\n", pszDll, pszName);
        ++g_cFailures;
    }
}

Fakes::Scoped::~Scoped()
{
    if (m_pfnOwn)
        SetOwnImport(m_pszName, m_pfnOwn);
}
