# CMilSlaveResource

**Base:** `CMILCOMBase` (refcount + vptr, see below) · **Implements:** `IUnknown`-style `QueryInterface`/`AddRef`/`Release` (through the `CMILCOMBase` thunks) · **Size:** 0x20 bytes for the base part (`CMILCOMBase` 0x10 + notifier array 0x08 + flags 0x04 + padding); every derived `*Duce` / slave class extends it (see `CResourceFactory.md` for each concrete size)
**Source:** export/classes/CMilSlaveResource.c (9 functions). Related: `CMILCOMBase.c` (5 fn, not in this group), `CPtrArrayBase.c` (4 fn, not in this group), `DynArrayImpl.md` (udwm)

## Purpose
`CMilSlaveResource` is the server-side (dwmcore, "slave") base class of every MIL resource: visuals, brushes, geometries, transforms, bitmaps, render data, render targets, scalar values. A resource is created by `CResourceFactory::Create` (refcount 1, owned by the caller), stored in the composition's `CMilSlaveHandleTable` under its channel handle, and mutated by the MIL command packets that udwm/dwmredir send (`CMilSlaveHandleTable` routes each command to the resource's own handler).

The class provides the dependency graph used for change propagation between resources:
- A resource `R` that depends on a source `S` (for example, a brush that uses a double animation, or a visual that uses a transform resource) registers itself with `S` (`RegisterNotifier(R, S)`). `S` then keeps `R` in its notifier list (`+0x10`) and holds one AddRef on itself on behalf of `R`.
- When `S` changes, `S` calls `NotifyOnChanged(S, flags)`, which calls the virtual `OnChanged(flags)` on `S` and, if that returns nonzero, recurses into every dependent on the list. The recursion is guarded by a re-entrancy counter in `+0x18` so each top-level change is walked once per cycle.
- `R` keeps the strong reference to `S` in its own handle array (filled by `AddHandleToArrayAndReplace`) and releases it with `UnRegisterNotifierInternal`.

Threads: resources are touched only on the composition (render) thread that processes the MIL command batch, so the notifier code has no locking. The refcount uses `InterlockedIncrement`/`Decrement` (CMILCOMBase) only for cross-thread release safety.

## Field layout
Base part, byte offsets (derived classes start their own fields at +0x20 or later; CMilVisual, CWindowNode etc. document their own).

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `void*` | vptr | `CMilSlaveResource::vftable` (0x7FF4E1768B0), see Vtable. Derived classes overwrite it with their own vtable in their ctor. |
| +0x08 | `LONG` | m_cRef | Reference count, from `CMILCOMBase` (`CMILCOMBase::CMILCOMBase` sets 0; `InternalAddRef` interlocked-increments and asserts if it is negative; `InternalRelease` interlocked-decrements and at zero calls vtable +0x18 (vector deleting dtor) with flag 1, i.e. frees the object through `WPF::g_pProcessHeap->Free`). |
| +0x10 | `CPtrArrayBase` (QWORD) | m_dependents | Notifier list: the resources that depend on this one (raw pointers, no refcount; see Methods). Tagged word, see "Constants / CPtrArrayBase encoding". Initialised to 0 by the factory. |
| +0x18 | `DWORD` | m_flags | bit0: set by `CResourceFactory::Create` for several geometry/transform/brush leaves (meaning not read in this class; open question 2). bits 1-2: re-entrancy counter of `NotifyOnChanged` (incremented on entry, decremented on exit, mod 4). Other bits unused here. Factory initialises it to 0. |
| +0x1C | | (padding) | |
| +0x20 | | (end of base) | Derived classes start here. |

Note on the notifier list: its tag bit 0 / bit 1 encode the element count (see "Constants"). It is a `CPtrArrayBase` embedded at +0x10; `NotifyOnChanged` reads the list through the same address.

## Vtable
`CMilSlaveResource::vftable` @ 0x7FF4E1768B0. Slot = offset / 8. Names are the PDB names; many entries are COMDAT-folded, so the printed names in `vtables.txt` do not describe the bodies. The bodies were checked with `fn.py`.

| Slot | Offset | Address | Method (role) |
|---|---|---|---|
| 0 | +0x00 | (thunk) | `QueryInterface(GUID const&, void**)`: thunk at 0x7FF4E0B5748 → `CMILCOMBase::InternalQueryInterface` (0x7FF4E0B5750) |
| 1 | +0x08 | 0x7FF4E0B10A8 | `AddRef()`: thunk → `CMILCOMBase::InternalAddRef` (0x7FF4E0B10C8) |
| 2 | +0x10 | 0x7FF4E0B2C70 | `Release()`: thunk → `CMILCOMBase::InternalRelease` (0x7FF4E0B1100). Folded name `CSlaveHWndRenderTarget::Release` in vtables.txt. |
| 3 | +0x18 | 0x7FF4E14ACE8 | `vector deleting destructor(uint flags)`: runs `~CMilSlaveResource`; if `flags & 1`, `g_pProcessHeap->Free(this)` (vtable +0x20). |
| 4 | +0x20 | 0x7FF4E155628 | `CMILCOMBase::HrFindInterface(REFIID, void**)`: the folded `return E_NOTIMPL` (its printed name `CFlipChain::ProcessSection` is another body with the same code). `CMilImageSource` overrides it (0x7FF4E14B810). |
| 5 | +0x28 | 0x7FF4E0B44A8 | `HRESULT Initialize()`: `S_OK`. `CMilSlaveHandleTable::CreateEmptyResource` calls it after the factory (line 79); `CWindowRenderTarget` and `CFlipChain` override it. |
| 6 | +0x30 | 0x7FF4E174594 | virtual `IsOfType(MIL_RESOURCE_TYPE)` (the subclasses' overrides are named `*::IsOfType`). **Pure** in the base (`_purecall`), so `CMilSlaveResource` cannot be instantiated directly. |
| 7 | +0x38 | 0x7FF4E0B44CC | `void UnRegisterNotifiers()`: nothing (the folded void no-op). Every class with sources overrides it, and its `ProcessUpdate` calls it first. |
| 8 | +0x40 | 0x7FF4E0B44B4 | virtual `int OnChanged(NotificationEventArgs::Flags)`: base returns 1 (propagate to dependents). Subclasses override it (for example `CMilGeometryDuce::OnChanged` at 0x7FF4E0D7290). |

Derived vtables (for example `CMilBrushDuce`) keep the same slots 0-8 and add their own from +0x48 onwards. The `{for ...}` secondary vtables used by multiple inheritance (`CMILBrushSolid`, `CMILLightAmbient`, `CMilCyclicResourceListEntry`) start at their own offsets inside the object.

## Methods

### 0x7FF4E0B10A8 `unsigned AddRef()` (thunk)
Returns `CMILCOMBase::InternalAddRef(this)`.

### 0x7FF4E0B10C8 `CMILCOMBase::InternalAddRef()` (for reference)
`if (m_cRef < 0)` → `AssertW("Tried to AddRef an object which has previously been freed ...", ..., milcom.cpp line 0x1F)`. Then returns `InterlockedIncrement(&m_cRef)`.

### 0x7FF4E0B1100 `CMILCOMBase::InternalRelease()` (for reference)
`v = InterlockedDecrement(&m_cRef)`; if `v == 0`: `--m_cRef` (leaves -1 as the "freed" marker that `InternalAddRef` asserts on) and calls `vtable[+0x18](this, 1)` (vector deleting dtor with heap free). Returns `v`.

### 0x7FF4E0B44B4 `int OnChanged(flags)` (virtual, slot 8)
Returns 1. Meaning: "propagate the change to my dependents". Subclasses return 0 to stop propagation (for example when the change does not affect dependents).

### 0x7FF4E0B566C `void NotifyOnChanged(flags a2)`
Propagates a change from `this` to its dependents. Pseudocode-level behaviour:
1. `c = (m_flags >> 1) & 3`; `m_flags` bits 1-2 are incremented (mod 4). Call the new value `c'`.
2. If `c' == 1` (outermost entry for this resource, no re-entry in progress):
   a. `if (this->vtable[+0x40](this))` (`OnChanged(a2)` returns nonzero):
      - Read the dependent count `n` from the notifier list (+0x10, see "CPtrArrayBase encoding").
      - For `i` in `0..n-1`: `dep = list[i]`; `CMilSlaveResource::NotifyOnChanged(dep, a2)`.
3. Decrement the counter (mod 4) in `m_flags`.

Because of the counter, a cycle A → B → A visits each node once: the nested entry on A sees `c' == 2` and only increments/decrements. The flags argument `a2` is passed unchanged to every dependent.

### 0x7FF4E0D9CB4 `void UnRegisterNotifierInternal(CMilSlaveResource *src)` (private)
If `src != NULL`: `if (CPtrArrayBase::Remove(&src->m_dependents, this))` (removes `this` from `src`'s list) then `src->Release()` (vtable +0x10). This is the inverse of `RegisterNotifier`: it removes the dependent entry and drops the reference that `RegisterNotifier` took on `src`.

### 0x7FF4E0DAE98 `~CMilSlaveResource()`
`vptr = CMilSlaveResource::vftable`; `CPtrArrayBase::Clear(&m_dependents)` (frees the list block if tagged; does **not** release or unregister the dependents); then `~CMILCOMBase()` (vptr = `CMILCOMBase::vftable`). The dependents' pointers are dropped without notification, so a derived class must unregister its own sources before it is destroyed (open question 1).

### 0x7FF4E0DBDCC `HRESULT RegisterNotifier(CMilSlaveResource *src)` (`this` becomes a dependent of `src`)
1. `if (src == NULL)` return `S_OK` (0). (The return value starts at 0.)
2. `tag = src->m_dependents`; `n = (tag & 2) ? *(QWORD*)(tag & ~3) : (tag & 1)`.
3. `hr = CPtrArrayBase::InsertAt(&src->m_dependents, this, n)` (append at the end; the list's index argument is the count, so the insert is an append). If `hr < 0`: `DoStackCapture(hr, 0x27)` and return `hr`.
4. Else `src->AddRef()` (vtable +0x08) and return `S_OK`. The AddRef is the reference `this` holds on `src`.

### 0x7FF4E0DE9E4 `void UnRegisterNNotifiersInternal(CMilSlaveResource **srcs, UINT n)` (private)
For `i` in `0..n-1`: `UnRegisterNotifierInternal(srcs[i])`, then `srcs[i] = NULL`. Used to undo a partial `RegisterNNotifiersInternal`.

### 0x7FF4E0DF0CC `HRESULT RegisterNNotifiersInternal(CMilSlaveResource **srcs, UINT n)`
For `i` in `0..n-1`: `hr = RegisterNotifier(srcs[i])`; on failure `DoStackCapture(hr, 0x8A)`, `UnRegisterNNotifiersInternal(srcs, i)` (undoes entries `0..i-1`; entry `i` itself was not registered), return `hr`. Success returns 0. Note the pseudocode's loop count is the number of successful registrations.

### 0x7FF4E0DEB08 `HRESULT AddHandleToArrayAndReplace<CMilSlaveResource>(UINT *pHandle, MIL_RESOURCE_TYPE type, DynArray<CMilSlaveResource*,1> *arr, CMilSlaveHandleTable *handles)`
Converts a resource handle inside a command payload into an index into this object's dependency array, keeping the target alive. Exact behaviour:
1. `h = *pHandle`. If `h == 0`: return 0 (the slot stays 0, meaning "no resource").
2. `src = handles->GetResource(h, type)` (`CMilSlaveHandleTable::GetResource`). If `NULL`: `hr = E_HANDLE` (0x80070006), `DoStackCapture(hr, 0x113)` (line 275), return `hr`.
3. `hr = RegisterNotifier(src)` (this becomes a dependent of `src`, `src` gets an AddRef). If `hr < 0`: `DoStackCapture(hr, 0x117)` (line 279), return `hr`.
4. `n = arr->m_cCount` (+0x18). If `n + 1` overflows `UINT`: `hr = 0x80070216` (ERROR_ARITHMETIC_OVERFLOW, guess), `DoStackCapture(hr, 0xB0)`.
5. Else if `n + 1 > arr->m_cCapacity` (+0x14): `hr = DynArrayImpl<1>::AddMultipleAndSet(arr, 8, 1, &elem)` (grows the array by one 8-byte element and stores `src`); on failure `DoStackCapture(hr, 0xBB)`.
6. Else `arr->data[n] = src; arr->m_cCount = n + 1`.
7. If `hr < 0`: `DoStackCapture(hr, 0x11D)` and `UnRegisterNotifierInternal(src)` (undo step 3). Else `*pHandle = arr->m_cCount - 1` (the handle slot now holds the array index of `src`).
8. Return `hr`.

The `DynArray<CMilSlaveResource*,1>` layout is the `DynArrayImpl` layout (see `DynArrayImpl.md`): data pointer +0x00, capacity +0x14, count +0x18, element size 8.

## Constants
- CPtrArrayBase encoding of `m_dependents` (WPF, `CPtrArrayBase.c`, not in this group): the QWORD `w` is
  - `w == 0`: empty.
  - `w & 2 == 0`: `count = w & 1` (0 or 1), and when `count == 1` the single dependent is `w & ~3`. (Stored as `dependent | 1`.)
  - `w & 2 != 0`: `p = w & ~3` points at a block `{ QWORD count; QWORD capacity; QWORD elem[count]; }` (elements start at +0x10).
  - `InsertAt(w, elem, index)`: the first insertion stores `elem | 1`; the second creates a block (count 2, capacity 4) via `WPF::HrMalloc`; later insertions shift and grow the block.
  - `Remove(w, elem)`: when the block drops to one element it is freed and `w = elem | 1`.
- `E_HANDLE` 0x80070006, `E_NOTIMPL` 0x80004001, `E_OUTOFMEMORY` 0x8007000E (factory path only), ERROR_ARITHMETIC_OVERFLOW 0x80070216 (guess for the overflow check).
- `DoStackCapture` line numbers in this class: 0x27 (RegisterNotifier), 0x8A (RegisterNNotifiersInternal), 0xB0, 0xBB, 0x113, 0x117, 0x11D (AddHandleToArrayAndReplace).

## Relationships
- Uses: `CPtrArrayBase::{InsertAt, Remove, Clear, operator[]}`, `CMILCOMBase::{InternalAddRef, InternalRelease, InternalQueryInterface, ~CMILCOMBase}`, `CMilSlaveHandleTable::GetResource`, `DynArrayImpl<1>::AddMultipleAndSet`, `WPF::g_pProcessHeap`, `DoStackCapture`.
- Used by: every derived `*Duce`/slave class (visuals, brushes, geometries, transforms, bitmaps, glyph runs, render data, render targets, scalar values via `TMilSlaveValue<>`) and `CMilSlaveHandleTable` (creation and handle lookup). `CResourceFactory::Create` constructs the derived objects.

## Open questions
1. Subclass destructors must unregister their sources (`UnRegisterNNotifiersInternal`), because the base destructor only clears the dependent list. Which subclasses do this, and in what order relative to `Release`, is to be confirmed class by class (e.g. `CMilGeometryDuce`, `CMilBrushDuce`, `CMilVisual`).
2. `+0x18` bit 0 is set by the factory for these leaves: 0x2A, 0x2C, 0x2D, 0x2E (transform/geometry) and others (see `CResourceFactory.md`). No reader of this bit was found in `CMilSlaveResource.c`. Candidate readers: `CMilSlaveHandleTable` (`GetResource`/`InitializeHandle`) and the geometry walkers; not checked yet.
3. RESOLVED (layer 5): slots 4, 5 and 7 are `HrFindInterface`, `Initialize` and `UnRegisterNotifiers` (from the
   overrides: `CMilImageSource::HrFindInterface`, `CWindowRenderTarget::Initialize`, the `*::UnRegisterNotifiers`).
4. RESOLVED (layer 5): `ProcessSection` is `CMilSlaveBitmap`'s slot +0x80, not a base slot (`CMilSlaveBitmap.md`).
5. `AddHandleToArrayAndReplace` uses ERROR_ARITHMETIC_OVERFLOW as the code for an overflowing count (`0x80070216`). This is inferred from the constant; no diagnostic string confirms it.
