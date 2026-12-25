# CBitmapOfDeviceBitmaps

**Base:** `CBitmap` (system-memory bitmap; COM `CMILCOMBase` primary) · **Implements:** `IMILBitmap` (sub-object +0x10), `IDWMCBitmapThis` (`CBitmap`, +0x18), `IDWMPixelFormat` (`CSystemMemoryBitmap`, +0x20), `IWICBitmap` (`CClientMemoryBitmap`, +0x28), `CMILResourceCache` (+0x30), `CMTALock` (+0x70) · **Size:** 504 bytes (0x1F8, `ProcessHeap->Alloc(504)` in `Create`)
**Source:** export/classes/CBitmapOfDeviceBitmaps.c (22 functions) and CBitmapOfDeviceBitmaps__DeviceBitmapInfo.c (8 functions; nested class, section below)

## Purpose
The **bitmap that exists on several devices at once**. A redirected window surface (GDI sprite, flip-chain buffer, or a client bitmap that a window's content is drawn from) lives in one system-memory bitmap (the `CBitmap` part), and for each D3D device/display that uses it there is a **device copy** (a `DeviceBitmapInfo`, see below) that wraps a `CHwDeviceBitmapColorSource`, a texture opened from a DXGI shared handle. This class keeps the valid region of each device copy consistent with the system bitmap:
- an update to the system bitmap (`AddUpdateRect(writer, rect)`) makes the writer's device copy valid for that rect and invalidates the rect on all other device copies;
- a draw that needs a device copy asks `GetSingleContributorToRealizationAreaNoRef` for a copy that already has the area valid;
- a CPU read (`Lock`) first copies valid device pixels back to the system buffer (`EnsureUpdatedSysMemBuffer`).

Created by `CMilGdiSpriteBitmap::CreateDeviceBitmap` (GDI sprites), `CFlipChain::CreateBitmap`/`AddBuffer` (flip-chain buffers) and bitmap sources that need device copies. Threading: composition thread; the `CMTALock` sub-object guards the shared state for the lock path.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `CBitmap` (CMILCOMBase primary, vptr `CBitmapOfDeviceBitmaps{for CMILCOMBase}`) | | the system-memory bitmap part |
| +0x10 | vptr `{for IMILBitmap}` | | sub-object; `AddDirtyRect` is called through its slot +0x68 (`CBitmap::AddDirtyRect`) |
| +0x70 | vptr `{for CMTALock}` | | sub-object (thunk to the vector deleting destructor, adjustor 112) |
| +0xB0 | `UINT` | m_width (`(guess)` from the ctor order) | ctor writes `*(this+184) = a2`, +188 = a3 (height), +192 = format, +196 = alpha `(guess)` |
| +0xC0 | `QWORD` | m_pSysBuffer | zeroed in ctor; set by `PrepareSysMemBufferAsSourcePixels` (`WPF::HrAlloc`) `(guess)` |
| +0x108 | `DWORD` | m_refInfo | zeroed in ctor `(guess)` |
| +0x118 | `DynArrayImpl<0>` (0x20) | m_deviceBitmaps | `DeviceBitmapInfo` array: data +0x118, inline pointer +0x120 (`this+312`, inline capacity 2 => 2 * 96 bytes inline at +0x138), capacity +0x128, count +0x130 (`this[304]` DWORD, compared as `*(int*)(this+304)` in `AddUpdateRect`) |

The inline storage of two `DeviceBitmapInfo` (96 bytes each) at +0x138..+0x1F7 is what makes the object 504 bytes.

Constructor (`0x7FF4E0F5700`): `CBitmap::CBitmap`, the sub-object vptrs, `m_pSysBuffer = 0`, counts zeroed, `DynArrayImpl<0>(this+0x118, this+0x138, 2)`, width/height/format/alpha stored from the arguments.

## Vtable
`CBitmapOfDeviceBitmaps::vftable{for CMILCOMBase}` at 0x7FF4E177EC8 (sub-object at +0): QI (`CBitmapColorKey::QueryInterface` folded), AddRef, Release (`CSlaveHWndRenderTarget::Release` folded), deleting dtor (0x7FF4E0F53C0), `CBitmap::HrFindInterface` (+0x20, 0x7FF4E0B5AF4), `CBitmap::HrInit(IMILBitmapSource *)` (+0x28, 0x7FF4E15D098), `SourceState()` (+0x30, 0x7FF4E0C7690, returns 2).

`CBitmapOfDeviceBitmaps::vftable{for IMILBitmap}` at 0x7FF4E178910 (sub-object +0x10): `GetSize`, `GetPixelFormat`, `GetResolution`, `CopyPalette`, `CopyPixels`, `GetCBitmapNoRef`, `Lock(WICRect const *, ULONG, IMILBitmapLock **)` (0x7FF4E155648, this class's own), `Unlock`, `SetPalette`, `SetResolution`, `AddDirtyRect` (+0x68, `CBitmap::AddDirtyRect` 0x7FF4E0B48A4). These are the `CBitmap` implementations except `Lock`.

## Methods (grouped)

### Creation
- `static Create(UINT w, UINT h, DXGI_FORMAT, bool alpha, ColorSpace, CBitmapOfDeviceBitmaps **out)` (0x7FF4E0F5648): rejects `w > 0x1000000` or `h > 0x1000000` with `E_INVALIDARG` (line 61); allocates 504 bytes and constructs; `ProcessHeap->Alloc` failure -> `E_OUTOFMEMORY` (line 69). Releases its local reference so the caller gets the object at refcount 1.

### Device copies
- `SetDeviceBitmapColorSource(UINT surfaceId, DisplayId, void *sharedHandle, CHwDeviceBitmapColorSource *source)` (0x7FF4E0F57F0): `CleanupInvalidSources()`; `LookupSurfInfoById(surfaceId)`; if found, `DeviceBitmapInfo::Destruct` it, else `AddMultiple` a new 96-byte entry (line 241 = 0xF1 on failure). Then `DeviceBitmapInfo::Construct(entry, surfaceId, displayId, sharedHandle, source)`.
- `LookupSurfInfoById(UINT)` (0x7FF4E0F5570) and `LookupSurfInfoByHANDLE(void *)` (0x7FF4E156000): linear search by `entry.id` (+0) or `entry.handle` (+8); return the entry pointer or NULL.
- `CleanupInvalidSources()` (0x7FF4E0F558C): removes entries whose colour source `IsValid()` is false (`DeviceBitmapInfo::Destruct`, the array is compacted).
- `GetValidCount()` (0x7FF4E156038): number of valid entries.
- `HasContributorFromDifferentAdapter(LUID)` (0x7FF4E155944): true when any valid entry's colour source `IsAdapter(luid)` is false, i.e. a copy must be read back before use on another adapter.
- `HasValidUnrestrictedDeviceBitmaps()` (0x7FF4E1559C0): true when some valid entry has the restriction flag clear (`+0x58`).
- `GetValidContentStateForTargetedDisplay(DisplayId)` (0x7FF4E155A3C): state of the valid content for one display (returns 0 / 1 / 2 by entry state; the table is in the asm).
- `SetDisplayRestriction(void *handle, DisplayId)` (0x7FF4E155B0C): sets `entry+0x58` (restriction byte) for the entry with that handle.
- `GetPointerToValidRectsForSurface(void *handle, DisplayId, UINT &count, RECT *out)` (0x7FF4E155AC8): `DeviceBitmapInfo::GetPointerToValidRects(display, &count)` returning the valid-rect array (region data, `EnsureRgnData` first).
- `GetSingleContributorToRealizationAreaNoRef(RECT const &area, CHwDeviceBitmap **out)` (0x7FF4E0F4F10 for uint rects, 0x7FF4E155790 for float rects): returns the single valid device copy whose valid region covers `area` (`DeviceBitmapInfo::DoesIntersectValid`), or NULL when zero or several contribute. Used by the draw path to avoid compositing from several copies.

### Updates
- `AddUpdateRect(void *writerHandle, RECT const &rect)` (0x7FF4E0F5018; float-rect overload 0x7FF4E10EE7C converts with rounding first): iterates entries from the last to the first (`count` down to 1):
  - entry whose handle == `writerHandle`: optionally `CHwDeviceBitmapColorSource::ReadTexture` (global `g_LockAndReadSharedSurfaceTexture`), call the system bitmap's `AddDirtyRect(rect)` (`IMILBitmap` slot +0x68), then `DeviceBitmapInfo::AddValidRect(entry, rect, &hrgn, &changedFlag)` (line 348 on failure); the loop stops when the flag says the region is complete;
  - any other entry: `DeviceBitmapInfo::SubtractValidRect(entry, rect, &hrgn)` (line 357 on failure).

### Locking and system copy
- `Lock(WICRect const *rect, ULONG flags, IMILBitmapLock **out)` (0x7FF4E155648): checks the rect (`CBitmap::HrCheckPixelRect`), `EnsureUpdatedSysMemBuffer(rect)` for read locks (copies from a valid device copy into the system buffer when the system copy is stale: `CHwDeviceBitmapColorSource::CopyPixelsToBitmap`), `PrepareSysMemBufferAsSourcePixels()` (allocates the source pixel buffer with `WPF::HrAlloc` (0x7FF4E155B3C, 116 lines)), then `CBitmap::HrLock`.
- `EnsureUpdatedSysMemBuffer(RECT const &)` (0x7FF4E155CD4, 191 lines): `CleanupInvalidSources`; for the rectangle, `DeviceBitmapInfo::EnsureRgnData`, then copies from the first valid device copy whose valid region covers the rectangle; updates the system copy and marks it current.
- `CheckSharedResourceAccess(UINT)` (0x7FF4E111EA0, 73 lines): verifies the surface id is in the shared-resource table (returns the status).
- `ClipWithDeviceBitmapAccumRgn`: see CMilGdiSpriteBitmap (not here).

## Nested class: CBitmapOfDeviceBitmaps::DeviceBitmapInfo (96 bytes = 0x60)
One device copy. Entries live in the `m_deviceBitmaps` array (+0x118). Layout from `Construct` and the accessors:

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `UINT` | m_surfaceId | `Construct(a2)`; key of `LookupSurfInfoById` |
| +0x04 | `DisplayId` (DWORD) | m_displayId | the display this copy belongs to |
| +0x08 | `void *` | m_sharedHandle | DXGI shared handle identity; key of `AddUpdateRect` and `LookupSurfInfoByHANDLE` |
| +0x10 | `CHwDeviceBitmapColorSource *` | m_pColorSource | AddRef'd in `Construct`; `Destruct` releases it; `IsValid`, `IsAdapter`, `ReadTexture`, `CopyPixelsToBitmap` are called on it |
| +0x18 | `UINT[4]` (L,T,R,B) | m_validRect | bounding box of the valid region (`DoesIntersectValid` uses L = +0x18, T = +0x1C, R = +0x20, B = +0x24) |
| +0x28 | `HRGN` | m_validRgn | exact valid region (NULL = the bounding box is exact); `SubtractValidRect` / `AddValidRect` maintain it with `CreateRectRgnIndirect` and `GetRgnBox` |
| +0x30 | `RGNDATA *` | m_rgnData | cache from `EnsureRgnData` (`HrgnToRgnData`) |
| +0x38 | `UINT[4]` | m_pendingRect | cleared by `Construct` `(guess: accumulated pending update)` |
| +0x48 | `UINT[4]` | m_extraRect | cleared by `Construct` `(guess)` |
| +0x58 | `BYTE` | m_restricted | set by `SetDisplayRestriction`: the copy is only valid for its display |

Functions:
- `Construct(UINT id, DisplayId, void *handle, CHwDeviceBitmapColorSource *src)` (0x7FF4E0F5894): stores the four identity fields, AddRefs the source (`(**a5)(a5)`), zeroes the valid rect, region, pending/extra rects and the restriction byte.
- `Destruct()` (0x7FF4E0F54C8): deletes the valid region (`DeleteObject`), frees the RGNDATA (`ProcessHeap->Free`), releases the colour source.
- `DoesIntersectValid(RECT const &)` (0x7FF4E0F4FB4 uint, 0x7FF4E1562FC float): the request is non-empty and intersects the bounding box, and (if the region exists) `RectInRegion` succeeds. Returns 1 or 0.
- `AddValidRect(RECT const &, HRGN &, bool &changed)` (0x7FF4E0F50D4, 143 lines): unions the rectangle into the valid region (`CreateRectRgnIndirect` + `CombineRgn`, `GetLastError`/`SetLastError` around GDI calls), updates the bounding box, and calls `CHwDeviceBitmapColorSource::UpdateValidBounds`; `changed` reports whether the entry changed.
- `SubtractValidRect(RECT const &, HRGN &)` (0x7FF4E156060, 160 lines): removes the rectangle from the valid region (`CombineRgn(RGN_DIFF)`, `GetRgnBox` for the new bounding box), then `UpdateValidBounds`.
- `EnsureRgnData()` (0x7FF4E1563CC): builds the RGNDATA from the HRGN if missing (`HrgnToRgnData`).
- `GetPointerToValidRects(DisplayId, UINT &count, RECT const *&)` (0x7FF4E156410): returns the RGNDATA rectangles.

## Constants
| Value | Meaning |
|---|---|
| 504 (0x1F8) | object size |
| 96 (0x60) | `DeviceBitmapInfo` size |
| 2 | inline `DeviceBitmapInfo` capacity |
| 0x1000000 | max width / height (`E_INVALIDARG` otherwise) |
| 0x80070057 | `E_INVALIDARG` (line 61) |
| 0x8007000E | `E_OUTOFMEMORY` (line 69) |
| 357, 348, 0xF1 (241), 1102-style | stack-capture lines |
| `g_LockAndReadSharedSurfaceTexture` | debug switch: read the shared texture back on every update |

## Relationships
- Base: `CBitmap` (system-memory bitmap, `CSystemMemoryBitmap`, `CClientMemoryBitmap`).
- Owns: `DeviceBitmapInfo` entries; each holds a `CHwDeviceBitmapColorSource` (device layer: `CHwBitmapCache` / shared colour sources, other group).
- Created by: `CMilGdiSpriteBitmap::CreateDeviceBitmap` (line 793 call, see that doc), `CFlipChain::CreateBitmap` / `AddBuffer`.
- Used by: `CHwDisplayRenderTarget::GetBitmapSharedHandleInternal` (`SetDeviceBitmapColorSource`), `CHwSurfaceRenderTarget::ColorKey` and the draw paths (`GetSingleContributorToRealizationAreaNoRef`), `CMilGdiSpriteBitmap::ProcessPresentHistoryToken` (`AddUpdateRect`), `CFlipChain::MarkBufferComplete` (`AddUpdateRect`), `CCaptureBitmap`.

## Open questions
1. The `IMILBitmap` vtable slot numbers used here (+0x68 `AddDirtyRect`, +0x68/+0x... for `Lock`): confirm the slot table against `CBitmap`'s doc.
2. `m_pendingRect` (+0x38) and `m_extraRect` (+0x48): their writers are in `AddValidRect`/`SubtractValidRect` (not fully read). Name them after reading `AddValidRect` (0x7FF4E0F50D4).
3. `GetValidContentStateForTargetedDisplay` returns 0/1/2: meaning of each value needs the asm of 0x7FF4E155A3C.
4. The `CHwDeviceBitmapColorSource::IsValid` rules that trigger `CleanupInvalidSources` (device lost) are in the device-layer class; cross-check with `CHwDeviceBitmapColorSource` doc.

## Re-implementation (layer 9)
Pulled forward from layer 10. Authoritative over the first-pass text above where they differ.

`CBitmap` is 0x100 bytes, so the fields of the first table below +0x100 are `CBitmap`'s. The class's own fields:

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x100 | `BYTE *` | m_pbSysMem | the system-memory copy, made by the first `Lock` |
| +0x108 | `UINT` | m_cbStride | |
| +0x10C | `UINT` | m_cbSysMem | |
| +0x110 | `UINT` | m_cbPixel | |
| +0x118 | `DynArray<DeviceBitmapInfo>` | m_rgInfos | count at +0x130 |
| +0x138 | `DeviceBitmapInfo[2]` | m_rgInlineInfos | |

`DeviceBitmapInfo`: +0x38 `m_rcSysMemCopied` is what the system-memory copy holds from this texture, +0x48 `m_rcSysMemStale` the part of that which changed since,
+0x58 `m_fSysMemStale` says that the copy needs an update from this texture. +0x58 has nothing to do with display restriction.

- `SetDisplayRestriction` writes the display id to `entry+4` and to the colour source's `m_idAssociatedDisplay` (+0x80). The restriction is that id: `DisplayId::None` means unrestricted.
- `HasValidUnrestrictedDeviceBitmaps`: there are textures with valid pixels and none of them has a display id.
- `GetValidContentStateForTargetedDisplay`: 0 when nothing is valid for the display; otherwise 2 if a restricted texture was seen before the loop stopped (it stops at the display's own), else 1. The enum's names are guesses.
- `Lock` only accepts flags 1 (read), else `WINCODEC_ERR_UNSUPPORTEDOPERATION` (line 163).
- `AddValidRect`'s last argument means that the texture already had the rectangle: `AddUpdateRect` then stops, since the other textures cannot have it.
- The float `GetSingleContributorToRealizationAreaNoRef` moves the caller's rectangle so that its top left is on a pixel (right and bottom move with it).
- `HrgnToRgnData` (0x7FF4E0B4D54) is a free function, kept in this class's source. Lines 43, 51, 54.

Differences from the binary: `EnsureUpdatedSysMemBuffer` shows one `Release` of its temporary bitmap, after the loop, although each iteration can make one; `/src` releases each. In
`SubtractValidRect`'s failure paths the binary deletes the region while `m_hrgnValid` still points at it; `/src` keeps that.

The texture's interface {F8C1CD14-AF88-4198-AFF4-DA7283C1337D} of `CheckSharedResourceAccess` is declared by slot only (slot 8 takes the UINT). `(guess)`

## Re-implementation (layer 10)

Pulled forward to layer 9 (see its section). Layer 10 gives the update, sharing and restriction paths their callers. They ran on the VM through sprites and flip
chains. `CheckSharedResourceAccess`'s interface is still a guess by slot.
