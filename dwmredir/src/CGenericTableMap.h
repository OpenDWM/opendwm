#pragma once

// docs/CGenericTableMap.md: ntdll's RTL_GENERIC_TABLE (a splay tree) keyed by the value at the start of each element. The
// table owns copies of the elements, allocated from the process heap. Its destructor empties it, which is why ~CMilWindowManager
// and ~AsyncFlushQueue look like they drain tables by hand: they are destroying members.

#include "WPF.h"

enum RTL_GENERIC_COMPARE_RESULTS
{
    GenericLessThan,
    GenericGreaterThan,
    GenericEqual,
};

struct _RTL_GENERIC_TABLE;

typedef RTL_GENERIC_COMPARE_RESULTS(NTAPI *PRTL_GENERIC_COMPARE_ROUTINE)(_RTL_GENERIC_TABLE *pTable, void *pFirst,
                                                                         void *pSecond);
typedef void *(NTAPI *PRTL_GENERIC_ALLOCATE_ROUTINE)(_RTL_GENERIC_TABLE *pTable, ULONG cb);
typedef void(NTAPI *PRTL_GENERIC_FREE_ROUTINE)(_RTL_GENERIC_TABLE *pTable, void *pv);

// ntddk.h's layout (0x48 bytes on x64).
typedef struct _RTL_GENERIC_TABLE
{
    void *TableRoot;
    LIST_ENTRY InsertOrderList;
    LIST_ENTRY *OrderedPointer;
    ULONG WhichOrderedElement;
    ULONG NumberGenericTableElements;
    PRTL_GENERIC_COMPARE_ROUTINE CompareRoutine;
    PRTL_GENERIC_ALLOCATE_ROUTINE AllocateRoutine;
    PRTL_GENERIC_FREE_ROUTINE FreeRoutine;
    void *TableContext;
} RTL_GENERIC_TABLE;
static_assert(sizeof(RTL_GENERIC_TABLE) == 0x48, "RTL_GENERIC_TABLE layout");

extern "C" {
void NTAPI RtlInitializeGenericTable(RTL_GENERIC_TABLE *pTable, PRTL_GENERIC_COMPARE_ROUTINE pfnCompare,
                                     PRTL_GENERIC_ALLOCATE_ROUTINE pfnAllocate, PRTL_GENERIC_FREE_ROUTINE pfnFree,
                                     void *pContext);
void *NTAPI RtlInsertElementGenericTable(RTL_GENERIC_TABLE *pTable, void *pBuffer, ULONG cbBuffer,
                                         BOOLEAN *pfNewElement);
BOOLEAN NTAPI RtlDeleteElementGenericTable(RTL_GENERIC_TABLE *pTable, void *pBuffer);
void *NTAPI RtlLookupElementGenericTable(RTL_GENERIC_TABLE *pTable, void *pBuffer);
void *NTAPI RtlEnumerateGenericTableWithoutSplaying(RTL_GENERIC_TABLE *pTable, void **ppRestartKey);
BOOLEAN NTAPI RtlIsGenericTableEmpty(RTL_GENERIC_TABLE *pTable);
}

template <typename Key, typename Element>
class CGenericTableMap
{
public:
    CGenericTableMap()
    {
        RtlInitializeGenericTable(&m_table, CompareTableData, AllocTableData, FreeTableData, nullptr);
    }

    ~CGenericTableMap()
    {
        for (;;)
        {
            void *pvRestart = nullptr;
            void *pElement = RtlEnumerateGenericTableWithoutSplaying(&m_table, &pvRestart);
            if (!pElement)
                break;
            RtlDeleteElementGenericTable(&m_table, pElement);
        }
    }

    // 0x7FF71981150 CGenericTableMap<HWND__ *,CMilWindowManager::HWND_WINDOW_CONTEXT_MAP_ENTRY>::CompareTableData
    // 0x7FF7198BCD0 CGenericTableMap<uint,AsyncFlushTableElement>::CompareTableData
    static RTL_GENERIC_COMPARE_RESULTS NTAPI CompareTableData(RTL_GENERIC_TABLE *, void *pFirst, void *pSecond)
    {
        Key first = *static_cast<Key *>(pFirst);
        Key second = *static_cast<Key *>(pSecond);
        if (first < second)
            return GenericLessThan;
        return first == second ? GenericEqual : GenericGreaterThan;
    }

    // 0x7FF719824A0 CGenericTableMap<HWND__ *,CMilWindowManager::HWND_WINDOW_CONTEXT_MAP_ENTRY>::AllocTableData
    static void *NTAPI AllocTableData(RTL_GENERIC_TABLE *, ULONG cb)
    {
        return WPF::g_pProcessHeap->Alloc(cb);
    }

    // 0x7FF71981D28 CGenericTableMap<uint,AsyncFlushTableElement>::FreeTableData
    static void NTAPI FreeTableData(RTL_GENERIC_TABLE *, void *pv)
    {
        WPF::g_pProcessHeap->Free(pv);
    }

    RTL_GENERIC_TABLE m_table;      // +0x00
};
