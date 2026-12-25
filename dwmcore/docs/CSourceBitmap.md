# CSourceBitmap
**Base:** `CSystemMemoryBitmap` (and so `CBitmap`) · **Implements (views):** `IMILBitmap` [+0x10, own table `CSourceBitmap::vftable{for IMILBitmap}` @ `0x7FF4E178830`], `IDWMCBitmapThis` [+0x18], `IDWMPixelFormat` [+0x20], `IWICBitmap` [+0x28, own table `CSourceBitmap::vftable{for IWICBitmap}` @ `0x7FF4E17EEE0`], `IMILResourceCache` [+0x30], `CMTALock` [+0x70] · **Size:** 0x120 bytes (`CSystemMemoryBitmap` 0x110 + two interface pointers at +0x110 and +0x118)
**Source:** export/classes/CSourceBitmap.c (6 functions)

## Purpose
A `CBitmap` that **wraps an `IMILBitmapSource`** (a WIC-style pixel source, possibly a decoder or another MIL bitmap) instead of owning pixels. It does not copy the source up front: it keeps the source (`+0x110`) and a queried `IMILBitmap` (`+0x118`, when the source implements it). Pixel access is forwarded:
- `CopyPixels` → the source's `CopyPixels` (IMILBitmapSource slot 7).
- `Lock` → if the source is an `IMILBitmap`, its `Lock` (slot 9); otherwise a temporary buffer is filled from the source with `CopyPixels` and handed to `CBitmap::HrLock` with the lock owning that buffer.
- `Unlock` → `CBitmap::Unlock`, then `GpFree` of the pointer at `this+0x100` (see Open questions).

It is the base of `CCompressedSourceBitmap` (`CCompressedSourceBitmap.c:8`). Its `IMILBitmap` view shares the CBitmap getters (`GetSize`, `GetPixelFormat`, `GetResolution`, `CopyPalette`, `SetPalette`, `SetResolution`, `AddDirtyRect`).

## Field layout (real object)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00..+0x10F | | (CSystemMemoryBitmap) | see `CSystemMemoryBitmap.md`: pixel pointer +0x100 (unused here, stays 0 unless the source path allocates), stride +0x108 |
| +0x110 | `IMILBitmapSource*` | m_pSource | the wrapped source (`HrInit` `AddRef`s it; dtor `Release`s it, vtable +0x10) |
| +0x118 | `IMILBitmap*` | m_pBitmapView | `QueryInterface(IID_IMILBitmap)` on the source, when available (dtor `Release`s it); ctor 0 |

Note: the `CSourceBitmap::Lock` code tests `+0x118` (`this+264` on the view, i.e. real `+0x118`) for the IMILBitmap delegation, and `CopyPixels` reads `+0x110` (real).

## Vtable
- Primary `CSourceBitmap::vftable{for CMILCOMBase}`; `{for IMILBitmap}` @ `0x7FF4E178830` (slots 0-2 thunks adjustor{16}; GetSize, GetPixelFormat, GetResolution, CopyPalette = CBitmap's; slot 7 `CSourceBitmap::CopyPixels` `0x7FF4E0F9C98`; slot 8 `GetCBitmapNoRef` `0x7FF4E14B340`; slot 9 `CSourceBitmap::Lock` `0x7FF4E0F4900`; slot 10 `CSourceBitmap::Unlock` `0x7FF4E10525C`; slots 11-13 CBitmap's SetPalette/SetResolution/AddDirtyRect).
- `{for IWICBitmap}` @ `0x7FF4E17EEE0`: the IWICBitmap view of this class (not dumped in full here; uses `CBitmap`'s IWICBitmap functions, `Lock` through the IMILBitmap view).
- `{for CMTALock}`: `CUnknownNoRefWrapper<CSourceBitmap>::vftable` (the class's own lock view; the name is the PDB's wrapper name).

## Methods
### 0x7FF4E0F426C `CSourceBitmap::CSourceBitmap(void)` (ctor)
`CSystemMemoryBitmap::CSystemMemoryBitmap(this)`; `m_pSource = NULL` (+0x110); `m_pBitmapView = NULL` (+0x118); views set to this class's tables.

### 0x7FF4E0E5E94 `CSourceBitmap::~CSourceBitmap(void)`
Restores views; `if (m_pBitmapView) m_pBitmapView->Release()` (+0x118); `if (m_pSource) m_pSource->Release()` (+0x110); `CSystemMemoryBitmap::~CSystemMemoryBitmap(this)`.

### 0x7FF4E0F4470 `HRESULT CSourceBitmap::HrInit(IMILBitmapSource *src)` (CBitmap slot 5 override)
```
if (!src) return E_INVALIDARG (0x80070057)
hr = CBitmap::HrInitDataFromBitmapSource(this, src, NULL)     // DoStackCapture 0x4D5 (1237) on failure
if (hr >= 0) src->vt[0](src, &IID_IMILBitmap, &m_pBitmapView)  // QueryInterface; result may fail silently (no check)
m_pSource = src; src->vt[1]()                                  // AddRef
return hr
```
The `QueryInterface(IID_IMILBitmap)` result is not checked, and the source pointer is stored and AddRef'd even when `HrInitDataFromBitmapSource` fails (the dtor then releases it). Note the decompile reads: `(**a2)(a2, &IID_IMILBitmap, this+35)` inside the `else` (success) branch.

### 0x7FF4E0F4900 `HRESULT CSourceBitmap::Lock(WICRect const *rc, ULONG flags, IMILBitmapLock **out)` (IMILBitmap slot 9)
```
Enter MTA lock
if (m_pBitmapView != NULL)                                     // the source is an IMILBitmap: delegate
    hr = m_pBitmapView->vt[9](m_pBitmapView, rc, flags, out)   // its own Lock
else {
    hr = CBitmap::HrCheckPixelRect(real, rc, &r)               // DoStackCapture 0x513 (1299) on failure
    if (hr >= 0) {
        stride = HrCalcDWordAlignedScanlineStride(r.width, m_format, &stride) // DoStackCapture 0x520 (1312)
        cb = r.height * stride   (must be <= 0xFFFFFFFF; else E_ARITHMETIC_OVERFLOW 0x80070216)
        temp = GpMalloc(cb)                                    // DoStackCapture 0x533 (1331) on failure (E_OUTOFMEMORY)
        hr = this->vt[7](this, rc, stride, cb, temp)           // CopyPixels from the source into temp; DoStackCapture 0x53D (1341)
        if (hr >= 0) hr = CBitmap::HrLock(real, r.width, r.height, m_format, m_premult,
                                          m_colorSpace, stride, cb, temp, flags, out, 1)  // ownsBuffer = 1; DoStackCapture 0x552 (1362)
        if (hr < 0) GpFree(temp)
    }
}
leave MTA lock
```
So a non-`IMILBitmap` source yields a lock over a **temporary copy** whose buffer the lock frees on unlock (`ownsBuffer = 1`, see `CBitmapLock.md`). The `IMILBitmap` case returns the delegate's lock directly.

### 0x7FF4E0F9C98 `HRESULT CopyPixels(WICRect const *rc, UINT stride, UINT cb, BYTE *buf)` (IMILBitmap slot 7)
Enter; `hr = m_pSource->vt[7](m_pSource, rc, stride, cb, buf)` (the source's `CopyPixels`); leave. No checks.

### 0x7FF4E10525C `HRESULT Unlock(CBitmapLock *lock)` (IMILBitmap slot 10)
```
hr = CBitmap::Unlock(real, lock)                    // DoStackCapture 0x56E (1390) on failure
GpFree(this+0x100 (real+0x100)); (this+0x100) = NULL // see Open questions
return hr
```

## Constants
- `DoStackCapture` lines: 0x4D5 (1237, HrInit), 0x513 (1299), 0x520 (1312), 0x533 (1331), 0x53D (1341), 0x552 (1362), 0x56E (1390).
- Interface IID: `IID_IMILBitmap` `{b1784d3f-8115-4763-13aa-32eddb68294a}` @ `0x7FF4E17AD50`.
- `E_INVALIDARG` `0x80070057`; `E_OUTOFMEMORY` `0x8007000E`; `E_ARITHMETIC_OVERFLOW` `0x80070216`.

## Relationships
- Derived from `CSystemMemoryBitmap`; base of `CCompressedSourceBitmap`.
- Uses `IMILBitmapSource` (CopyPixels, QueryInterface, AddRef/Release), `CBitmap::HrLock`, `CBitmap::HrCheckPixelRect`, `CBitmap::HrInitDataFromBitmapSource`, `CBitmap::Unlock`, `HrCalcDWordAlignedScanlineStride`, `GpMalloc`, `GpFree`.
- Callers of `HrLock` here: `CSourceBitmap.c:151` (the copy path).

## Open questions
1. `Unlock` frees `this+0x100` (the CSystemMemoryBitmap pixel pointer), which is never set on the source path. For the source path that pointer is NULL, so `GpFree(NULL)` is a no-op. Check whether any subclass (`CCompressedSourceBitmap`) stores a buffer there; if not, this is a leftover of a copy-buffer design and the re-implementation can drop it.
2. `HrInit` calls `QueryInterface(IID_IMILBitmap)` and ignores the HRESULT (`CSourceBitmap.c:43`). Behaviour: the view pointer is left as whatever the out-parameter was (NULL in practice, since the ctor zeroes it). Confirm that the out-param is zeroed by the QI on failure.
3. The `CUnknownNoRefWrapper<CSourceBitmap>` name for the CMTALock view is a PDB template name; the view is the ordinary `CMTALock` embedded at +0x70.
