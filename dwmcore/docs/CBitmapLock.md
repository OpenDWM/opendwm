# CBitmapLock
**Base:** `CMILCOMBase` (+0x00) · **Implements (views):** `IMILBitmapLock` [+0x48], `IWICBitmapLock` [+0x50, vtable `CBitmapLockUnaligned::vftable{for IWICBitmapLock}`], `IDWMPixelFormat` [+0x58]; `IMILCBitmapLock` answered by `HrFindInterface` with the real object; `CMTALock` [+0x10] · **Size:** 0xA0 bytes for `CBitmapLock` (last field `+0x98`); `CBitmap::HrLock` allocates 160 (`0xA0`) bytes from `WPF::g_pProcessHeap` · **Derived:** `CBitmapLockUnaligned` (0xB8 bytes)
**Source:** export/classes/CBitmapLock.c (15 functions)

## Purpose
A lock on a bitmap's pixels, handed to the client (through `IMILBitmapLock`/`IWICBitmapLock`) by `CBitmap::Lock` / `HrLock`. The lock holds:
- the bitmap it locks (a referenced `IMILBitmap` view pointer, released in `Unlock`),
- the locked rectangle's size, stride, DXGI format, premultiplied flag and colour space,
- the data pointer and the buffer size, and the lock flags (read `1` / write `2`).

It is the "aligned" lock: the data pointer points into the bitmap's own storage. `CBitmapLockUnaligned` derives from it for the case where the client's buffer is not DWORD-aligned (it copies through a temporary aligned buffer).

Lifetime: created by `CBitmap::HrLock` with refcount 1 (the bitmap's `CBitmapLockState` is taken before creation). `Unlock` (`CBitmapLock::Unlock`, protected) runs the bitmap's unlock and releases the bitmap reference; it is called by the destructor. The client's `Release` deletes the lock.

Threads: `CMTALock` at `+0x10` guards the accessors.

## Field layout (real object)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (CMILCOMBase) | `CBitmapLock::vftable{for CMILCOMBase}` @ `0x7FF4E177FB8` |
| +0x08 | `int` | m_cRef | COM refcount |
| +0x10 | `CMTALock` | m_lock | MTA lock (view `CBitmapLock::vftable{for CMTALock}` @ `0x7FF4E17DFD8`, adjustor{16}) |
| +0x48 | `void*` | vptr (IMILBitmapLock view) | `CBitmapLock::vftable{for IMILBitmapLock}` @ `0x7FF4E17E018` |
| +0x50 | `void*` | vptr (IWICBitmapLock view) | `CBitmapLockUnaligned::vftable{for IWICBitmapLock}` @ `0x7FF4E17DFE0` |
| +0x58 | `void*` | vptr (IDWMPixelFormat view) | `CBitmapLock::vftable{for IDWMPixelFormat}` @ `0x7FF4E17AA80` |
| +0x60 | `int` | m_valid | 1 after `HrInit`; `CheckValid` returns `WRONGSTATE` when 0; cleared by `Unlock` |
| +0x64 | `int` | m_ownsBuffer | the `a12` argument of `HrInit`; when non-zero, `Unlock` frees the data with `GpFree` (the aligned path passes 0) |
| +0x68 | `UINT` | m_width | |
| +0x6C | `UINT` | m_height | |
| +0x70 | `UINT` | m_stride | bytes per row of the data buffer |
| +0x74 | `DXGI_FORMAT` | m_format | |
| +0x78 | `BYTE` | m_premultiplied | |
| +0x7C | `ColorSpace` | m_colorSpace | |
| +0x80 | `BYTE*` | m_pData | data pointer (into the bitmap, or the temporary buffer of the unaligned lock) |
| +0x88 | `UINT` | m_cbBuffer | buffer size in bytes (`height * stride` for the aligned path) |
| +0x90 | `UINT` | m_flags | lock flags: `1` = read, `2` = write (`GetFlags`) |
| +0x98 | `IMILBitmap*` | m_pBitmap | the bitmap's IMILBitmap view, `AddRef`'d in `HrInit` and released in `Unlock` |

## Vtable
**Primary (`CBitmapLock::vftable{for CMILCOMBase}` @ `0x7FF4E177FB8`):** slot 0-2 QI/AddRef/Release (`CBitmapColorKey::QueryInterface`, `CMilSlaveResource::AddRef`, `CSlaveHWndRenderTarget::Release` folded bodies = InternalQueryInterface/AddRef/Release); slot 3 (+0x18) `CBitmapLock::scalar deleting destructor` `0x7FF4E0C5A78`; slot 4 (+0x20) `HrFindInterface` `0x7FF4E0C5C14`.

**IMILBitmapLock view (+0x48):** slots 0-2 thunks (adjustor{72}); slot 3 (+0x18) `GetSize(UINT*, UINT*)` `0x7FF4E10D778`; slot 4 (+0x20) `GetStride(UINT*)` `0x7FF4E0C5B78`; slot 5 (+0x28) `GetDataPointer(UINT *cb, BYTE **pp)` `0x7FF4E0C5500`; slot 6 (+0x30) `GetPixelFormat(MilPixelFormat::Enum*)` `0x7FF4E162A40`.

**IWICBitmapLock view (+0x50, CBitmapLockUnaligned's vtable):** slot 0-2 thunks (adjustor{80}); slots 3-5 thunks (adjustor{8}) to the IMILBitmapLock methods above; slot 6 (+0x30) `GetPixelFormat(GUID*)` `0x7FF4E1629B0`.

**IDWMPixelFormat view (+0x58):** slot 3 (+0x18) `GetPixelFormat(DXGI_FORMAT*)` `0x7FF4E0C5CCC`; slot 4 (+0x20) `HasPremultipliedAlpha()` `0x7FF4E162AE0`; slot 6 (+0x30) `GetColorSpace()` `0x7FF4E162B2C`. (Slot 5 and slot 7 are folded bodies not belonging to this class.)

**CMTALock view (+0x10):** the deleting destructor thunk (adjustor{16}).

## Methods
Views: the IMILBitmapLock and IDWMPixelFormat methods receive the view pointer (real+0x48 / real+0x58); the code subtracts the view offset to reach the real object and the lock (`(this-56) & mask` is the CMTALock at real+0x10).

### 0x7FF4E0C547C `CBitmapLock::CBitmapLock(void)` (ctor)
`CMILCOMBase(this)`; `CMTALock(this+0x10)`; vptr views at +0x48, +0x50, +0x58 and the primary; `m_valid = 0` (+0x60); `m_ownsBuffer = 0` (+0x64); `m_pBitmap = NULL` (+0x98).

### 0x7FF4E0C5AB8 `CBitmapLock::~CBitmapLock(void)`
Restores the views, `Unlock()`, `CMTALock::~CMTALock(this+0x10)`, `CMILCOMBase::~CMILCOMBase(this)`.

### 0x7FF4E0C5B24 `void CBitmapLock::Unlock(void)` (protected)
```
if (m_pBitmap) {
    m_pBitmap->vt[10](m_pBitmap, this)     // IMILBitmap::Unlock(CBitmapLock*): CBitmap releases the lock state
    m_pBitmap->vt[2]()                     // Release the bitmap reference
    m_pBitmap = NULL
    if (m_ownsBuffer) { GpFree(m_pData); m_pData = NULL }
}
m_valid = 0
```
(`vt[10]` is the IMILBitmap view slot at +0x50, which is `CBitmap::Unlock`/`CSystemMemoryBitmap` override; `vt[2]` is `Release`.)

### 0x7FF4E0C5990 `HRESULT CBitmapLock::HrInit(IMILBitmap *bmp, UINT w, UINT h, DXGI_FORMAT fmt, BOOL premult, ColorSpace cs, UINT stride, UINT cbBuffer, BYTE *data, ULONG flags, int ownsBuffer)`
```
hr = HrCheckBufferSize(fmt, stride, w, h, cbBuffer)           // DoStackCapture 0x5CE (1486) on failure
if (hr >= 0) {
    m_valid = 1
    m_width = w; m_height = h; m_stride = stride
    m_format = fmt; m_premultiplied = premult; m_colorSpace = cs
    m_pData = data; m_cbBuffer = cbBuffer
    m_flags = flags; m_ownsBuffer = ownsBuffer
    m_pBitmap = bmp; bmp->vt[1]()          // AddRef the bitmap view
}
return hr
```
Argument order (decompile): `(this, bmp, w, h, fmt, premult, cs, stride, cbBuffer, data, flags, ownsBuffer)`. Only `HrCheckBufferSize` can fail.

### 0x7FF4E0C5CCC `GetPixelFormat(DXGI_FORMAT *out)` (IDWMPixelFormat slot 3)
Enter lock; `if (!out) E_INVALIDARG` (line 1639); `hr = CheckValid` (WRONGSTATE, line 1641); `*out = m_format`. Leave.

### 0x7FF4E162AE0 `HasPremultipliedAlpha()` (IDWMPixelFormat slot 4) and 0x7FF4E162B2C `GetColorSpace()` (slot 6)
Enter lock; return `m_premultiplied` (byte, +0x78) or `m_colorSpace` (+0x7C). No validity check.

### 0x7FF4E0C54F0 `UINT GetFlags(void)` (no lock)
`return m_flags` (+0x90).

### 0x7FF4E0C5500 `GetDataPointer(UINT *cb, BYTE **pp)` (IMILBitmapLock slot 5)
Enter lock; `if (!pp) E_INVALIDARG` (line 1588); `if (!cb) E_INVALIDARG` (line 1589); `hr = CheckValid` (line 1591); `*cb = m_cbBuffer (+0x88)`; `*pp = m_pData (+0x80)`. Leave.

### 0x7FF4E0C5B78 `GetStride(UINT *out)` (IMILBitmapLock slot 4)
Enter; `if (!out)` E_INVALIDARG (line 1569); `CheckValid` (line 1571); `*out = m_stride (+0x70)`. Leave.

### 0x7FF4E10D778 `GetSize(UINT *w, UINT *h)` (IMILBitmapLock slot 3)
Enter; `if (!w || !h)` E_INVALIDARG (lines 1551, 1552); `CheckValid` (line 1554); `*w = m_width (+0x68)`, `*h = m_height (+0x6C)`. Leave.

### 0x7FF4E0C5BF8 `HRESULT CheckValid(void)`
`return m_valid == 0 ? 0x88982F04 (WRONGSTATE) : S_OK`.

### 0x7FF4E1629B0 `GetPixelFormat(GUID *out)` (IWICBitmapLock slot 6)
Enter; calls the IMILBitmapLock view's slot 6 (`GetPixelFormat(MilPixelFormat*)`) on the same object, then `MilPfToWic(fmt, out)`. `DoStackCapture` 1606 / 1610 on failures.

### 0x7FF4E162A40 `GetPixelFormat(MilPixelFormat::Enum *out)` (IMILBitmapLock slot 6)
Enter; `if (!out)` E_INVALIDARG (line 1622 `DoStackCapture`); `CheckValid` (line 1624); `*out = DXGIFormatToPixelFormat(m_format (+0x74), m_premultiplied (+0x78))`. Leave.

### 0x7FF4E0C5C14 `HrFindInterface(REFIID riid, void **ppv)` (CMILCOMBase slot 4)
```
if (ppv != NULL) {
    riid == IID_IMILBitmapLock          -> *ppv = this+0x48
    riid == IID_IWICBitmapLock          -> *ppv = this+0x50
    riid == IID_IMILCBitmapLock         -> *ppv = this              (real object)
    riid == GUID_18a0a88e...            -> *ppv = this+0x58          (IDWMPixelFormat)
    else: falls through to nullsub_3(), *ppv not written
}
```
(Decompiled as `void`: for an unknown IID the body returns without an HRESULT; see Open questions. `ppv == NULL` returns nothing as well.)

## Constants
- IIDs: `IID_IMILBitmapLock` `{a67b2b53-8fa1-4155-8f64-0c247a8f84cd}` @ `0x7FF4E17E1C0`; `IID_IWICBitmapLock` `{00000123-a8f2-4877-ba0a-fd2b6645fb94}` @ `0x7FF4E17E1D0`; `IID_IMILCBitmapLock` `{64cd1766-561c-4379-857a-ff70f36cd82c}` @ `0x7FF4E17E1E0`; `GUID_18a0a88e_...` `{18a0a88e-19aa-4455-b0cf-98cbea89863b}` @ `0x7FF4E17AD70`.
- Flags: `1` = read, `2` = write.
- HRESULTs: `E_INVALIDARG` `0x80070057`, `WINCODEC_ERR_WRONGSTATE` `0x88982F04` (`CheckValid`).
- `DoStackCapture` lines: 1486 (0x5CE, HrInit), 1551/1552/1554 (GetSize), 1569/1571 (GetStride), 1588/1589/1591 (GetDataPointer), 1606/1610 (GetPixelFormat(GUID)), 1622/1624 (GetPixelFormat(MIL)), 1639/1641 (DXGI GetPixelFormat).

## Relationships
- Created by `CBitmap::HrLock` (`CBitmap.c`, 160-byte alloc) and `CBitmapOfDeviceBitmaps`, `CSystemMemoryBitmap` / `CDemandBitmap` / `CSourceBitmap` callers.
- Base of `CBitmapLockUnaligned` (`CBitmapLockUnaligned.md`).
- Uses: `CBitmapLockState` (through the bitmap), `CMTALock`, `HrCheckBufferSize`, `DXGIFormatToPixelFormat`, `MilPfToWic`, `GpFree`, the bitmap's IMILBitmap view.

## Open questions
1. `HrFindInterface` (`0x7FF4E0C5C14`) is decompiled as `void` with `nullsub_3()` on the unknown-IID path: check `disasm/CBitmapLock.asm` for the return value (the callers of slot 4 read EAX). Probably `E_NOINTERFACE` is set by a tail call the decompiler dropped.
2. `CBitmapLock` IWICBitmapLock view uses `CBitmapLockUnaligned::vftable{for IWICBitmapLock}` (the same table for both lock types). The thunks adjust to `real+0x48` (IMILBitmapLock view). Confirm that `CBitmapLockUnaligned` does not override the IWICBitmapLock slots (its vtable shows the same thunks).
3. The `m_ownsBuffer` (+0x64) flag: `CBitmapLock::HrInit` gets the value 0 from `CBitmapLockUnaligned::HrInit` and the caller `HrLock` passes `a12` (the int at the end of `HrLock`'s signature; probably "owned" for pooled buffers). Find that caller's value.
