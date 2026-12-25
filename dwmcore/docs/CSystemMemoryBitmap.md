# CSystemMemoryBitmap
**Base:** `CBitmap` (whole base at +0x00..+0xFC) · **Implements (views):** `IMILBitmap` [+0x10, own vtable `CSystemMemoryBitmap::vftable{for IMILBitmap}` @ `0x7FF4E1787C0`], `IDWMCBitmapThis` [+0x18, CBitmap's], `IDWMPixelFormat` [+0x20, own vtable @ `0x7FF4E17A6D0`], `IWICBitmap` [+0x28, CClientMemoryBitmap's table], `IMILResourceCache` [+0x30, CClientMemoryBitmap's table], `CMTALock` [+0x70, own table @ `0x7FF4E17E838`] · **Size:** 0x110 bytes (CBitmap 0x100 + pixel pointer `+0x100` + stride `+0x108`; the allocation site for a system-memory bitmap is `CDemandBitmap`/`CCaptureBitmap`/`CSystemMemoryBitmap::...`, sized by the caller; `CCaptureBitmap.c:313` uses `CSystemMemoryBitmap::CSystemMemoryBitmap(v11)`)
**Source:** export/classes/CSystemMemoryBitmap.c (6 functions)

## Purpose
A `CBitmap` whose pixels live in ordinary process memory allocated by this object (`WPF::HrMalloc`, freed with `GpFree`). It is the standard in-memory bitmap: `CDemandBitmap` derives from it, `CClientMemoryBitmap` derives from it (client-owned buffer), and `CCaptureBitmap` creates it. It supplies the concrete `Lock` (IMILBitmap slot 9) that picks `CBitmap::HrLock` (aligned) or `CBitmap::HrLockUnaligned` (bit-misaligned), and `HrInit` variants that allocate the buffer.

## Field layout (real object)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00..+0xFC | | (CBitmap) | see `CBitmap.md`: width +0xB8, height +0xBC, dpi +0xC0/+0xC4, format +0xC8, premult +0xCC, colour space +0xD0, palette +0xD8, lock state +0xE0, dirty list +0xE8..+0xFC |
| +0x100 | `BYTE*` | m_pPixels | pixel buffer (`WPF::HrMalloc(0, stride, height, &buf)`); freed in dtor with `GpFree`; NULL initially (ctor) |
| +0x108 | `UINT` | m_stride | DWORD-aligned row stride in bytes (`HrCalcDWordAlignedScanlineStride`); ctor 0 |

## Vtable
Primary `CSystemMemoryBitmap::vftable{for CMILCOMBase}` (slots as `CBitmap`'s primary; the deleting destructor is `CSystemMemoryBitmap`'s). Its IMILBitmap view (`0x7FF4E1787C0`) is `CBitmap`'s with two entries overridden:
- slot 9 (+0x48) `Lock` = `CSystemMemoryBitmap::Lock` (`0x7FF4E0C5634`), see Methods.
- The remaining slots are the `CBitmap` entries (`GetSize` 0x7FF4E0C0F40, `GetPixelFormat` 0x7FF4E0E5530, `GetResolution` 0x7FF4E0EF554, `CopyPalette` 0x7FF4E162400, `CopyPixels` 0x7FF4E162144, `GetCBitmapNoRef` 0x7FF4E14B340, `Unlock` 0x7FF4E0C55B0, `SetPalette` 0x7FF4E162570, `SetResolution` 0x7FF4E162738, `AddDirtyRect` 0x7FF4E0B48A4).
- `IDWMPixelFormat` view (`0x7FF4E17A6D0`): `GetPixelFormat(DXGI_FORMAT*)`, `HasPremultipliedAlpha`, `GetColorSpace` (CBitmap's functions), see `CBitmap.md`.

## Methods
### 0x7FF4E0DCFB0 `CSystemMemoryBitmap::CSystemMemoryBitmap(void)` (ctor)
`CBitmap::CBitmap(this)`; `m_stride = 0`; `m_pPixels = NULL`; views set to this class's `IMILBitmap`, `IDWMPixelFormat`, `CMTALock` vtables (IDWMCBitmapThis, IWICBitmap and the cache views are the CClientMemoryBitmap/CBitmap ones).

### 0x7FF4E0DCE08 `CSystemMemoryBitmap::~CSystemMemoryBitmap(void)`
Restores the views; `if (m_pPixels) GpFree(m_pPixels)`; `CBitmap::~CBitmap(this)`.

### 0x7FF4E0F9BE8 `HRESULT CSystemMemoryBitmap::HrInit(UINT w, UINT h, DXGI_FORMAT fmt, BOOL premult, ColorSpace cs, int)` (direct init)
```
hr = HrCalcDWordAlignedScanlineStride(w, fmt, &stride)          // DoStackCapture 235 (0xEB)
hr = WPF::HrMalloc(0, stride, h, &m_pPixels)                    // DoStackCapture 242 (0xF2)
m_width = w; m_height = h; m_premult = premult; m_format = fmt; m_colorSpace = cs (+0xD0)
m_stride = stride (+0x108)
```
Note: the decompile passes `(0, stride, h, a1+256, ...)`, so the buffer lives at `+0x100`. The trailing `int` argument is the colour space (stored at `+0xD0`). Resolution, palette and dirty list are not touched here (constructor values).

### 0x7FF4E1645F4 `HRESULT CSystemMemoryBitmap::HrInit(IMILBitmapSource *src)` (CBitmap slot 5 override)
```
if (!src) return E_INVALIDARG (0x80070057)
hr = CBitmap::HrInitDataFromBitmapSource(this, src, NULL)      // size, format, premult, colour space, resolution, palette
if (hr >= 0) hr = HrCalcDWordAlignedScanlineStride(m_width, m_format, &m_stride)
if (hr >= 0) hr = WPF::HrMalloc(0, m_stride, m_height, &m_pPixels)
if (hr >= 0) {
    rc = {0, 0, m_width, m_height}
    hr = src->vt[7](src, &rc, m_stride, m_stride * m_height, m_pPixels)     // IMILBitmapSource::CopyPixels
}
return hr
```
(Hex-Rays shows `(*a2)[7](a2, &rc, stride, stride*h, buf)` = `CopyPixels`. The stride used is `m_stride` and the byte count is `stride*height`.)

### 0x7FF4E0F9E8C `HRESULT UnsafeUpdateFromSource(IMILBitmapSource *src, MilRectU &rc, UINT x, UINT y)`
Copies a rectangle of `src` into the buffer at `(x, y)` without locking (caller holds the bitmap). `bpp = pixel format bits; bytesPerPixel = bpp >> 3` (the function uses the 8/32/64/128-bpp table, see `CBitmap.md`).
```
srcRect = {rc.left, rc.top, rc.right - rc.left, rc.bottom - rc.top}
dst     = m_pPixels + x * bytesPerPixel + y * m_stride
cb      = rcWidth * bytesPerPixel + m_stride * (rcHeight - 1)
hr = src->vt[7](src, &srcRect, m_stride, cb, dst)              // CopyPixels: DoStackCapture 210 (0xD2)
```
(The argument order in the decompile: `vt[7](a2, v14, stride, cb, dst)`.)

### 0x7FF4E0C5634 `HRESULT CSystemMemoryBitmap::Lock(WICRect const *rc, ULONG flags, IMILBitmapLock **out)` (IMILBitmap slot 9)
```
Enter MTA lock
hr = CBitmap::HrCheckPixelRect(real, rc, &r)                    // DoStackCapture 84 (0x54) on error (continues with the clamped r)
bpp = bits per pixel of m_format (table in CBitmap.md; 0 = unsupported)
x0bits = r.left * bpp                                          // bit offset of the first pixel in its row
if (hr < 0) goto leave
w = r.right - r.left; h = r.bottom - r.top
data = m_pPixels + (x0bits / 8) + r.top * m_stride
if ((x0bits & 7) == 0) {                                       // byte-aligned start
    if (h == 0) bytesNeeded = 0 else bytesNeeded = m_stride*(h-1) + (w*bpp + 7)/8
    hr = CBitmap::HrLock(real, w, h, m_format, m_premult, m_colorSpace,
                         m_stride, bytesNeeded, data, flags, out, 0)   // DoStackCapture 122 (0x7A) on failure
} else {                                                        // bit-misaligned start
    bitCount = r.right * bpp - x0bits                           // bits per row
    bytesNeeded = (h ? m_stride*(h-1) + ((r.right*bpp - x0bits ...)/8 ...) : 0)
    hr = CBitmap::HrLockUnaligned(real, w, h, m_format, m_premult, m_colorSpace,
                                  x0bits & 7, bitCount, m_stride, bytesNeeded, data, flags, out)
                                                                 // DoStackCapture 145 (0x91) on failure
}
leave Leave MTA lock
```
The `bytesNeeded` for the unaligned branch is computed from the row's bit count (the `v24` expression: `stride*(h-1) + (w*bpp+7)/8`, with the bit count `right*bpp`-based value as the per-row span; the exact expression is in the asm and not fully verified).

## Constants
- DXGI formats and bpp mapping: as `CBitmap.md`.
- `DoStackCapture` lines: 84 (0x54, `HrCheckPixelRect`), 122 (0x7A), 145 (0x91), 210 (0xD2, UnsafeUpdateFromSource), 235 (0xEB, HrInit stride), 242 (0xF2, HrInit alloc), 300 (0x12C, HrInit(source) CopyPixels failure, decompile `v6 = 300`).
- `HrMalloc(0, stride, height, &buf)` from `WPF`.

## Relationships
- Base of `CDemandBitmap` (`CDemandBitmap.c:5`), `CClientMemoryBitmap` (`CClientMemoryBitmap.md`), `CSourceBitmap` (`CSourceBitmap.md`, which inherits from it), `CCaptureBitmap` creates it (`CCaptureBitmap.c:313`).
- Calls `CBitmap::HrLock`, `CBitmap::HrLockUnaligned`, `CBitmap::HrInitDataFromBitmapSource`, `CBitmap::HrCheckPixelRect`, `HrCalcDWordAlignedScanlineStride`, `WPF::HrMalloc`, `GpFree`.
- Lock callers of `HrLock`: `CSystemMemoryBitmap.c:105`, `CDemandBitmap.c:319`; `HrLockUnaligned`: `CSystemMemoryBitmap.c:201`, `CDemandBitmap.c:250`.

## Open questions
1. The stride/size argument of `HrLockUnaligned` (`v23 - v12`, `v24`) mixes the bit count and the byte size; check the asm at `CSystemMemoryBitmap::Lock` (`0x7FF4E0C5634`) before fixing the re-implementation's expression.
2. `HrInit(uint,uint,DXGI_FORMAT,bool,ColorSpace,int)` takes an `int` last argument that is stored at `+0xD0` (colour space). Verify the callers pass a colour space there.
