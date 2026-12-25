#pragma once

// docs/CGenericTableMap.md: the callbacks for ntdll's RTL_GENERIC_TABLE (a splay tree), for tables keyed by the Key at
// the start of each record. The table owns copies of the records, allocated from the process heap.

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
BOOLEAN NTAPI RtlIsGenericTableEmpty(RTL_GENERIC_TABLE *pTable);
}

// The binary keeps one body per key type (COMDAT folding), under whichever instance the linker kept.
template <typename Key, typename Record>
class CGenericTableMap
{
public:
    // 0x7FF4E112FA8 CGenericTableMap<ulong,CPresentHistory::TokenToWindowRecord>::CompareTableData (ULONG keys)
    // 0x7FF4E0B4404 CGenericTableMap<unsigned __int64,CWindowManager::SPRITEENTRY>::CompareTableData (UINT64 keys)
    // Unsigned keys.
    static RTL_GENERIC_COMPARE_RESULTS NTAPI CompareTableData(RTL_GENERIC_TABLE *pTable, void *pFirst, void *pSecond)
    {
        UNREFERENCED_PARAMETER(pTable);
        Key first = *(const Key *)pFirst;
        Key second = *(const Key *)pSecond;
        if (first < second)
            return GenericLessThan;
        return first == second ? GenericEqual : GenericGreaterThan;
    }

    // 0x7FF4E0E1F64 CGenericTableMap<unsigned __int64,CLogicalSurfaceHandleMap::LSEENTRY>::AllocTableData (shared)
    static void *NTAPI AllocTableData(RTL_GENERIC_TABLE *pTable, ULONG cb)
    {
        UNREFERENCED_PARAMETER(pTable);
        return WPF::g_pProcessHeap->Alloc(cb);
    }

    // 0x7FF4E0F0880 CGenericTableMap<ulong,CWindowNode::TokenToUpdateListRecord>::FreeTableData (shared)
    static void NTAPI FreeTableData(RTL_GENERIC_TABLE *pTable, void *pv)
    {
        UNREFERENCED_PARAMETER(pTable);
        WPF::g_pProcessHeap->Free(pv);
    }

    static void Initialize(RTL_GENERIC_TABLE *pTable, void *pContext = nullptr)
    {
        RtlInitializeGenericTable(pTable, CompareTableData, AllocTableData, FreeTableData, pContext);
    }
};
