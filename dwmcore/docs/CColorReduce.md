# CColorReduce
**Base:** none (abstract interface base; IUnknown-style refcount) · **Implements:** `IUnknown` (QueryInterface, AddRef, Release) and the colour-reduction interface (vtable slots 3-6 pure in the base) · **Size:** 0x10 bytes for the base (vptr + refcount)
**Source:** export/classes/CColorReduce.c (3 functions)

## Purpose
The abstract base of the **colour reduction** objects (palette generators that map many colours to a small set): `CColorReduceMC` (median cut, `CColorReduceMC.md`) is the implementation. It is a plain, non-atomic COM-style object: `QueryInterface` answers `IUnknown` only, `AddRef` and `Release` update a DWORD without interlocking, and the last `Release` destroys the object through vtable slot 7.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CColorReduce::vftable` @ `0x7FF4E183620` |
| +0x08 | `DWORD` | m_cRef | reference count (plain increments) |

## Vtable
`CColorReduce::vftable` @ `0x7FF4E183620`:

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF4E1692B8` | `QueryInterface(REFIID, void**)` |
| 1 | +0x08 | `0x7FF4E169304` | `ULONG AddRef()` |
| 2 | +0x10 | `0x7FF4E169314` | `ULONG Release()` |
| 3-6 | +0x18..+0x30 | `0x7FF4E174594` (`_purecall_0`) | the colour-reduction interface (implemented by `CColorReduceMC`: `Init`, `AddPixels`, `GenerateLOGPALETTE`, `Reset` at slot 6) |
| 7 | +0x38 | (destructor, not listed in the folded table) | called by `Release` at zero refs with `this` |

## Methods
### 0x7FF4E1692B8 `HRESULT QueryInterface(REFIID riid, void **ppv)`
`if (riid == IID_IUnknown) { *ppv = this; AddRef(); return S_OK }`; otherwise `*ppv = NULL; return E_NOINTERFACE` (`0x80004002`). (The decompile's `IID_IUnknown` compare is the usual 16-byte equality.)

### 0x7FF4E169304 `ULONG AddRef(void)`
`return ++m_cRef` (no interlock).

### 0x7FF4E169314 `ULONG Release(void)`
```
if (m_cRef <= 1) { vt[7](this); return 0 }     // last reference: destroy through slot 7
m_cRef--; return m_cRef
```
(Note: at count 1 the object is destroyed without decrementing, which is the usual "delete on last release" pattern.)

## Constants
- `IID_IUnknown` (`{00000000-0000-0000-C000-000000000046}`, `0x7FF4E179E78`), `E_NOINTERFACE` `0x80004002`.

## Relationships
- Base of `CColorReduceMC` (`CColorReduceMC.md`).
- Used by palette creation paths (`CPalette`, `CFormatConverter`; see their docs).

## Open questions
1. Slot 7 of `CColorReduce::vftable` is not named in `vtables.txt` (the table lists slots 0-6 only). The destructor is the derived class's `CColorReduceMC` deleter; check the vtable at `0x7FF4E183620` for the 8th entry.
2. Non-atomic refcount: the object is used only on one thread (palette creation), so the plain increments are intentional. Confirm no other thread shares it.
