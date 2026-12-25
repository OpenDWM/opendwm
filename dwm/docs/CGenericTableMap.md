# CGenericTableMap

The callbacks of ntdll's `RTL_GENERIC_TABLE`, for a table keyed by the value at the start of each element. This binary has one instantiation, `CGenericTableMap<ulong, CRedirectionInfo::PROCESSMAPELEMENT>`, used by the override tables of `CRedirectionInfo` (layer 4). All static, and `src/CGenericTableMap.h` is a header only.

| Function | Address | Behaviour |
|---|---|---|
| `CompareTableData` | `0x1000016E8` | Unsigned `ULONG`: `GenericLessThan`, `GenericGreaterThan`, `GenericEqual` |
| `AllocTableData` | `0x10000174C` | `g_pProcessHeap->Alloc` |
| `FreeTableData` | `0x100006270` | `g_pProcessHeap->Free` |

`RTL_GENERIC_TABLE` is ntddk.h's, 0x48 bytes. The table owns copies of the elements.

Open questions: none.
