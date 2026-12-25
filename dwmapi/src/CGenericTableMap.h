#pragma once

// docs/CGenericTableMap.md: ntdll's RTL_GENERIC_TABLE (a splay tree) and the callbacks for one keyed by the value at the
// start of each element. The table owns copies of the elements, allocated from the process heap. Copied from
// ../dwm/src/CGenericTableMap.h; this binary instantiates it once, as CGenericTableMap<unsigned __int64, CDwmHwndData>
// (CDwmHwndData::s_dwmHwndDataMap, keyed by HWND).

#include "WPF.h"

struct _RTL_GENERIC_TABLE;

enum RTL_GENERIC_COMPARE_RESULTS
{
    GenericLessThan,
    GenericGreaterThan,
    GenericEqual,
};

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
ULONG NTAPI RtlNumberGenericTableElements(RTL_GENERIC_TABLE *pTable);
}

template <typename Key, typename Element>
class CGenericTableMap
{
public:
    // 0x7FF70F633A0 CGenericTableMap<unsigned __int64,CDwmHwndData>::CompareTableData
    static RTL_GENERIC_COMPARE_RESULTS NTAPI CompareTableData(RTL_GENERIC_TABLE *, void *pFirst, void *pSecond)
    {
        Key first = *static_cast<Key *>(pFirst);
        Key second = *static_cast<Key *>(pSecond);
        if (first < second)
            return GenericLessThan;
        return first == second ? GenericEqual : GenericGreaterThan;
    }

    // 0x7FF70F63658 CGenericTableMap<unsigned __int64,CDwmHwndData>::AllocTableData
    static void *NTAPI AllocTableData(RTL_GENERIC_TABLE *, ULONG cb)
    {
        return WPF::g_pProcessHeap->Alloc(cb);
    }

    // 0x7FF70F6360C CGenericTableMap<unsigned __int64,CDwmHwndData>::FreeTableData
    static void NTAPI FreeTableData(RTL_GENERIC_TABLE *, void *pv)
    {
        WPF::g_pProcessHeap->Free(pv);
    }

    static void Initialize(RTL_GENERIC_TABLE *pTable)
    {
        RtlInitializeGenericTable(pTable, CompareTableData, AllocTableData, FreeTableData, nullptr);
    }

    // An instance is the table itself (CDwmHwndData::s_dwmHwndDataMap). 0x7FF70F61ED8 is its static initializer.
    CGenericTableMap()
    {
        Initialize(&m_table);
    }

    // 0x7FF70F64110 (its atexit destructor): deletes the elements one by one, each time from the start.
    ~CGenericTableMap()
    {
        for (;;)
        {
            void *pvRestart = nullptr;
            void *pv = RtlEnumerateGenericTableWithoutSplaying(&m_table, &pvRestart);
            if (!pv)
                break;
            RtlDeleteElementGenericTable(&m_table, pv);
        }
    }

    RTL_GENERIC_TABLE *Table() { return &m_table; }

private:
    RTL_GENERIC_TABLE m_table;
};
