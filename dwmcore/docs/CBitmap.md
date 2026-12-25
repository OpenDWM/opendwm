# CBitmap
**Base:** `CMILCOMBase` (primary, +0x00) · **Implements (views, each a secondary vtable at the offset in brackets):** `CMILCOMBase` [+0x00], `IMILBitmap` and `IMILBitmapSource` [+0x10], `IDWMCBitmapThis` [+0x18], `IDWMPixelFormat` [+0x20, vtable `CSystemMemoryBitmap::vftable{for IDWMPixelFormat}`], `IWICBitmap` and `IWICBitmapSource` [+0x28, vtable `CClientMemoryBitmap::vftable{for IWICBitmap}`], `IMILResourceCache` [+0x30, embedded `CMILResourceCache`], `CMTALock` [+0x70] · **Size:** 0xFC + 4 = 0x100 bytes for the base (last field `+0xFC`); concrete subclasses add to it. The size of `CBitmap` itself: `CSystemMemoryBitmap` (allocation in its own doc). Not allocated directly: `CBitmap` is an abstract base with `CBitmap::vftable` slot `IMILBitmap::Lock` (+0x48) pure.
**Source:** export/classes/CBitmap.c (28 functions)

## Purpose
The common state of every MIL bitmap in dwmcore: size, DXGI pixel format, premultiplied-alpha flag, color space, resolution, palette, a dirty-rectangle list with a serial number, the lock bookkeeping (`CBitmapLockState`), and the resource-cache view used by the device side to realize the bitmap into a texture. Concrete bitmaps derive from it: `CSystemMemoryBitmap` (ctor calls `CBitmap::CBitmap`), `CBitmapOfDeviceBitmaps` (ctor calls it directly), `CSourceBitmap` (its IMILBitmap view reuses `CBitmap::GetSize`, `GetPixelFormat`, `GetResolution`, `CopyPalette`, `SetPalette`, `SetResolution`, `AddDirtyRect`), and from those `CDemandBitmap` (via `CSystemMemoryBitmap`), `CCompressedSourceBitmap` (via `CSourceBitmap`), `CClientMemoryBitmap`. Each concrete class supplies the pixel-data methods: `Lock` (IMILBitmap slot 9), `CopyPixels` (slot 7), `Unlock` (slot 10) are overridden (`CSystemMemoryBitmap::Lock` `0x7FF4E0C5634`, `CSourceBitmap::Lock` `0x7FF4E0F4900`, `CCompressedSourceBitmap::CopyPixels` `0x7FF4E105940`).

Threads: state is guarded by `CMTALock` at `+0x70` (an MTA-lock object, taken by the public methods); lock bookkeeping is in `CBitmapLockState` (`+0xE0`). `WPF::g_pProcessHeap` supplies the lock objects and the dirty-rect array.

### Interface view convention (read this before the methods)
The `IMILBitmap` view (`+0x10`), the `IDWMPixelFormat` view (`+0x20`) and the `IWICBitmap` view (`+0x28`) are secondary vtables. Methods reached through a view that has no `[thunk]` entry receive the **view pointer** as `this` (`real + view offset`), and the decompiled byte offsets are relative to that pointer. The thunked entries (`adjustor{N}`) subtract N first. This document converts every offset to the **real object** (`+0x00` = `CMILCOMBase` vptr). The conversions used:
- IMILBitmap-view methods: `this_view = real + 0x10`, so a decompiled `this+N` is `real + 0x10 + N`. Example: `GetSize` reads `view+0xA8`, which is `real+0xB8`.
- IDWMPixelFormat view: `this_view = real + 0x20`. Example: `GetPixelFormat(DXGI_FORMAT*)` reads `view+0xA8` = `real+0xC8`.
- IWICBitmap view: `this_view = real + 0x28`; `CBitmap::Lock` uses `view+0x48` = `real+0x70` (CMTALock).
- Internal helpers (`HrLock`, `HrCheckPixelRect`, `HrInitDataFromBitmapSource`, `CopyPixelsHelper`, `AddDirtyRect` is public via view) use the real pointer and real offsets directly.

The MTA-lock idiom in every public method is `lock = real ? real+0x70 : NULL`, written in the decompile as `(this + 96) & -(this != 16)` for a `this` that is the IMILBitmap view (and `(this + 72) & -(this != 40)` for the IWICBitmap view, `(this + 112)...` in internal code). Enter at the start, leave at the end if the pointer is non-null.

## Field layout (real object)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (CMILCOMBase) | `CBitmap::vftable{for CMILCOMBase}` @ `0x7FF4E177CE0` |
| +0x08 | `int` | m_cRef | COM refcount (CMILCOMBase) |
| +0x10 | `void*` | vptr (IMILBitmap / IMILBitmapSource view) | `CBitmap::vftable{for IMILBitmap}` @ `0x7FF4E178750` |
| +0x18 | `void*` | vptr (IDWMCBitmapThis view) | `CBitmap::vftable{for IDWMCBitmapThis}` @ `0x7FF4E17AD30` |
| +0x20 | `void*` | vptr (IDWMPixelFormat view) | `CSystemMemoryBitmap::vftable{for IDWMPixelFormat}` @ `0x7FF4E17A6D0` |
| +0x28 | `void*` | vptr (IWICBitmap view) | `CClientMemoryBitmap::vftable{for IWICBitmap}` @ `0x7FF4E17E7E0` |
| +0x30 | `CMILResourceCache` (0x3C bytes, +0x30..+0x6C) | m_resCache | IMILResourceCache view vptr at +0x30, slot array dyn-array at +0x38..+0x58, 2 inline slots at +0x58..+0x68, lock word `int` at +0x68 (see `CMILResourceCache.md`). **Its count (+0x50) gates dirty tracking** (see AddDirtyRect). |
| +0x70 | `CMTALock` | m_lock | MTA lock; `CMTALock::~CMTALock` at dtor; view `CBitmap::vftable{for CMTALock}` @ `0x7FF4E17E7D8` (adjustor{112}) |
| +0xA8 | `int` | m_serial | content serial (initial 1). Bumped by `HrLock`/`HrLockUnaligned` on a write lock, by `AddDirtyRect` and by `SetResolution`. Wrap: `if (serial++ == -1) serial = 1`. |
| +0xB0 | `CAssertEntry` | m_assert | embedded assert/diagnostic entry (ctor `CAssertEntry::CAssertEntry` at `0x7FF4E0DCA1A`) |
| +0xB8 | `UINT` | m_width | pixel width; written by `CSystemMemoryBitmap`/subclass init (HrInitDataFromBitmapSource: `GetSize`) |
| +0xBC | `UINT` | m_height | pixel height |
| +0xC0 | `float` | m_dpiX | horizontal resolution (`SetResolution`, `GetResolution`); ctor 0 |
| +0xC4 | `float` | m_dpiY | vertical resolution |
| +0xC8 | `DXGI_FORMAT` (`UINT`) | m_format | DXGI pixel format; ctor 0 |
| +0xCC | `BOOL`/`BYTE` | m_premultiplied | premultiplied alpha flag (`HasPremultipliedAlpha`); ctor 0 |
| +0xD0 | `ColorSpace` (`UINT`) | m_colorSpace | `GetColorSpace`; ctor 0 |
| +0xD8 | `CPalette*` | m_pPalette | lazily created `CPalette` (1120 bytes), refcounted; released in dtor and on HrInitDataFromBitmapSource failure; ctor 0 |
| +0xE0 | `CBitmapLockState` | m_lockState | lock counters, see `CBitmapLockState.md`; ctor `CBitmapLockState::CBitmapLockState` |
| +0xE8 | `RECT*` (`TMilRect<UINT>` array) | m_pDirtyRects | heap array of up to 5 rects (`16 * 5 = 80` bytes, allocated on the first add); ctor 0; freed in dtor |
| +0xF0 | `UINT` | m_dirtyCount | number of valid rects in m_pDirtyRects (0..5) |
| +0xF4 | `UINT` | m_dirtyBaseSerial | serial at which the current dirty list started (set when the first rect is added) |
| +0xF8 | `UINT` | m_dirtyLastSerial | serial recorded after the last `AddDirtyRect` (compared with m_serial to detect other writers) |
| +0xFC | `UINT` | m_dirtyAll | "full dirty / list invalid" flag; ctor 1 (a new bitmap is entirely dirty); cleared by `AddDirtyRect` when it resets the list; set to 1 by `GetDirtyRects` |

Field names beyond those labelled by behaviour are my choices (no PDB names).

## Vtable
**Primary (`CBitmap::vftable{for CMILCOMBase}` @ `0x7FF4E177CE0`):**

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF4E0B5748` | `QueryInterface` (thunk to `CMILCOMBase::InternalQueryInterface`, folded name `CBitmapColorKey::QueryInterface`) |
| 1 | +0x08 | `0x7FF4E0B10A8` | `AddRef` (= `InternalAddRef`, folded name) |
| 2 | +0x10 | `0x7FF4E0B2C70` | `Release` (= `InternalRelease`, folded name) |
| 3 | +0x18 | `0x7FF4E161FA0` | `CBitmap::~CBitmap` vector/scalar deleting destructor |
| 4 | +0x20 | `0x7FF4E0B5AF4` | `HrFindInterface(REFIID, void**)` |
| 5 | +0x28 | `0x7FF4E15D098` | `HrInit(IMILBitmapSource*)`: returns `E_NOTIMPL`-style `0x80004005` (E_FAIL) in this build (the real init is `HrInitDataFromBitmapSource`) |
| 6 | +0x30 | `0x7FF4E0B44A8` | (name not known) returns 0; folded body `xor eax,eax; ret` |

**IMILBitmap view (`CBitmap::vftable{for IMILBitmap}` @ `0x7FF4E178750`):** the view for `CBitmap`. `IMILBitmapSource` answers at the same view.

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF4E0BB370` | QI thunk (adjustor{16}) to `CSourceBitmap::QueryInterface` folded body |
| 1 | +0x08 | `0x7FF4E0B1900` | AddRef thunk (adjustor{16}) |
| 2 | +0x10 | `0x7FF4E0B18F0` | Release thunk (adjustor{16}) |
| 3 | +0x18 | `0x7FF4E0C0F40` | `GetSize(UINT*, UINT*)` |
| 4 | +0x20 | `0x7FF4E0E5530` | `GetPixelFormat(MilPixelFormat::Enum*)` |
| 5 | +0x28 | `0x7FF4E0EF554` | `GetResolution(double*, double*)` |
| 6 | +0x30 | `0x7FF4E162400` | `CopyPalette(IMILPalette*)` |
| 7 | +0x38 | `0x7FF4E162144` | `CopyPixels(WICRect const*, UINT, UINT, BYTE*)` |
| 8 | +0x40 | `0x7FF4E14B340` | `GetCBitmapNoRef(CBitmap**)` (`CMILBitmapSourceFromWic::GetCBitmapNoRef` folded) |
| 9 | +0x48 | `0x7FF4E174594` | `Lock(...)` **pure** in CBitmap (every concrete class overrides it: `CSystemMemoryBitmap::Lock` `0x7FF4E0C5634` in its own view) |
| 10 | +0x50 | `0x7FF4E0C55B0` | `Unlock(CBitmapLock*)` |
| 11 | +0x58 | `0x7FF4E162570` | `SetPalette(IMILPalette*)` |
| 12 | +0x60 | `0x7FF4E162738` | `SetResolution(double, double)` |
| 13 | +0x68 | `0x7FF4E0B48A4` | `AddDirtyRect(RECT const*)` |

**IDWMCBitmapThis view (`+0x18`, `0x7FF4E17AD30`):** slot 0-2 QI/AddRef/Release thunks (adjustor{24}); slot 3 (+0x18) `GetDWMCBitmapNoRef(CBitmap**)` = `0x7FF4E0BAE74`.

**IDWMPixelFormat view (`+0x20`, CSystemMemoryBitmap's vtable, `0x7FF4E17A6D0`):** QI/AddRef/Release thunks (adjustor{32}); slot 3 (+0x18) `GetPixelFormat(DXGI_FORMAT*)` = `0x7FF4E0BAE60`; slot 4 (+0x20) `HasPremultipliedAlpha()` = `0x7FF4E0BAE50`; slot 6 (+0x30) `GetColorSpace()` = `0x7FF4E0BAE40`. (Slot 5 is the folded no-op, and slot 7 is a folded `CFlipChain::ProcessSection` body: not CBitmap's.)

**IWICBitmap view (`+0x28`, CClientMemoryBitmap's vtable, `0x7FF4E17E7E0`):** QI/AddRef/Release thunks (adjustor{40}); slot 3 `GetSize` thunk (adjustor{24}, `0x7FF4E14B290`); slot 4 `GetPixelFormat(GUID*)` = `0x7FF4E162380`; slot 5 `GetResolution` thunk (adjustor{24}, `0x7FF4E14B280`); slot 6 `CopyPalette(IWICPalette*)` = `0x7FF4E14B2B0`; slot 7 `CopyPixels` thunk (adjustor{24}, `0x7FF4E14B270`); slot 8 `Lock(WICRect const*, ULONG, IWICBitmapLock**)` = `0x7FF4E16264C`; slot 9 `SetPalette(IWICPalette*)` = `0x7FF4E1624AC`; slot 10 `SetResolution` thunk (adjustor{24}, `0x7FF4E14B2A0`).

**CMILResourceCache view (`+0x30`) and CMTALock view (`+0x70`):** the cache view is `CClientMemoryBitmap::vftable{for CMILResourceCache}` (`0x7FF4E17AD00`). The `CMTALock` view has only the deleting destructor (adjustor{112}).

## Methods
Notation: `this` below is the real object unless marked "(view)". The public methods use the MTA lock idiom described above.

### 0x7FF4E0DC9E0 `CBitmap::CBitmap(void)` (ctor)
```
CMILCOMBase::CMILCOMBase(this)                       // vptr = CMILCOMBase view, m_cRef = 0
this->m_serial = 1                                   // +0xA8
CMILResourceCache::CMILResourceCache(this+0x30)      // empty slot array (inline cap 2)
CMTALock::CMTALock(this+0x70)
CAssertEntry::CAssertEntry(this+0xB0)
set views: +0x10 IMILBitmap, +0x18 IDWMCBitmapThis, +0x20 CSystemMemoryBitmap{IDWMPixelFormat},
           +0x28 CClientMemoryBitmap{IWICBitmap}, +0x30 CClientMemoryBitmap{CMILResourceCache}, +0x70 CBitmap{CMTALock}
CBitmapLockState::CBitmapLockState(this+0xE0)
m_dirtyAll = 1 (+0xFC); m_pDirtyRects = NULL (+0xE8); m_pPalette = NULL (+0xD8)
m_width = m_height = 0; m_dpiX = m_dpiY = 0; m_format = 0; m_premultiplied = 0; m_colorSpace = 0
m_dirtyCount = 0 (+0xF0); m_dirtyBaseSerial = 0 (+0xF4); m_dirtyLastSerial = 0 (+0xF8)
```
(Hex-Rays loses the `this` in the first lines; the asm uses `rsi = rcx` and stores at `+0xA8`, `+0x30`, `+0x70`, `+0xB0`, `+0xE0`.)

### 0x7FF4E0DC8C4 `CBitmap::~CBitmap(void)`
Restores the views to `CBitmap` and then:
```
Free(m_pDirtyRects)                                  // g_pProcessHeap->Free (+0xE8)
if (m_pPalette) m_pPalette->Release()                // +0xD8
CBitmapLockState::CheckNoLocks(this+0xE0)            // asserts no outstanding lock
CMTALock::~CMTALock(this+0x70)
CMILResourceCache::~CMILResourceCache(this+0x30)     // releases any cached device resources (CacheRelease per slot)
CMILCOMBase::~CMILCOMBase(this)
```

### 0x7FF4E0B5AF4 `HRESULT CBitmap::HrFindInterface(REFIID riid, void **ppv)` (CMILCOMBase slot 4, real `this`)
```
if (ppv == NULL) return E_INVALIDARG                 // 0x80070057 (initial value)
if (riid == IID_IMILResourceCache)  *ppv = this+0x30
else if (riid == IID_IMILBitmap || riid == IID_IMILBitmapSource)  *ppv = this+0x10
else if (riid == IID_IDWMCBitmapThis)  *ppv = this+0x18
else if (riid == GUID_18a0a88e_...)  *ppv = this+0x20    // IDWMPixelFormat-side interface
else if (riid == IID_IWICBitmap || riid == IID_IWICBitmapSource)  *ppv = this+0x28
else return E_NOINTERFACE                            // 0x80004002 (-2147467262)
return S_OK (*ppv = null-checked pointer)
```
Only these IIDs; `IUnknown` is answered by `InternalQueryInterface`. (The original tests in this order, with 16-byte compares.)

### 0x7FF4E0C0F40 `GetSize(UINT *w, UINT *h)` (IMILBitmap slot 3, view)
Enter lock; if both pointers non-null: `*w = real.width (+0xB8)`, `*h = real.height (+0xBC)`; leave; return S_OK. Otherwise leave and return `E_INVALIDARG`.

### 0x7FF4E0E5530 `GetPixelFormat(MilPixelFormat::Enum *out)` (IMILBitmap slot 4, view)
Enter lock; if `out`: `*out = DXGIFormatToPixelFormat(real.format (+0xC8), real.premultiplied (+0xCC))` (a `Globals` free function); leave; S_OK. Else `E_INVALIDARG`.

### 0x7FF4E0EF554 `GetResolution(double *x, double *y)` (IMILBitmap slot 5, view)
Enter; if both: `*x = real.dpiX (+0xC0)`, `*y = real.dpiY (+0xC4)` as `float`→`double`; leave; S_OK. Else E_INVALIDARG.

### 0x7FF4E162400 `CopyPalette(IMILPalette *dst)` (IMILBitmap slot 6, view)
Enter. If `dst` is NULL: E_INVALIDARG (`0x80070057`, `DoStackCapture`). If the bitmap has no palette (`real.m_pPalette == NULL`): returns `WINCODEC_ERR_PALETTEUNAVAILABLE` (`0x88982F45`, no capture). Else `hr = dst->vt[6](dst, palette+0x48)` (copy the palette into `dst`'s palette view; `palette+0x48` is the IMILPalette view inside `CPalette`), `DoStackCapture(hr, 0x13A)` on failure. Leave.

### 0x7FF4E162144 `CopyPixels(WICRect const *rc, UINT stride, UINT cbBuffer, BYTE *buf)` (IMILBitmap slot 7, view)
```
if (buf == NULL) return E_INVALIDARG
Enter lock
if (rc == NULL) build rc = {0, 0, width (+0xB8), height (+0xBC)}   // whole bitmap; overflow -> E_ARITHMETIC (0x80070216)
hr = CBitmap::HrCheckPixelRect(real, rc, &rect)           // clamp, DoStackCapture on failure
hr = this->vt[9](this, rc, 1, &lock)                    // IMILBitmap::Lock(rc, read) on the same object, DoStackCapture 200
hr = HrCheckBufferSize(format, stride, rc->Width, cbBuffer)   // DoStackCapture 208
hr = lock->vt[3](lock, &data, &size)   (guess: IMILBitmapLock::GetDataPointer)  // DoStackCapture 213
hr = lock->vt[4](lock, &stride)        (guess: IMILBitmapLock::GetStride)     // DoStackCapture 220
... then the data is read through lock->vt[5] (guess: GetDataPointer/size, DoStackCapture 228, unlock path) and copied via CopyPixelsHelper
CopyPixelsHelper(real, format, width, rows, srcStride, srcBytes, src, dstStride, cbBuffer, buf)
Release(lock)
Leave
```
(The names of `lock->vt[3]`, `[4]`, `[5]` are guesses from the IMILBitmapLock slot order; see `CBitmapLock.md` for the verified table.) The copy is a plain row-by-row `memcpy` of `(width*bpp+7)>>3` bytes per row (`CopyPixelsHelper`).

### 0x7FF4E0C55B0 `Unlock(CBitmapLock *lock)` (IMILBitmap slot 10, view)
```
flags = CBitmapLock::GetFlags(lock)
Enter lock
if (flags & 2)  CBitmapLockState::UnlockWrite(this+0xE0)
else if (flags & 1) CBitmapLockState::UnlockRead(this+0xE0)
Leave lock
return S_OK
```
(The lock object itself is released by the caller, `CBitmapLock`'s own release.)

### 0x7FF4E0C5838 `HrLock(...)` (internal, real `this`; see Methods notes)
Signature (from the PDB name): `HrLock(UINT x, UINT y, DXGI_FORMAT, bool premult?, ColorSpace, UINT, UINT, void *data, ULONG flags?, IMILBitmapLock **out, int)`. Practical behaviour, by the decompiled body:
```
flags = a10 (the lock flags, 1 = read, 2 = write)
if (flags & 2)  hr = CBitmapLockState::LockWrite(this+0xE0)     // DoStackCapture 729
else if (flags & 1) hr = LockRead(this+0xE0)                   // DoStackCapture 733
else return E_INVALIDARG (0x80070057), DoStackCapture(737)
lock = g_pProcessHeap->Alloc(160); CBitmapLock::CBitmapLock(lock)     // DoStackCapture 742 on OOM
lock->AddRef-ish: vt[1]()
hr = CBitmapLock::HrInit(lock, this+0x10 (IMILBitmap view), a2..a9, flags, a12)  // DoStackCapture 755 on failure
if (flags & 2) and (serial++ == -1 -> 1)                         // real+0xA8
*out = lock + 0x48                                             // IMILBitmapLock view of the lock
```
On failure the lock state is undone (`UnlockWrite`/`UnlockRead`), the lock object released and `DoStackCapture` runs. `HrInit` receives the IMILBitmap view pointer as the owning bitmap.

### 0x7FF4E1627D0 `HrLockUnaligned(...)` (internal, real `this`)
The same as `HrLock` with the lock state (write: `LockWrite` line 812, read: `LockRead` line 816, neither: `E_INVALIDARG` line 820), but the lock object is `CBitmapLockUnaligned` (`184` = 0xB8 bytes, `WPF::g_pProcessHeap->Alloc`, DoStackCapture 825 on failure, `HrInit` line 840). On success `if (flags & 2 && serial++ == -1) serial = 1` (line 110 of the pseudocode), then `*out = lock + 0x48`.

### 0x7FF4E0C65D4 `bool GetDirtyRects(RECT const **ppRects, UINT *pCount, UINT *pSerial)` (public, real `this`)
```
old = *pSerial
cur = m_serial (+0xA8)
m_dirtyAll = 1 (+0xFC)                           // reading the list resets the "invalid" flag to 1 (see AddDirtyRect)
*pSerial = cur
if (old == m_dirtyBaseSerial (+0xF4) && m_dirtyLastSerial (+0xF8) == cur && m_dirtyCount (+0xF0) != 0) {
    *ppRects = m_pDirtyRects (+0xE8); *pCount = m_dirtyCount
    return true
} else {
    *ppRects = NULL; *pCount = 0
    return old == cur
}
```
The caller compares its last serial with the current one; a mismatch with an empty list means "everything changed" (`return false`).

### 0x7FF4E0B48A4 `AddDirtyRect(RECT const *rc)` (IMILBitmap slot 13, view; `this` = real+0x10)
Real-coordinate version:
```
hr = S_OK
if (rc) {
    if (rc->left < 0 || rc->top < 0 || rc->right <= rc->left || rc->right > width (+0xB8) ||
        rc->bottom <= rc->top || rc->bottom > height (+0xBC))
        { hr = E_INVALIDARG; DoStackCapture(hr, 508); goto done }   // 0x80070057, line 508
}
if (cache.m_count (+0x50) == 0) goto done            // not realized by any device: nothing to track (serial still bumped)
if (m_dirtyAll (+0xFC) != 0 || m_dirtyLastSerial (+0xF8) != m_serial (+0xA8)) {
    // someone else wrote since our last record: reset the list
    m_dirtyCount = 0; m_dirtyAll = 0;
}
if (!rc || (rc->width == width && rc->height == height)) {   // full-bitmap invalidation
    m_dirtyCount = 0; goto done                      // count 0 = "everything dirty"
}
if (m_dirtyCount == 0) m_dirtyBaseSerial = m_serial  // first rect of a new list
else {
    if (rc is empty || rc is inside rect[0]) goto done      // already covered
}
if (m_dirtyCount < 5) {
    if (!m_pDirtyRects) m_pDirtyRects = Alloc(80)    // DoStackCapture 575 on OOM (E_OUTOFMEMORY)
    m_pDirtyRects[m_dirtyCount++] = *rc
} else {
    // collapse: union all rects into rect[0], then union the new rect; count becomes 1
    do Union(rect[0], rect[--count]) while (count > 1)
    Union(rect[0], rc)
}
done:
m_serial++ (wrap -1 -> 1)                            // real+0xA8
if (hr < 0) m_dirtyCount = 0 else m_dirtyLastSerial = m_serial    // real+0xF8
return hr
```
The rect array entries are `TMilRect<UINT>` (16 bytes: left, top, right, bottom). The `Union` helper is `TMilRect<UINT,MilRectU,NotNeeded>::Union` (template, not in this file).

### 0x7FF4E0C52E4 `HrCheckPixelRect(WICRect const *in, RECT *out)` (internal, real `this`)
`*out = {0, 0, width, height}` (`SetRect`). If `in` is NULL: returns S_OK with the full rect. Otherwise validates `X`, `Width`, `X + Width`, `Y`, `Height`, `Y + Height` for negative values and overflow (each failure: `E_ARITHMETIC_OVERFLOW` `0x80070216`, `DoStackCapture` lines 678-686). Then `rect = {X, Y, X+W, Y+H}` (sums clamped to `0x7FFFFFFF`), `IntersectRect(out, rect, out)`. Returns S_OK when the requested rect is non-empty and lies entirely inside the bitmap (`EqualRect(out, rect)`), otherwise `E_INVALIDARG` (`0x80070057`, no capture).

### Small getters (view methods, no lock)
- `GetColorSpace()` at `0x7FF4E0BAE40` (IDWMPixelFormat slot 6, view `real+0x20`): `return real.colorSpace (+0xD0)`.
- `HasPremultipliedAlpha()` at `0x7FF4E0BAE50` (IDWMPixelFormat slot 4): `return real.premultiplied (+0xCC)`.
- `GetPixelFormat(DXGI_FORMAT *out)` at `0x7FF4E0BAE60` (IDWMPixelFormat slot 3): `*out = real.format (+0xC8); return S_OK`.
- `GetDWMCBitmapNoRef(CBitmap **out)` at `0x7FF4E0BAE74` (IDWMCBitmapThis slot 3): `*out = view - 0x18 = real; return S_OK`.
- `GetUniquenessToken(UINT *out)` at `0x7FF4E0C4810`: `if (!out) return E_INVALIDARG; *out = *(DWORD*)(this+0x78)` (this+0x78 is inside the `CMTALock` object; see Open questions).

### 0x7FF4E162738 `SetResolution(double x, double y)` (IMILBitmap slot 12, view)
Enter; `real.dpiX = (float)x; real.dpiY = (float)y`; `serial++ (wrap)`; leave; S_OK.

### 0x7FF4E1624AC `SetPalette(IWICPalette *p)` (IWICBitmap slot 9, view)
Enter. If `p` is NULL: `E_INVALIDARG` (line 363). `p->QueryInterface(IID_IMILPalette, &q)` (line 365 on failure); then `view->vt[11](view, q)` = `IMILBitmap::SetPalette(IMILPalette*)` on the IMILBitmap view (line 366 on failure). Release `q`. Leave.

### 0x7FF4E162570 `SetPalette(IMILPalette *p)` (IMILBitmap slot 11, view)
Enter. If `real.m_pPalette == NULL`: allocate 1120 bytes, `CPalette::CPalette`, store at `+0xD8` (AddRef as needed). On allocation failure `DoStackCapture(E_OUTOFMEMORY, 0x181)` and the palette is released. Then `hr = palette->view(+0x48)->vt[6](palette_view, p)` (copy the new palette into the `CPalette`). Leave.

### 0x7FF4E16264C `Lock(WICRect const *rc, ULONG flags, IWICBitmapLock **out)` (IWICBitmap slot 8, view)
Enter (MTA lock real+0x70). Validates `rc` (line 418) and `out` (line 419); then `hr = view_IMILBitmap->vt[9](view, rc, flags, &lock)` (IMILBitmap::Lock, the concrete class's override) and `hr = lock->QueryInterface(IID_IWICBitmapLock, out)` (line 423 on failure; 421 on the Lock failure). Release the temporary, leave. (The interface pointer returned is IWICBitmapLock.)

### 0x7FF4E0C... `CBitmap::GetPixelFormat(GUID *out)` (IWICBitmap slot 4, view, `0x7FF4E162380`)
Enter lock (view+0x48). `hr = IMILBitmap view->vt[4](&fmt)` (GetPixelFormat(MilPixelFormat*), real), then `MilPfToWic(fmt, out)` converts the MIL pixel format to a WIC GUID (the `GUID_WICPixelFormat*` table in `.rdata`, see Constants). Leave.

## Constants
- Interface IIDs (read from the binary): `IID_IMILResourceCache` `{181fa62c-0133-43d4-8d5c-639c3487783f}` @ `0x7FF4E17AD60`; `IID_IMILBitmap` `{b1784d3f-8115-4763-13aa-32eddb68294a}` @ `0x7FF4E17AD50`; `IID_IMILBitmapSource` `{7543696a-bc8d-46b0-5f81-8d95728972be}` @ `0x7FF4E17C268`; `IID_IDWMCBitmapThis` `{a6c2852a-805a-481b-9ded-e1215c7fbda2}` @ `0x7FF4E17AD80`; `GUID_18a0a88e_19aa_4455_b0cf_98cbea89863b` `{18a0a88e-19aa-4455-b0cf-98cbea89863b}` @ `0x7FF4E17AD70` (the IDWMPixelFormat interface, name unknown: guess `IDWMPixelFormat`); `IID_IWICBitmap` `{00000121-a8f2-4877-ba0a-fd2b6645fb94}` @ `0x7FF4E17C288`; `IID_IWICBitmapSource` `{00000120-a8f2-4877-ba0a-fd2b6645fb94}` @ `0x7FF4E17C278`; `IID_IWICBitmapLock` `{00000123-a8f2-4877-ba0a-fd2b6645fb94}` @ `0x7FF4E17E1D0`; `IID_IMILPalette` `{ca8e206f-f22c-4af7-6fba-7bed5eb1c92f}` @ `0x7FF4E180DF8`; `IID_IWICPalette` `{00000040-a8f2-4877-ba0a-fd2b6645fb94}` @ `0x7FF4E180E08`.
- HRESULTs: `E_INVALIDARG` `0x80070057`; `E_NOINTERFACE` `0x80004002` (`-2147467262`); `E_FAIL` `0x80004005`; `E_OUTOFMEMORY` `0x8007000E`; `E_ARITHMETIC_OVERFLOW` `0x80070216` (`HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW)`, used for size overflow); `WINCODEC_ERR_PALETTEUNAVAILABLE` `0x88982F45`; `0x88982F07` (WIC error, name guess `WINCODEC_ERR_UNKNOWNIMAGEFORMAT`, returned by `HrInitDataFromBitmapSource` when the format's bpp is 0, DoStackCapture 910); `0x88982F0B` (not verified, see CMILFactory).
- DXGI_FORMAT values with a bits-per-pixel mapping (used by `HrInitDataFromBitmapSource` and `CopyPixelsHelper`): `2` (R32G32B32A32_FLOAT) = 128 bpp; `10`, `11` (R16G16B16A16_FLOAT/UNORM) = 64 bpp; `24` (R10G10B10A2_UNORM), `28` (R8G8B8A8_UNORM) = 32 bpp; `61` (R8_UNORM) = 8 bpp; `87`, `88` (B8G8R8A8_UNORM / B8G8R8X8_UNORM) = 32 bpp. Formats `1`, `3`-`9`, others: 0 bpp = unsupported (error `0x88982F07`). (Values from the DXGI enum; the mapping was read from the decompile.)
- `DoStackCapture` line numbers in this file: 200, 208, 213, 220, 228, 243, 0x13A (314), 0x13A..0x181 (for SetPalette), 286/287 (CopyPalette), 284, 363-366, 418-423, 508, 575, 678-686, 729, 733, 737, 742, 755, 812-825, 840, 903, 910, 926, 0x374 (884), 0x392 (914), 0x3A5 (933), 0x3AF (943).
- Multiplicative guard: `if (x > 0x7FFFFFFF / y)` before every size multiplication (`E_ARITHMETIC_OVERFLOW`).
- Lock flag bits (`flags` argument of Lock / HrLock): bit 0 (`1`) = read, bit 1 (`2`) = write; neither set = `E_INVALIDARG` (line 737).

## Relationships
- Base of `CSystemMemoryBitmap` (`CSystemMemoryBitmap.c:252`), `CBitmapOfDeviceBitmaps` (`:252`), and through them `CDemandBitmap` (`CDemandBitmap.c:5`, via `CSystemMemoryBitmap`), `CSourceBitmap` (its IMILBitmap view reuses CBitmap's getters), `CCompressedSourceBitmap` (`CCompressedSourceBitmap.c:8`, via `CSourceBitmap`), `CClientMemoryBitmap` (IWICBitmap and CMILResourceCache views).
- Uses: `CMTALock`, `CMILResourceCache` (`CMILResourceCache.md`), `CBitmapLockState` (`CBitmapLockState.md`), `CBitmapLock` / `CBitmapLockUnaligned` (`CBitmapLock.md`, `CBitmapLockUnaligned.md`), `CPalette` (`CPalette.md`), `CAssertEntry`, `WPF::g_pProcessHeap`, `DXGIFormatToPixelFormat`, `DXGIFormatFromIBitmapSource`, `HrCalcDWordAlignedScanlineStride`, `HrCheckBufferSize`, `MilPfToWic`, `CopyPixelsHelper` (member, `0x7FF4E161FE0`).
- Callers of `HrLock`/`HrLockUnaligned`: `CSystemMemoryBitmap.c:105/201`, `CDemandBitmap.c:250/319`, `CSourceBitmap.c:151`, `CBitmapOfDeviceBitmaps.c:455`.

## Open questions
1. The `m_cRef`-independent GUID `GUID_18a0a88e_19aa_4455_b0cf_98cbea89863b` (`0x7FF4E17AD70`) selects the `IDWMPixelFormat` view at `+0x20`. Its name is unknown; find the caller that queries it (search for `18a0a88e` / its address in the other classes).
2. `GetUniquenessToken` (`0x7FF4E0C4810`) reads `this+120`, which is inside the CMTALock (+0x70..+0xA8). Check in the asm whether the lock object is really a 0x38-byte struct whose field at +0x08 is a token, or whether this is a decompiler mistake.
3. `CBitmap::GetDirtyRects` sets `m_dirtyAll = 1` on every call, but `AddDirtyRect` only resets the list when it sees a flag or a serial mismatch. Confirm the caller's protocol (`CDemandBitmap`/`CSystemMemoryBitmap` realization).
4. `AddDirtyRect` returns early when `CMILResourceCache.count` (`+0x50`) is 0. That makes dirty tracking depend on a device having realized the bitmap; confirm with the device-side code that calls `SetResource` on this cache.
5. `CBitmap` HrLock's `CBitmapLock::HrInit` is given the IMILBitmap view (`+0x10`), not the real object. Check `CBitmapLock`'s use of that pointer (it is what `Unlock` receives later through the view).
6. `CBitmap::HrInit(IMILBitmapSource*)` (slot 5) returns `E_FAIL` (`0x80004005`). Every concrete class must replace it; confirm which ones use `HrInitDataFromBitmapSource` instead.
