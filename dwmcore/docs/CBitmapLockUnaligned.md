# CBitmapLockUnaligned
**Base:** `CBitmapLock` (the whole base object at +0x00..+0x98) · **Implements:** as `CBitmapLock` (IMILBitmapLock view +0x48, IWICBitmapLock view +0x50 with its own vtable, IDWMPixelFormat +0x58) · **Size:** 0xB8 bytes (184; from `CBitmap::HrLockUnaligned`: `g_pProcessHeap->Alloc(184)`, `0x7FF4E1627D0`)
**Source:** export/classes/CBitmapLockUnaligned.c (4 functions)

## Purpose
A `CBitmapLock` for a client buffer that does not match the bitmap's DWORD-aligned storage. On lock it allocates a temporary aligned buffer (height rows of the DWORD-aligned stride), and for a read lock fills it from the client's bit-packed/unaligned source (`ReadUnalignedScanline`). On unlock, for a write lock, it writes the rows back into the client's buffer (`WriteUnalignedScanline`) and frees the temporary. It is used by `CBitmap::HrLockUnaligned` (the callers: `CDemandBitmap.c:250`, `CSystemMemoryBitmap.c:201`).

The aligned data it exposes through the lock (`m_pData`, `+0x80`) is the temporary buffer, so the client sees aligned rows with `m_stride` bytes each. The unaligned source is the client pointer stored at `+0xA0`.

## Field layout (extends CBitmapLock, see CBitmapLock.md)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00..+0x98 | | (CBitmapLock) | see `CBitmapLock.md`; `+0x80` = temp aligned buffer (`m_pData`), `+0x90` = lock flags, `+0x98` = bitmap view |
| +0xA0 | `BYTE*` | m_pSrc | the client's unaligned buffer (the `a10` argument of `HrInit`) |
| +0xA8 | `UINT` | m_srcStride | the client's row stride (`a8`) |
| +0xAC | `UINT` | m_srcSize | the client's buffer size (`a9`) |
| +0xB0 | `UINT` | m_bitCount | `a13` (bits per pixel of the unaligned format, passed to the scanline routines) |
| +0xB4 | `UINT` | m_bitOffset | `a12` (bit offset of the first pixel in the source row) |

The constructor (`0x7FF4E162B78`) runs the base ctor, sets `+0x80 = 0`, and installs the views: primary `CBitmapLockUnaligned::vftable{for CMILCOMBase}`, `+0x10` CMTALock view of `CBitmapLockUnaligned` (`0x7FF4E183508`), `+0x48` IMILBitmapLock (`CBitmapLock`'s table), `+0x50` IWICBitmapLock (`CBitmapLockUnaligned::vftable{for IWICBitmapLock}` @ `0x7FF4E17DFE0`), `+0x58` IDWMPixelFormat (`CBitmapLock`'s table). The primary vtable slot 3 is `CBitmapLockUnaligned::scalar deleting destructor` (`0x7FF4E162BD4`); slot 4 is `CBitmapLock::HrFindInterface`.

## Vtable
`CBitmapLockUnaligned::vftable{for CMILCOMBase}` @ `0x7FF4E177FE0`: slots 0-2 as `CBitmapLock` (folded InternalQueryInterface/AddRef/Release), slot 3 (+0x18) scalar deleting dtor `0x7FF4E162BD4`, slot 4 (+0x20) `CBitmapLock::HrFindInterface` `0x7FF4E0C5C14`.
`{for IWICBitmapLock}` @ `0x7FF4E17DFE0`: slots 0-5 are adjustor{80}/{8} thunks into `CBitmapLock`'s methods (GetSize, GetStride, GetDataPointer), slot 6 `GetPixelFormat(GUID*)` `0x7FF4E1629B0` (see CBitmapLock.md).

## Methods
### 0x7FF4E162B78 `CBitmapLockUnaligned::CBitmapLockUnaligned(void)` (ctor)
`CBitmapLock::CBitmapLock(this)`; `m_pSrc`-area: `+0x80 = 0`; views (above).

### 0x7FF4E162BD4 deleting destructor (slot 3)
`~CBitmapLockUnaligned()` then `if (flags & 1) g_pProcessHeap->Free(this)`.

### 0x7FF4E162C14 `CBitmapLockUnaligned::~CBitmapLockUnaligned(void)`
Restores the views, `UnlockUnaligned()`, then `CBitmapLock::~CBitmapLock(this)`.

### 0x7FF4E162C70 `HRESULT CBitmapLockUnaligned::HrInit(IMILBitmap *bmp, UINT w, UINT h, DXGI_FORMAT fmt, BOOL premult, ColorSpace cs, UINT bytesPerRowIgnored, UINT srcStride, UINT srcSize, BYTE *src, ULONG flags, UINT bitOffset, UINT bitCount)`
Decompile argument names are approximate; the order is taken from the stores:
```
m_pSrc = src (+0xA0); m_srcSize = srcSize (+0xAC); m_flags_dup = flags (+0x90 via base later)
m_srcStride = srcStride (+0xA8); m_bitCount = bitCount (+0xB0); m_bitOffset = bitOffset (+0xB4)
hr = HrCalcDWordAlignedScanlineStride(w, fmt, &alignedStride)           // DoStackCapture 0x6D5 (1749)
if (hr >= 0) {
    hr = WPF::HrMalloc(0, alignedStride, h, &tmp)                        // aligned buffer, DoStackCapture 0x6DE (1758)
}
cbAligned = alignedStride * h
if (hr >= 0 && (flags & 1)) {                                            // read lock: fill the temp
    for (row = 0; row < h; ++row) {
        ReadUnalignedScanline(tmp + row*alignedStride, src + row*srcStride, bitCount, bitOffset)
    }
}
hr = CBitmapLock::HrInit(this, bmp, w, h, fmt, premult, cs, alignedStride, cbAligned, tmp, flags, 0)   // ownsBuffer = 0
if (hr < 0) { DoStackCapture(hr, 0x705 (1797)); GpFree(tmp) }    // (tmp freed on failure paths)
return hr
```
Note the base is called with `ownsBuffer = 0`, so `CBitmapLock::Unlock` does not free the buffer; `UnlockUnaligned` does.

### 0x7FF4E162E5C `void CBitmapLockUnaligned::UnlockUnaligned(void)` (protected)
```
if (tmp = m_pData (+0x80)) != NULL {
    if (m_flags & 2) {                                                // write lock: copy back
        for (i = 0; i < m_height (+0x6C); ++i) {
            WriteUnalignedScanline(m_pSrc + i * m_srcStride, tmp + i * m_stride, m_bitCount, m_bitOffset)
        }
    }
}
GpFree(m_pData); m_pData = NULL
```
(The copy-back loop uses `m_height` as the count, `m_srcStride` for the destination step (`this+0xA8`), `m_stride` (`this+0x70`) for the source step, and `m_bitCount`/`m_bitOffset` for the bit packing.)

Order at unlock (from `CBitmapLock::Unlock`, which `~CBitmapLock` runs): the bitmap's `Unlock` is called by `CBitmapLock::Unlock`; `UnlockUnaligned` runs first in the destructor, before the base's unlock. The copy-back therefore happens before the bitmap sees the unlock.

## Constants
- `DoStackCapture` lines: 1749 (0x6D5, stride), 1758 (0x6DE, alloc), 1797 (0x705, HrInit failure).
- Views: `IWICBitmapLock` `{00000123-...}` (see CBitmapLock).

## Relationships
- Derived from `CBitmapLock`.
- Created by `CBitmap::HrLockUnaligned` (`CBitmap.c`, `0x7FF4E1627D0`).
- Uses `WPF::HrMalloc`, `GpFree`, `HrCalcDWordAlignedScanlineStride`, `ReadUnalignedScanline` (`0x7FF4E168110`), `WriteUnalignedScanline` (`0x7FF4E1681A8`) (both in `Globals.md`).

## Open questions
1. The name of the `HrInit` argument `a8` is used as the **aligned** stride in the base call (`v19` = `a8` output of `HrCalcDWordAlignedScanlineStride`) and as the **source** stride in the `+0xA8` store (`v13 = (unsigned)a8`, the value before it is overwritten). The decompile reuses the variable; the asm (`disasm/CBitmapLockUnaligned.asm`) must be checked before the re-implementation fixes which is which. Current reading: `+0xA8` = source stride passed by the caller, `m_stride` = aligned stride.
2. `WPF::HrMalloc(0, stride, height, &tmp)`: the first argument (0) and the 3-argument form are not verified. Check `WPF.md`.
