# CBitmapSourceArray

**Base:** `DynArrayImpl<0>` (element = `CBaseObject *`, 8 bytes each) · **Implements:** none · **Size:** 0x20 bytes (inferred: embedded at 32-byte strides in `CTopLevelWindow::WindowFrame` (+0x00, +0x20, +0x40, +0x60) and at +0x120 / +0x140 in `CButton`)
**Source:** `../shared/dll/udwm/export/classes/CBitmapSourceArray.c` (3 functions)
**Vtable:** none (not polymorphic)

## Purpose
A dynamic array of `CBitmapSource *` (image sets for frame parts and buttons). It is used as a plain value member of
its owners. Its three functions are the owner-facing operations: release all contents, compare two arrays, and copy an
array while taking a reference on each element.

## Field layout (DynArrayImpl<0> base)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | CBaseObject** | m_pData | element buffer (CBitmapSource pointers) |
| +0x08 | void* | m_pInline | inline buffer (unused in this build; see DynArrayImpl.md) |
| +0x10 | UINT | m_cInline | inline capacity (0 in this build) |
| +0x14 | UINT | m_cCapacity | capacity in elements |
| +0x18 | UINT | m_cCount | number of elements |
| +0x1C | 4 bytes | (padding) | |

Layout confirmed by DynArrayImpl.md and by the access pattern in these functions (count at `+0x18`, data at `+0x00`).

## Methods
### `void CBitmapSourceArray::ReleaseContents(bool shrink)` — 0x7FF72FA7A98
1. If count != 0: for each element, if non-NULL: `Release` it and NULL the slot.
2. `m_cCount = 0`.
3. If `shrink`: `DynArrayImpl<0>::ShrinkToSize(this, 8)`.

### `bool CBitmapSourceArray::operator==(const CBitmapSourceArray &o)` — 0x7FF72FA9D40
Equal if the counts are equal and every element pointer is equal (pointer comparison, no deep compare). Returns the result.

### `HRESULT CBitmapSourceArray::CopyAndAddRef(const CBitmapSourceArray &src)` — 0x7FF72FA9DA4
1. `ReleaseContents(false)`.
2. `DynArrayImpl<0>::AddMultipleAndSet(this, 8, src.count, src.data)`. Failure logged at 0x38E (910), returned.
3. For each element in `this`: `CBaseObject::AddRef(element)`.
Returns the status.

## Constants, strings, registry values, messages
- Element size 8 bytes.
- Error line 0x38E.

## Relationships
- `CButton` (`this+0x120` = `+288`, `this+0x140` = `+320`): `operator==` and `CopyAndAddRef` used for the two image sets (CButton.c:273-286). `ReleaseContents(true)` at CButton.c:484-485.
- `CTopLevelWindow::WindowFrame` (four arrays, `this+0x00/0x20/0x40/0x60`): `ReleaseContents(true)` (CTopLevelWindow__WindowFrame.c:17-20).
- Elements are `CBitmapSource` objects (see CBitmapSource.md).

## Re-implementation notes
- Keep the 32-byte size (owners embed it at fixed offsets).
- `CopyAndAddRef` must release the old contents before copying (so a self-copy is not a concern in this order).

## Open questions
None open.

Resolved:
1. ~~DynArrayImpl<0> members at +0x08..+0x13~~ resolved: the `DynArrayImpl` ctor (0x7FF72FA20B0) stores its inline-buffer argument into `+0x00` and `+0x08` and the inline capacity into `+0x10` and `+0x14`, so `+0x08` is the inline buffer and `+0x10` the inline capacity (NULL and 0 for every array in this build). The public symbols carry no member names; the names are ours and match `src/DynArrayImpl.h`.
