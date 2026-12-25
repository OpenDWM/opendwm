# CGenericTableMap

The callbacks of an ntdll `RTL_GENERIC_TABLE` (a splay tree) whose elements start with their key. The table owns copies of the elements,
allocated from `WPF::g_pProcessHeap`. A template family: this binary instantiates it once, as `CGenericTableMap<unsigned __int64,
CDwmHwndData>`, for `CDwmHwndData::s_dwmHwndDataMap` (`0x7FF70F6E070`, keyed by HWND, `0x38`-byte elements; layer 6).
`src/CGenericTableMap.h` (layer 2), copied from `../dwm/src`.

| Callback | Address | Behaviour |
|---|---|---|
| `CompareTableData(table, a, b)` | `0x7FF70F633A0` | The first qword of each, unsigned: `GenericLessThan` (0), `GenericGreaterThan` (1), `GenericEqual` (2) |
| `AllocTableData(table, cb)` | `0x7FF70F63658` | `g_pProcessHeap->Alloc(cb)` (vtable `+0x08`) |
| `FreeTableData(table, pv)` | `0x7FF70F6360C` | `g_pProcessHeap->Free(pv)` (vtable `+0x20`) |

An instance is the table itself (`RTL_GENERIC_TABLE`, `0x48` bytes, `static_assert`): `CDwmHwndData::s_dwmHwndDataMap`. Its constructor
is the static initializer `0x7FF70F61ED8` (`RtlInitializeGenericTable(..., context NULL)`) and its destructor the `atexit` function
`0x7FF70F64110`, which deletes the elements one at a time, each time enumerating from the start (`RtlEnumerateGenericTableWithoutSplaying`
with a fresh restart key, then `RtlDeleteElementGenericTable`). Both written in layer 6, in `src/CGenericTableMap.h`. The table's node
header is `0x28` bytes, so a `CDwmHwndData` element is a `0x60`-byte allocation.

Open questions: none.
