# CLogicalSurfaceHandleMap

**Base:** `CGenericTableMap` (RTL generic table at the object's +0x00 and +0x48) · **Implements:** none · **Size:** not recovered (the table is embedded in its owner, the composition's surface manager; `this[10]` (+0x50) is used as a second table pointer)
**Source:** export/classes/CLogicalSurfaceHandleMap.c (8 functions); artifact `__int64,CLogicalSurfaceHandleMap` (1 function: `CGenericTableMap<unsigned __int64, CLogicalSurfaceHandleMap::LSEENTRY>::AllocTableData`, below). Related: `CMilGdiSpriteBitmap` (not in this group), `CWindowNode.md` (logical surface slots `+0x1D0/+0x1D8`), `CSurfaceManager.md`.

## Purpose
Maps **logical surface handles** to GDI sprite bitmaps and to DX shared handles. A logical surface is the handle that a window's content has in the composition (`CWindowNode` logical surface slots A/B, `SetLogicalSurfaceImage`); it resolves to the `CMilGdiSpriteBitmap` that holds the pixels, and, for DX-backed surfaces, to the DX shared handle of the same content (`CreateDxSharedEntry`). Two RTL generic tables are used: one keyed by the logical handle (`QWORD`), one keyed by the DX shared handle.

## Table entries
- `LSEENTRY` (16 bytes): `{QWORD logicalHandle; CMilGdiSpriteBitmap *sprite}`. The comparator and the allocator are `CGenericTableMap<unsigned __int64, CLogicalSurfaceHandleMap::LSEENTRY>::CompareTableData`/`AllocTableData` (see artifact below).
- DX shared entry: `{QWORD dxSharedHandle; CMilGdiSpriteBitmap *sprite}` (`CreateDxSharedEntry`, stored in a second table at `this+0x48`).
- The sprite object keeps the back-pointers it needs: `sprite+496` holds the DX shared entry (`CreateDxSharedEntry` writes `(a2+496)`).

## Methods
### 0x7FF4E0E28C0 `CreateLogicalSurfaceEntry(QWORD handle, CMilGdiSpriteBitmap *sprite)`
`RtlInsertElementGenericTable(this, {handle, sprite}, 16)`; the inserted entry's `sprite` field is set; failure → `E_OUTOFMEMORY`, `DoStackCapture(hr, 0x46)`.

### 0x7FF4E0B4F18 `FindGdiSpriteBitmap(QWORD handle, CMilGdiSpriteBitmap **out)`
`RtlLookupElementGenericTable(this, &handle)`; `*out = entry.sprite` if found, else NULL.

### 0x7FF4E0F0AD4 `RemoveLogicalSurfaceEntry(CMilGdiSpriteBitmap *sprite, QWORD handle)`: deletes the entry for `handle` (after checking that it still points at `sprite`).

### 0x7FF4E141D0C `CreateDxSharedEntry(CMilGdiSpriteBitmap *sprite)`: inserts the sprite under its DX shared handle (read from `sprite+496`) in the second table (`this+0x48`); returns 0 (or the failure).
### 0x7FF4E141D34 `RemoveDxSharedEntry(CMilGdiSpriteBitmap *sprite)`: removes that entry.
### 0x7FF4E141D50 `FindGdiSpriteBitmapFromDxShared(QWORD dxHandle, CMilGdiSpriteBitmap **out)`: lookup in the second table.
### 0x7FF4E0FA4F0 `RecreateTexturesForDeviceBitmaps()`: for each sprite in the table, recreate its device bitmaps after device loss.
### 0x7FF4E0FCB5C `EnsureTextures()`: ensure the sprites' textures exist (first use).

## Artifact: CGenericTableMap<unsigned __int64, CLogicalSurfaceHandleMap::LSEENTRY>::AllocTableData (0x7FF4E0E1F64)
The RTL allocator for the LSE table: `AllocTableData(RTL_GENERIC_TABLE *table, ULONG byteSize)` returns memory of `byteSize` bytes from the process heap (`WPF::g_pProcessHeap->Alloc`, not zeroed), used by `RtlInsertElementGenericTable` for the 16-byte entries. The matching `FreeTableData` frees it with the heap's `Free`.

## Constants
- Entry size 16 bytes (`LSEENTRY`).
- Errors: `E_OUTOFMEMORY` 0x8007000E, `DoStackCapture` 0x46.

## Relationships
- Uses: RTL generic table APIs, `WPF::g_pProcessHeap`, `CMilGdiSpriteBitmap` (`sprite+496` DX shared handle).
- Used by: `CWindowNode` (`SetLogicalSurfaceImage`, `ProcessCopyCompositorOwnedResources`), `CMilSurfaceManager`/`CSurfaceManager` (surface lookup).

## Open questions
1. Which object owns the two tables (the composition's surface manager or the sprite registry): the `this+0x48` and `this+0x00` offsets are used on the same `this`.
2. The DX shared handle field offset in `CMilGdiSpriteBitmap` (`+496`) is taken from `CreateDxSharedEntry`; confirm in that class's doc.

## Re-implementation (layer 10)

`src/CLogicalSurfaceHandleMap.{h,cpp}`: 0x58 bytes, embedded in `CComposition` at `+0x38`. The RTL table is at `+0x00` and the list of sprites backed by
shared DX surfaces at `+0x48`, linked through the sprite's `+0x1F0`. A second `CreateLogicalSurfaceEntry` with the same handle keeps the record and takes the
new sprite; `RemoveLogicalSurfaceEntry` removes only the entry held by that sprite. `Redirection_LogicalSurfaceTable` covers this.
