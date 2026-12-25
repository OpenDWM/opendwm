# CBaseObject

**Base:** none (root of the udwm object model) · **Implements:** none · **Size:** 0x10 bytes (vptr + refcount + 4 bytes padding; derived classes start their own fields at +0x10). Never allocated alone; always the base part of a larger object.
**Source:** `../shared/dll/udwm/export/classes/CBaseObject.c` (6 functions in the file; the deleting destructor is folded into `CTimeline<uint>` by the linker)

## Purpose
`CBaseObject` is the intrusive, non-atomic reference-counted root of every udwm object that is shared between owners: MIL resources (`CResource`), visuals, timelines (`CTimelineBase`/`CTimeline<T>`), windows and the desktop manager (`CDesktopManager`, `g_pdmInstance`). It supplies `AddRef`/`Release`, and when the count reaches zero it deletes the object through its virtual destructor (vtable slot 0) with the "free memory" flag set. Objects are allocated from `WPF::g_pProcessHeap` (see `WPF.md`) and constructed with a count of 1, so the creator owns the first reference and hands it out via `Create(..., T **out)`.

Threading: the count is updated with plain `inc`/`dec` (no `InterlockedIncrement`). Objects are only safe to AddRef/Release from the thread (or under the `CDesktopManager::s_csDwmInstance` critical section) that owns them.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` (vptr) | vftable | Written by the ctor as the folded `CTimeline<unsigned int>::vftable` at `0x7FF72FE3188` (really `CBaseObject::vftable`). Derived ctors overwrite it. |
| +0x08 | `DWORD` | m_cRef | Reference count. Initialised to 1 by the ctor. |
| +0x0C | 4 bytes | (padding) | Not touched by any function in this file. |

Derived classes place their first field at +0x10 (see `CResource`: +0x10 channel pointer, +0x18 handle).

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF72FA7B30` | `virtual CBaseObject::\`vector deleting destructor'(uint)` (folded; the symbol in vtables.txt is `CTimeline<uint>::\`vector deleting destructor'`) |

Only one slot exists for the `CBaseObject` vtable (vtable spans `0x7FF72FE3188`..`0x7FF72FE3190`). Non-deleting destructor body: `~CBaseObject` at `0x7FF72FA2D18` (virtual, reached through slot 0 with flag bit 0 clear, and called directly by derived destructors).

## Methods
### `DWORD CBaseObject::AddRef(void)` — 0x7FF72FA2CB0
```c
return ++this->m_cRef;          // plain increment, returns the new count
```
Non-atomic. Returns the post-increment value (`unsigned int`).

### `DWORD CBaseObject::Release(void)` — 0x7FF72FA2C50
```c
DWORD old = this->m_cRef--;     // plain decrement
DWORD now = this->m_cRef;       // read after the decrement, before any delete
if (old == 1)
    (**(void (***)(CBaseObject*, int))this)(this, 1);   // vtable[0](this, 1): dtor + free
return now;                     // 0 when the object was destroyed
```
Important: the destructor is invoked with `flags = 1` (free memory). After the delete the caller must not touch the pointer. Return value is the count after decrement (valid even when the object was just freed, because it is read beforehand).

### `CBaseObject::CBaseObject(void)` — 0x7FF72FA2CF0
```c
this->m_cRef = 1;               // *(DWORD*)(this+8)
*(void**)this = CBaseObject::vftable;   // 0x7FF72FE3188 (folded name CTimeline<uint>::vftable)
return this;
```
Count starts at 1: the constructing code owns that reference. Derived ctors call this first and then store their own vptr (e.g. `CResource::CResource` writes `CResource::vftable` at 0x7FF72FE3190 after the base ctor).

### `virtual CBaseObject::~CBaseObject(void)` — 0x7FF72FA2D18
```c
*(void**)this = CBaseObject::vftable;   // only the vptr is reset; nothing else is released here
```
Derived destructors reset their own vptr first, release their own resources, then call this body (see `CResource::~CResource`). Does not free the object memory.

### `virtual CBaseObject::\`vector deleting destructor'(uint)` — 0x7FF72FA7B30 (folded; shown as `CTimeline<uint>`)
```c
CBaseObject *CBaseObject::deleting_dtor(CBaseObject *this, char flags) {
    CBaseObject::~CBaseObject(this);
    if (flags & 1)
        WPF::g_pProcessHeap->Free(this);        // vtable +0x20 (ProcessHeapImpl::Free)
    return this;
}
```
The pseudocode in `_global.c` shows the flag byte as an uninitialised `v2` (`dl` register); the real argument is in DL (`flags`). Same shape as every `scalar/vector deleting destructor` in `_global.c`.

## Constants, strings, registry values, messages
None. No strings, no HRESULTs, no registry access in this file.

## Relationships
- **Derived (direct or through a chain):** `CResource` (0x20-byte objects, see `CResource.md`), `CTimelineBase` → `CTimeline<T>` (0x38/0x40-byte objects, `CTimeline.md`), `CVisual` and its subclasses, `CWindowIconic`, `CDesktopManager` (`g_pdmInstance`, released in `DwmClientShutdown`), `CSecondaryWindowRepresentation`, `CFlip3DAccessible` (secondary vptr at +0x10 for `IAccessible`), `CWindowRepresentation`, `CWindowSnapshot`, `CBitmapSource`, `CCachedVisualImageBrushResource`, and others.
- **Callers of `Release`/`AddRef`:** every object owner in the project. Notable: `ResourceHelper::Create*` (AddRef on existing object, Release old `*out`, see `ResourceHelper.md`), `CResource::Create`/`WrapExistingResource` (Release on failure path), `DwmClientShutdown` (Release of `g_pdmInstance`).
- **Allocator:** derived classes allocate through `WPF::g_pProcessHeap` vtable slot +0x10 (`AllocClear`) and free through slot +0x20 in their deleting destructor.

## Re-implementation notes
- Layout must stay exactly: `vptr @0x00`, `DWORD refcount @0x08`, `static_assert(sizeof(CBaseObject) == 0x10)` is the safe choice (derived layouts depend on it: `CResource` puts its channel at +0x10).
- Use non-atomic `++`/`--` to match the original; if the rewrite is ever used from multiple threads, guard callers with the desktop-manager critical section rather than making the count atomic (no atomic in the original).
- `Release` must read the post-decrement count before invoking the destructor (the destructor may free the object).
- The deleting destructor flag convention (bit 0 = free memory) is shared by every class in the project; keep it.
- `CBaseObject::~CBaseObject` only restores the vptr. Any class that owns a MIL resource must release it in its own destructor before calling this (see `CResource`: `MilResource_ReleaseOnChannel`).
- `Release` on a count of 0 wraps to 0xFFFFFFFF (unguarded in the asm). It's an invariant violation, not a code path; a re-implementation can add a debug assert.

## Open questions
None open.

Resolved:
- ~~Vtable size~~ confirmed: one slot (scalar/vector deleting destructor).
- ~~`new[]` use~~ confirmed absent: every virtual destructor call in the binary passes flags 0 or 1 (no `edx = 3` before a vtable-slot-0 call), so the array path is dead. MSVC names the slot "vector deleting destructor" whenever a class is allocated via `operator new`. Re-implement as ordinary virtual destructors.
