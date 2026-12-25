#pragma once

// ntdll's RTL_GENERIC_TABLE (splay tree) and the CGenericTableMap<Key, Element> callbacks udwm uses with it
// (Globals.md section 6). The table owns copies of the elements; the callbacks allocate from the process heap.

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

// The callbacks for a table keyed by the Key at the start of each element. The binary keeps one body per shape
// (COMDAT folding): every pointer-keyed table uses CGenericTableMap<HWND__ *, ...>::CompareTableData.
template <typename Key, typename Element>
class CGenericTableMap
{
public:
    static RTL_GENERIC_COMPARE_RESULTS NTAPI CompareTableData(RTL_GENERIC_TABLE *pTable, void *pFirst, void *pSecond);

    // 0x7FF72FA61B8 CGenericTableMap<CWindowData *, Flip3DWindow>::AllocTableData (shared)
    static void *NTAPI AllocTableData(RTL_GENERIC_TABLE *pTable, ULONG cb)
    {
        UNREFERENCED_PARAMETER(pTable);
        return WPF::g_pProcessHeap->Alloc(cb);
    }

    // 0x7FF72FBBB00 CGenericTableMap<HWND__ *, CMagnifierControl::MagnifierTableElement>::FreeTableData (shared)
    static void NTAPI FreeTableData(RTL_GENERIC_TABLE *pTable, void *pv)
    {
        UNREFERENCED_PARAMETER(pTable);
        WPF::g_pProcessHeap->Free(pv);
    }

    static void Initialize(RTL_GENERIC_TABLE *pTable)
    {
        RtlInitializeGenericTable(pTable, CompareTableData, AllocTableData, FreeTableData, nullptr);
    }
};

// 0x7FF72FA61E0 CGenericTableMap<HWND__ *, CMagnifierControl::MagnifierTableElement>::CompareTableData
// Pointer keys, compared unsigned.
template <typename Key, typename Element>
RTL_GENERIC_COMPARE_RESULTS NTAPI CGenericTableMap<Key, Element>::CompareTableData(RTL_GENERIC_TABLE *pTable,
                                                                                  void *pFirst, void *pSecond)
{
    UNREFERENCED_PARAMETER(pTable);
    ULONG_PTR first = *(ULONG_PTR *)pFirst;
    ULONG_PTR second = *(ULONG_PTR *)pSecond;
    if (first < second)
        return GenericLessThan;
    return first == second ? GenericEqual : GenericGreaterThan;
}

// 0x7FF72FD5D50 CGenericTableMap<CWindowData *, Flip3DWindow>::CompareTableData
// Flip3DWindow's key (the CWindowData pointer) is at +0x18, after its vtable and list link.
template <>
inline RTL_GENERIC_COMPARE_RESULTS NTAPI CGenericTableMap<class CWindowData *, struct Flip3DWindow>::CompareTableData(
    RTL_GENERIC_TABLE *pTable, void *pFirst, void *pSecond)
{
    UNREFERENCED_PARAMETER(pTable);
    ULONG_PTR first = *(ULONG_PTR *)((BYTE *)pFirst + 0x18);
    ULONG_PTR second = *(ULONG_PTR *)((BYTE *)pSecond + 0x18);
    if (first < second)
        return GenericLessThan;
    return first == second ? GenericEqual : GenericGreaterThan;
}

// 0x7FF72FC3BB0 operator< / 0x7FF72FC3C0C operator== (LARGE_INTEGER)
inline bool operator<(const LARGE_INTEGER &a, const LARGE_INTEGER &b) { return a.QuadPart < b.QuadPart; }
inline bool operator==(const LARGE_INTEGER &a, const LARGE_INTEGER &b) { return a.QuadPart == b.QuadPart; }

// 0x7FF72FC3BC0 CGenericTableMap<LARGE_INTEGER, CThumbnailData>::CompareTableData
// Signed 64-bit ids.
template <>
inline RTL_GENERIC_COMPARE_RESULTS NTAPI CGenericTableMap<LARGE_INTEGER, class CThumbnailData>::CompareTableData(
    RTL_GENERIC_TABLE *pTable, void *pFirst, void *pSecond)
{
    UNREFERENCED_PARAMETER(pTable);
    LARGE_INTEGER first = *(LARGE_INTEGER *)pFirst;
    LARGE_INTEGER second = *(LARGE_INTEGER *)pSecond;
    if (first < second)
        return GenericLessThan;
    return first == second ? GenericEqual : GenericGreaterThan;
}
