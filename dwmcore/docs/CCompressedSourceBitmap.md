# CCompressedSourceBitmap
**Base:** `CSourceBitmap` (whole base, which is a `CSystemMemoryBitmap` and so a `CBitmap`) · **Implements:** as `CSourceBitmap` (IMILBitmap view with its own `CopyPixels` override, `IWICBitmap` view, `IMILResourceCache` view) · **Size:** 0x130 bytes (base 0x120 + the decoded-bitmap pointer at +0x120 and the WIC stream pointer at +0x128; the decompile's `this+38*8` is +0x130 when counted from the `CBitmap` view, see Field layout)
**Source:** export/classes/CCompressedSourceBitmap.c (9 functions; 443 lines)

**Coverage note:** `DecodeBitmap` (the first 60 lines), `CopyPixels`, the constructors' signatures and `GetWICStream` were read; `HrInitFromSource`, `HrInitFromPixels`, `RemoveSystemMemoryCopy` and the destructor only located.

## Purpose
A bitmap that is kept in a **compressed form** (a WIC stream of an encoded image, for example a PNG or JPEG held in memory) and **decoded on first use** into system memory. `CopyPixels` decodes the image (through the WIC imaging factory and a Microsoft-vendor decoder, `GUID_VendorMicrosoft`) when the decoded copy does not exist yet, and then serves all pixel requests from the decoded `CSystemMemoryBitmap` pixels. `RemoveSystemMemoryCopy` drops the decoded copy again to save memory (the compressed stream stays, so the bitmap can be decoded again). The compressed form is what the MIL client sent (`HrInitFromPixels` takes a raw buffer, `HrInitFromSource` takes a WIC stream).

## Field layout (added to `CSourceBitmap`)
| Offset (real object) | Type | Name | Notes |
|--------|------|------|-------|
| +0x110 | `IMILBitmapSource*` | (base, `CSourceBitmap::m_pSource`) | unused for the compressed case (NULL) |
| +0x118 | `IMILBitmap*` | (base, `CSourceBitmap::m_pBitmapView`) | |
| +0x120 | `void*` | m_decoded? | the decoded-bitmap reference (`this+32` QWORD in the `CSystemMemoryBitmap` view = +0x100 real; the decode writes `*(this+0x100)` the pixel pointer). `CopyPixels` tests `*((QWORD*)this+32)` (view) = `real+0x110` |
| +0x130 (view `this+38`) | `IWICStream*` | m_pStream | the compressed WIC stream (`GetWICStream` returns it; `DecodeBitmap` reads it) |

(Offsets follow the decompile: `*((_QWORD *)this + 38)` in the `CBitmap`-relative view is the WIC stream; `this+32` is the decoded source pointer; the base's `+0x110`/`+0x118` are `CSourceBitmap`'s source and view pointers. The exact field names are a working assumption.)

## Methods
### 0x7FF4E101814 `CCompressedSourceBitmap(void *data, ULONG size)` (ctor from a buffer)
Creates the WIC stream over the buffer (`HrInitFromPixels`-style), stores it at `this+0x130`, base ctor `CSourceBitmap::CSourceBitmap(this)`.

### 0x7FF4E164720 `CCompressedSourceBitmap(void)` (default ctor)
`CSourceBitmap::CSourceBitmap(this)`; stream NULL.

### 0x7FF4E1018BC `HRESULT HrInitFromSource(IWICStream *stream, double dpiX, double dpiY, MilPixelFormat *fmt, UINT *w, UINT *h)` (summary)
Keeps the stream, reads the image header (width, height, pixel format, resolution) through a WIC decoder, sets the base bitmap's size, format and resolution (`CBitmap` fields). Not read in full.

### 0x7FF4E1647B0 `HRESULT HrInitFromPixels(void *data, ULONG size, double dpiX, double dpiY, MilPixelFormat *fmt, UINT *w, UINT *h)` (summary)
Creates a WIC stream over the caller's buffer, then as above. Not read in full.

### 0x7FF4E10310C `HRESULT DecodeBitmap(void)`
```
if (!m_pStream) return E_FAIL (0x80004005 from the decompile's -2147467259)
hr = WICCreateImagingFactory_Proxy_0()                              // DoStackCapture 1606 (0x646) on failure
m_pStream->vt[5](stream, 0, 0, 0)                                    // seek to the start (IWICStream::Seek position 0)
hr = factory->CreateDecoderFromStream(stream, &GUID_VendorMicrosoft, 0, &decoder)   // DoStackCapture 1611 (0x64B)
if (!decoder) E_FAIL, DoStackCapture 1612 (0x64C)
hr = decoder->vt[13]( ... GetFrame(0, &frame) )                     // DoStackCapture 1614 (0x64E)
... GetSize / GetPixelFormat / CopyPixels into a new CSystemMemoryBitmap pixel buffer (not read in full)
```
(The decoder is created with the Microsoft vendor GUID, so the built-in WIC codec is used.)

### 0x7FF4E105940 `HRESULT CopyPixels(WICRect const *rc, UINT stride, UINT cb, BYTE *buf)` (IMILBitmap slot 7 override)
```
Enter MTA lock
if (decoded pixels exist (view +0x100 != NULL)) OR (hr = DecodeBitmap() >= 0):
    hr = CSystemMemoryBitmap::...CopyPixels (the decoded copy's CopyPixels: CBitmap::CopyPixels path)
Leave
```
The decode is lazy: the first pixel request decodes the whole image into the `CSystemMemoryBitmap` storage (pixel pointer at `real+0x100`), and later requests read the decoded pixels.

### 0x7FF4E1059F8 `HRESULT RemoveSystemMemoryCopy(void)` (summary)
Releases the decoded pixel buffer (`GpFree`, `real+0x100 = NULL`), keeping the stream so that the next `CopyPixels` decodes again.

### 0x7FF4E1191D0 `~CCompressedSourceBitmap(void)` (summary)
Releases the WIC stream and the decoded buffer, then `CSourceBitmap::~CSourceBitmap`.

### 0x7FF4E1648E0 `HRESULT GetWICStream(void *data, ULONG size)` (summary)
Returns the stream (the decompile's parameters are the buffer for a new stream); not read in full.

## Constants
- `GUID_VendorMicrosoft` `{f0e749ca-edef-4589-a73a-ee0e626a2a2b}` @ `0x7FF4E17F9E8` (decoder vendor GUID, the built-in Microsoft codecs).
- `DoStackCapture` lines: 1606 (0x646, factory), 1611 (0x64B, decoder), 1612 (0x64C, no decoder), 1614 (0x64E, frame), plus the CopyPixels failure lines.
- `E_FAIL` `0x80004005` (no stream); the decompile's value `-2147467259` is this HRESULT.

## Relationships
- Base: `CSourceBitmap` (`CSourceBitmap.md`), therefore `CSystemMemoryBitmap` → `CBitmap`.
- Uses `WICCreateImagingFactory_Proxy_0` (WIC), the decoder interfaces, `CSystemMemoryBitmap` pixel storage, `CMTALock`.
- Created by the MIL bitmap creation commands for encoded images (outside this group).

## Open questions
1. The exact `CBitmap`-relative offsets of the decoded pixel pointer (`this+32` view = `real+0x100`, which the base `CSystemMemoryBitmap` uses as its pixel pointer) and of the WIC stream (`this+38` = `real+0x130`): the object is 0x138 bytes if the stream pointer is at +0x130; verify the constructor's allocation size.
2. `DecodeBitmap` continues after line 60 (GetFrame, the size/format read and the copy into the system-memory buffer); read the remainder before fixing the re-implementation's decode path.
3. The HRESULT in `DecodeBitmap`'s first early-out is `E_FAIL`, which I checked against the value `-2147467259` = `0x80004005`.
