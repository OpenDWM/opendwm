# CMILBitmapSourceFromWic
**Base:** `CMILCOMBase` (primary, +0x00) with views `IMILBitmapSource` [+0x08 view, `CMILBitmapSourceFromWic::vftable{for IMILBitmapSource}` @ `0x7FF4E17E0C0`], `IWICBitmapSource` [+0x10 view, `vftable{for IWICBitmapSource}` @ `0x7FF4E183590`], `CMTALock` [`0x7FF4E183588`] · **Implements:** `IMILBitmapSource`, `IWICBitmapSource`, `IUnknown` · **Size:** not stated by the allocation in this file (fields used reach +0x18 plus the views; the object is allocated by the WIC import path, outside this group)
**Source:** export/classes/CMILBitmapSourceFromWic.c (11 functions; 248 lines)

## Purpose
The **adapter from a WIC bitmap source to a MIL bitmap source**: it wraps an `IWICBitmapSource` (a WIC decoder, converter or palette-bearing source) and exposes it through the MIL `IMILBitmapSource` interface, with the palette queries mapped to `IWICPalette`/`IMILPalette`. Clients of the MIL API (the redirected surface and the `CBitmap::HrInitDataFromBitmapSource` path) use it to read WIC sources without knowing the WIC type. It holds the WIC source (AddRef'd in the ctor) and a second reference to the same source through its `IMILBitmapSource`-side pointer (`this+8`/`this+0x10` slots).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (CMILCOMBase) | |
| +0x08 | `void*` | vptr (IMILBitmapSource view) | `CMILBitmapSourceFromWic::vftable{for IMILBitmapSource}` |
| +0x10 | `void*` | vptr (IWICBitmapSource view) | `CMILBitmapSourceFromWic::vftable{for IWICBitmapSource}` |
| +0x18 | `IWICBitmapSource*` | m_pWicSource | the wrapped WIC source (ctor argument, `AddRef`'d; `Release`d by the dtor) |

(The decompile's `this+8`, `this+16`, and `this+24` pointer reads are the view pointers; the `IWICBitmapSource` calls go through `this+16` with `lpVtbl` slots.)

## Vtable
- `{for IMILBitmapSource}` @ `0x7FF4E17E0C0`: slot 7 `CopyPixels` `0x7FF4E164BE8`, GetSize `0x7FF4E164DA0`, GetPixelFormat `0x7FF4E164E78`, GetResolution `0x7FF4E164F24`, CopyPalette `0x7FF4E164CDC`, GetCBitmapNoRef `0x7FF4E14B340` (returns NULL: the source is not a `CBitmap`).
- `{for IWICBitmapSource}` @ `0x7FF4E183590`: the WIC-side view (`GetPixelFormat(GUID*)` `0x7FF4E164E14`, `CopyPalette(IWICPalette*)` `0x7FF4E164C78`).

## Methods
### 0x7FF4E164A30 `CMILBitmapSourceFromWic(IWICBitmapSource *wic)` (ctor)
`CMILCOMBase::CMILCOMBase(this)`; the view vptrs; `m_pWicSource = wic`; `wic->AddRef()`.

### 0x7FF4E164AF0 `~CMILBitmapSourceFromWic(void)`
Restores the views; `m_pWicSource->Release()` (vt[2]); `CMILCOMBase::~CMILCOMBase`.

### 0x7FF4E164B58 `HrFindInterface(REFIID riid, void **ppv)`
`IMILBitmapSource` -> the IMILBitmapSource view (`this+8`); `IWICBitmapSource` -> the WIC view (`this+16`); otherwise `E_NOINTERFACE`.

### 0x7FF4E164BE8 `HRESULT CopyPixels(WICRect const *rc, UINT stride, UINT cb, BYTE *buf)` (IMILBitmapSource slot 7)
`return m_pWicSource->vt[?](rc, stride, cb, buf)`: the WIC `IWICBitmapSource::CopyPixels` (slot 7 of the WIC vtable, +0x38 in the decompile). No conversion: the stride and the rectangle are passed through; the WIC source is responsible for the format.

### 0x7FF4E164DA0 `HRESULT GetSize(UINT *w, UINT *h)` (IMILBitmapSource slot 3)
Forwards to `IWICBitmapSource::GetSize` (WIC slot 3).

### 0x7FF4E164E14 `GetPixelFormat(GUID *out)` (WIC view) and 0x7FF4E164E78 `GetPixelFormat(MilPixelFormat *out)` (MIL view)
The WIC form forwards `GetPixelFormat` (WIC slot 4). The MIL form calls the WIC GUID form and converts the GUID to a MIL pixel format (`HrWicPfToMil`); on a conversion failure it reports `DoStackCapture` (line 0x...), returning the error.

### 0x7FF4E164F24 `HRESULT GetResolution(double *x, double *y)` (IMILBitmapSource slot 5)
Forwards to `IWICBitmapSource::GetResolution` (WIC slot 5, +40 in the decompile).

### 0x7FF4E164C78 `HRESULT CopyPalette(IWICPalette *dst)` (WIC view)
Forwards to the wrapped source's palette copy (WIC slot 12 in the decompile, `+48`).

### 0x7FF4E164CDC `HRESULT CopyPalette(IMILPalette *dst)` (MIL view)
```
hr = m_pWicSource->QueryInterface(IID_IWICPalette, &wicPal)      // the WIC palette of the source
hr = dst->vt[6](dst, wicPal-as-IMILPalette)                     // copy into the MIL palette (DoStackCapture 0x... on failure)
wicPal->Release()
```
(The decompile's `v10` is the temporary palette pointer; it is released at the end.)

### 0x7FF4E14B340 `GetCBitmapNoRef(CBitmap **out)`
`*out = NULL` (the source is not a `CBitmap`, so no direct bitmap access).

## Constants
- `IID_IMILBitmapSource` `{7543696a-bc8d-46b0-5f81-8d95728972be}` @ `0x7FF4E17C268`; `IID_IWICBitmapSource` `{00000120-a8f2-4877-ba0a-fd2b6645fb94}` @ `0x7FF4E17C278`.
- WIC vtable slot numbers used by the forwarders: `GetSize` 3, `GetPixelFormat` 4, `GetResolution` 5, `CopyPixels` 7, `CopyPalette` 12 (from the decompile's `+24`, `+32`, `+40`, `+56`, `+48` byte offsets; standard `IWICBitmapSource`/`IWICPalette` layouts).

## Relationships
- Created by the WIC import paths (outside this group; see `CBitmap::HrInitDataFromBitmapSource`, which accepts any `IMILBitmapSource`).
- Uses `HrWicPfToMil` (Globals, pixel-format conversion).
- The `CBitmap` path treats it as an opaque source (`GetCBitmapNoRef` returns NULL).

## Open questions
1. The DoStackCapture line for `GetPixelFormat(MilPixelFormat*)` and `CopyPalette(IMILPalette*)` (the decompile's `v6`/`v7`): read the exact numbers from the file (`CMILBitmapSourceFromWic.c` lines 60-120).
2. The object size: the allocation is not in this file. Find the caller that creates it (search `CMILBitmapSourceFromWic::CMILBitmapSourceFromWic`).
