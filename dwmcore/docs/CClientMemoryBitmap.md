# CClientMemoryBitmap
**Base:** `CSystemMemoryBitmap` (and so `CBitmap`) · **Implements (views):** `IMILBitmap` [+0x10, CSystemMemoryBitmap's table], `IDWMCBitmapThis` [+0x18], `IDWMPixelFormat` [+0x20], `IWICBitmap` [+0x28, own table `CClientMemoryBitmap::vftable{for IWICBitmap}` @ `0x7FF4E17E7E0`], `IMILResourceCache` [+0x30, own table `CClientMemoryBitmap::vftable{for CMILResourceCache}` @ `0x7FF4E17AD00`], `CMTALock` [+0x70, own table @ `0x7FF4E17E840`] · **Size:** 0x110 bytes (same layout as `CSystemMemoryBitmap`; the pixel pointer at +0x100 is client-owned here)
**Source:** export/classes/CClientMemoryBitmap.c (3 functions) · this class is also the owner of the IWICBitmap and IMILResourceCache views that every `CBitmap` shares (see the `CBitmap` ctor).

## Purpose
A `CBitmap` over a **client-supplied** pixel buffer: the caller (a client of `MIL`, e.g. the `udwm` `CMilSlaveResource` or a bitmap from a surface) provides the data pointer and stride, and the bitmap does not own or free it. The dtor clears the pointer before the base dtor so `GpFree` is not called on client memory. `SourceState()` reports whether the buffer is still missing.

Its IWICBitmap and IMILResourceCache views are the ones `CBitmap` uses for those interfaces (the vtables are named under `CClientMemoryBitmap` because it is the class whose functions implement them: the `IWICBitmap` slots are CBitmap's functions reached through `CClientMemoryBitmap::vftable{for IWICBitmap}`, see `CBitmap.md`).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00..+0xFC | | (CBitmap) | see `CBitmap.md` |
| +0x100 | `BYTE*` | m_pPixels | client buffer; **not** freed by this class |
| +0x108 | `UINT` | m_stride | client's row stride |

## Vtable
Primary `CClientMemoryBitmap::vftable{for CMILCOMBase}` (slot 3 = `CClientMemoryBitmap::vector deleting destructor`). Secondary tables:
- `{for IMILBitmap}` → `CSystemMemoryBitmap::vftable{for IMILBitmap}` (Lock is `CSystemMemoryBitmap::Lock`).
- `{for IWICBitmap}` @ `0x7FF4E17E7E0`: QI/AddRef/Release thunks (adjustor{40}) to CBitmap; GetSize/GetResolution/CopyPixels/SetResolution thunks (adjustor{24}); `GetPixelFormat(GUID*)` `0x7FF4E162380`; `CopyPalette(IWICPalette*)` `0x7FF4E14B2B0`; `Lock(WICRect const*, ULONG, IWICBitmapLock**)` `0x7FF4E16264C`; `SetPalette(IWICPalette*)` `0x7FF4E1624AC`. (These are the same functions as the `CBitmap` IWICBitmap view, see `CBitmap.md`.)
- `{for CMILResourceCache}` @ `0x7FF4E17AD00`: the cache view (`CMILResourceCache` methods).
- `{for CMTALock}` @ `0x7FF4E17E840`: deleting destructor thunk (adjustor{112}).

## Methods
The primary vtable also has `SourceState` at slot 6 (+0x30, `0x7FF4E0C4720`) and `CSystemMemoryBitmap::HrInit(IMILBitmapSource*)` at slot 5 (+0x28).

### 0x7FF4E0DD028 `HRESULT CClientMemoryBitmap::HrInit(UINT w, UINT h, DXGI_FORMAT fmt, BOOL premult, ColorSpace cs, UINT cbBuffer?, BYTE *data, UINT stride)`
```
if (w == 0 || h == 0 || data == NULL || stride == 0) { hr = E_INVALIDARG; DoStackCapture(hr, 1076); return hr }  // 0x80070057
if (h >= 0x7FFFFFFF / stride) { hr = E_INVALIDARG; DoStackCapture(hr, 1081) }
hr = HrCheckBufferSize(fmt, stride, w, h, cbBuffer)            // DoStackCapture 1090 on failure
m_width = w; m_height = h; m_premult = premult; m_format = fmt; m_colorSpace = cs
m_pPixels = data (+0x100); m_stride = stride (+0x108)
```
(The decompile's argument list is `(w, h, fmt, premult, cs, a7, data (a8), stride (a9))`; `a7` is the buffer size passed to `HrCheckBufferSize`.)

### 0x7FF4E0C4720 `BOOL CClientMemoryBitmap::SourceState(void) const`
`return m_pPixels == NULL` (+0x100). True while the client has not provided (or has released) the buffer.

### 0x7FF4E0DCEC0 `CClientMemoryBitmap::~CClientMemoryBitmap(void)`
```
m_pPixels = NULL                                               // never freed here
restore views (CMILCOMBase, IMILBitmap = CSystemMemoryBitmap, IDWMCBitmapThis = CBitmap, IDWMPixelFormat = CSystemMemoryBitmap, IWICBitmap and CMILResourceCache = own, CMTALock = own)
CSystemMemoryBitmap::~CSystemMemoryBitmap(this)                // then CBitmap's dtor (GpFree(NULL) is a no-op)
```

## Constants
- `DoStackCapture` lines: 1076 (0x434), 1081 (0x439), 1090 (0x442).
- `0x7FFFFFFF` overflow guard.

## Relationships
- Derived from `CSystemMemoryBitmap` (`CSystemMemoryBitmap.md`), therefore `CBitmap`.
- Uses `HrCheckBufferSize`, `DoStackCapture`.
- Created by client-side paths (the MIL command for a bitmap with client memory; see `dwmcore.md` once written) and its IWICBitmap/IMILResourceCache views are used by `CBitmap::Lock` and the device cache.

## Open questions
1. The `HrInit` parameter that is passed as `a7` to `HrCheckBufferSize` (the buffer size) is not named by the PDB signature (the signature has `uint` before `void*`). Confirm the caller in the command handler (MIL bitmap create with client memory).
2. The views that reach `CBitmap` methods through `CClientMemoryBitmap`'s vtables show `adjustor` thunks to `CBitmap`'s IWICBitmap functions; the names in `vtables.txt` (`CCompressedSourceBitmap::AddRef` adjustor{40}, `CBitmap::QueryInterface`) show that the table is shared. Nothing to resolve; noted.
