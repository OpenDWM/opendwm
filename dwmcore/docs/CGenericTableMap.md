# CGenericTableMap<K, V> (template family)

**Base:** none · **Instantiations in this export:** CGenericTableMap<ULONG, CWindowNode::TokenToUpdateListRecord> and
CGenericTableMap<ULONG, CPresentHistory::TokenToWindowRecord> · **Source:** `export/classes/CGenericTableMap.c` (2 functions).

## Purpose
An adapter from the Windows generic table API (RTL_GENERIC_TABLE, the ntdll RtlInitializeGenericTable family) to a typed map
from a ULONG token to a record. The table calls back into the adapter to compare two records and to free a record it owns.
The window manager uses such maps to find a window's update record and the present-history record by token.

## Methods
- FreeTableData(RTL_GENERIC_TABLE *table, void *record) (0x7FF4E0F0880 for the update-list instantiation): returns
  g_pProcessHeap->Free(record) (vtable +0x20). The records are allocated from the process heap by their owners.
- CompareTableData(RTL_GENERIC_TABLE *table, void *a, void *b) (0x7FF4E112FA8 for ULONG keys, the present-history
  instantiation; 0x7FF4E0B4404 for unsigned __int64 keys, CWindowManager::SPRITEENTRY) returns 0 (GenericLessThan) when
  *a < *b, otherwise (*a == *b) + 1: 1 (GenericGreaterThan) for greater, 2 (GenericEqual) for equal. The key is the first
  ULONG (or UINT64) of each record, compared unsigned.
- AllocTableData(RTL_GENERIC_TABLE *, ULONG cb) (0x7FF4E0E1F64, the shared body under the CLogicalSurfaceHandleMap::LSEENTRY
  name): g_pProcessHeap->Alloc(cb).

## Notes
- The record layouts belong to CWindowNode and CPresentHistory (outside this group).
- Allocation of records happens in the owning classes through WPF::g_pProcessHeap; this adapter only frees.

## Open questions
None.
