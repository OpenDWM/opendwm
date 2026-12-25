# CMagnifier

**Base:** `CBaseObject` (refcount +0x08, virtual dtor) · **Implements:** none · **Size:** 0x180 bytes (from `CMagnifier::Create`, `HeapAlloc(384)`)
**Source:** `../shared/dll/udwm/export/classes/CMagnifier.c` (9 functions). The vtable only lists the scalar deleting thunk at 0x7FF72FD7A28.
**Source file leaked by an assert:** `d:\w7rtm\windows\dwm\dwm\udwm\magnifier.cpp` (line 0x200 in `OnCaptureRTBitsWorker`).

## Purpose
One `CMagnifier` is the composition-side proxy for one magnifier window (the `Magnification` API window, class `Magnifier`). It is created per window by `CMagnifierControl::OnMagnifierCreate` and stored in the control's HWND table. It owns four MIL resources (`CResource`), each of which is a handle in the dwmcore/MIL command stream:
- `+0x20` magnifier resource (type `0x23`), bound to its visual;
- `+0x28` 2x3 affine matrix resource (type `0x2A`);
- `+0x30` colour-transform resource (type `0x22`);
- `+0x38` filter-list resource (type `0x35`).

It forwards API calls (colour effect, window filter list, render-target textures, capture) to dwmcore as MIL commands and keeps a shadow of the state it sent. Lifetime: owned by `CMagnifierControl`'s table (one reference), released by `OnMagnifierDestroy`.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CMagnifier::vftable` @ 0x7FF72FE48E0 |
| +0x08 | DWORD | m_cRef | CBaseObject refcount |
| +0x10 | MIL_CHANNEL* | m_pChannel | from `CMagnifierControl` (its +0x10). Used for `CResource::Create` and `MilChannel_*`. Set to null in the dtor. |
| +0x18 | CVisual* | m_pVisual | AddRef'd in ctor. The magnifier's visual (`CMagnifierControl::m_pVisual6`, i.e. `CDesktopManager+0x60`). Its `+0x10` is a `CResource*` whose `+0x18` is the MIL handle (DWORD). |
| +0x20 | CResource* | m_pMagResource | type `0x23`. Created in `Initialize`. The "primary" magnifier resource that all commands are sent to. |
| +0x28 | CResource* | m_pMatrixResource | type `0x2A`. Holds a 2x3 double affine matrix (identity at init). |
| +0x30 | CResource* | m_pColorResource | type `0x22`. Created on the first non-identity colour effect. |
| +0x38 | CResource* | m_pFilterResource | type `0x35`. Created on the first filter-list update (`CMagnifier::OnModifyWindowFilterList`). |
| +0x40 | HWND | m_hwnd | the magnifier window. Excluded from its own filter lists. |
| +0x48 | BYTE (bool) | m_bFlag | `(int)a2 != 0` from `Create`, the int of the `DWMCMD` create payload (`payload+12`). Stored by the ctor (0x7FF72FD79FE) and never read. |
| +0x4C..+0xAF | MilColorTransform (100 bytes) | m_colorTransform | shadow of the colour transform last sent (5x5 floats). Initialised to `gMilColorTransfIdentity` (100 bytes, `globals.txt`). |
| +0xB0 | DWORD | m_cTextures | number of render-target texture descriptors in use (0..8). Set by `OnSetRenderTargetTextures`. |
| +0xB4 | DWORD | m_width | `MAGN_ADAPTERTEXTURES+8`, the render-target width. Sent with every capture. |
| +0xB8 | DWORD | m_height | `MAGN_ADAPTERTEXTURES+12`, the render-target height. Sent with every capture. |
| +0xBC | DXGI_FORMAT | m_format | `MAGN_ADAPTERTEXTURES+4`, the texture format. Returned in the capture reply. |
| +0xC0 .. +0x17F | 8 x 24 bytes | m_textures[8] | per-adapter texture descriptors `{QWORD texture, QWORD id1, QWORD id2}` copied from `MAGN_ADAPTERTEXTURES+16` (see open questions). Only the first `m_cTextures` are valid; udwm doesn't interpret them. |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FD7A28 | `CMagnifier::\`scalar deleting destructor'` (calls `~CMagnifier` 0x7FF72FD7A68) |

## Methods

### `CMagnifier::CMagnifier(HWND, int, MIL_CHANNEL*, CVisual*)` — 0x7FF72FD79C0
```
CBaseObject::CBaseObject(this)                 // refcount = 1
this+0x2C (DWORD at +0xB0) = 0                 // m_cTextures
this+0x40 = hwnd;  this+0x10 = channel
vtable = CMagnifier::vftable
this+0x48 = (int_arg != 0)
memcpy(this+0x4C, gMilColorTransfIdentity, 100)
this+0x18 = visual; if (visual) AddRef(visual)
```
Note: the constructor does not AddRef the channel or the HWND. The `int` argument is the one from `DWMCMD` create payload `+12`.

### `virtual CMagnifier::~CMagnifier(void)` — 0x7FF72FD7A68
Sets vtable, then releases in this order and nulls each: `+0x20`, `+0x28`, `+0x18`, `+0x30`, `+0x38` (`+0x10` channel is zeroed, not released). Then `CBaseObject::~CBaseObject`.

### `static HRESULT CMagnifier::Create(HWND, int flag, MIL_CHANNEL*, CVisual*, CMagnifier** out)` — 0x7FF72FD7AF4
`p = heap_alloc(384)` (E_OUTOFMEMORY, trace 0x64). `ctor(p, ...)`. `hr = Initialize(p)`; on success `*out = p; AddRef(p)`, on failure trace 0x66. Then `Release(p)`. The caller gets one reference.

### `HRESULT CMagnifier::Initialize(void)` — 0x7FF72FD7BC8
1. `CResource::Create(0x23, channel, &m_pMagResource)` (trace 0x82).
2. Send `CMD 69` (12 bytes: `{69, 0, visual_handle}`) to `m_pMagResource`, with `visual_handle = m_pVisual->+0x10->+0x18` (0 if the visual has no resource). Trace 0x87.
3. If `m_pMatrixResource` is null: `CResource::Create(0x2A, channel, &m_pMatrixResource)` (trace 0x8D).
4. Send `CMD 135` (60 bytes) to `m_pMatrixResource`: `{DWORD 135, DWORD 0, double 1.0, 0, 0, double 1.0, 0, 0, DWORD 0}`. Layout: the 2x3 affine matrix `[m11 m12 m21 m22 dx dy]` as 6 doubles at +8..+55, identity. Trace 0x9E.
5. Send `CMD 76` (12 bytes: `{76, 0, handle(m_pMatrixResource)}`) to `m_pMagResource`. Trace 0xA2.

### `HRESULT CMagnifier::OnSetColorEffect(const MilColorTransform& t)` — 0x7FF72FD7D7C
```
if (t == identity):                    // memcmp(identity, t, 100) == 0
    Send CMD 77 {77, 0, 0} (12 bytes) to m_pMagResource   // reset colour link (trace 0xC3)
    m_colorTransform = t
else:
    if (m_colorTransform == t) return S_OK                 // no change
    if (!m_pColorResource) CResource::Create(0x22, channel, &m_pColorResource)   // trace 0xD2
    Send CMD 24 (108 bytes: {DWORD 24, DWORD 0, DWORD 0, t[100]}) to m_pColorResource  // trace 0xD7
    Send CMD 77 {77, 0, handle(m_pColorResource)} (12 bytes) to m_pMagResource         // trace 0xDA
    m_colorTransform = t
```
Note: the CMD 24 payload is 0x6C (108) bytes: 8 bytes header then the 100-byte transform at +8.

### `HRESULT CMagnifier::OnModifyWindowFilterList(const MAGN_FILTERLIST* a)` — 0x7FF72FD7EFC
`MAGN_FILTERLIST` (216 bytes): `DWORD n1 (+0)`, `DWORD n2 (+4)`, `QWORD hwnd[26] (+8..+215)`. Up to 26 entries (`0x1A`).
```
if (!m_pFilterResource): CResource::Create(0x35, channel, &m_pFilterResource)   // trace 0x100
if (n1 + n2 == 0 || (n1 == 1 && hwnd[0] == m_hwnd)):
    Send CMD 80 {80, 0, 0} (12 bytes) to m_pMagResource                          // clear filter (trace 0x109)
else:
    buf = {DWORD 65, DWORD 0 (pad), DWORD 0, DWORD 0}  (16 bytes)
    handles = []
    for i in [0, n1):  hwnd = a->hwnd[i]; if (hwnd != m_hwnd) {
        h = top_level_visual_handle(hwnd)   // see below; 0 if no visual
        handles.push(h); buf.count1 += 4
    }
    for i in [n1, n1+n2) (clamped to 26):  hwnd = a->hwnd[i]; if (hwnd != m_hwnd) {
        h = second_visual_handle(hwnd); handles.push(h); buf.count2 += 4
    }
    SendWithData(m_pFilterResource, buf (16 bytes), handles (4 bytes each))     // trace 0x157
    Send CMD 80 {80, 0, handle(m_pFilterResource)} (12 bytes) to m_pMagResource  // trace 0x15C
```
The two handle helpers are part of the same lookup chain:
- First group `top_level_visual_handle(hwnd)`: `CWindowData w = desktop->+0x38 lookup(hwnd)` (vtable slot +8, then slot +8 again on the result); `v = w->+0x120` (top-level window, CTopLevelWindow); `handle = v->+0x10->+0x18` (its resource's MIL handle). Missing window or visual -> element skipped (no error).
- Second group: `v = w->+0x120`, then `v2 = v->+0xF0` (CVisual+240), `handle = v2->+0x10->+0x18`. Missing `w` -> error `E_NOT_FOUND` (0x141). Missing `v` or `v2` -> skipped.

`MAGN_FILTERLIST` counts are stored in the header as bytes (`count * 4`).

### `HRESULT CMagnifier::OnSetRenderTargetTextures(const MAGN_ADAPTERTEXTURES* src)` — 0x7FF72FD81C8
`MAGN_ADAPTERTEXTURES` (208 bytes): `UINT count (+0)`, `DXGI_FORMAT format (+4)`, `UINT width (+8)`, `UINT height (+12)`, `texture[8] (+16, 24 bytes each)`.

Two paths, depending on whether `m_cTextures` is already set:
- **First time (`m_cTextures == 0`)**: `count = min(src.count, 8)`. Copy `m_cTextures = count`, `m_format/m_width/m_height` from src, then copy the first `count` texture entries to `+0xC0`. Then send `CMD 75` (224 bytes: `{75, 0, m_hwnd (QWORD at +8), MAGN_ADAPTERTEXTURES[208] at +16}`) to `m_pMagResource`. Trace 0x199.
- **Update (`m_cTextures != 0`)**:
  - If `src.count > m_cTextures` (growing): save `m_colorTransform`; `OnSetColorEffect(identity)`; send `CMD 76 {76,0,0}` and `CMD 77 {77,0,0}` to `m_pMagResource`; release and null `m_pMagResource`; `m_cTextures = 0`; `Initialize()` again; `OnSetColorEffect(saved)`. (Traces 0x1A4..0x1B2.)
  - Then `m_cTextures = min(src.count, m_cTextures_now, 8)` (the code clamps against the value that is now 0 after a growth, see Re-implementation notes), copy the header fields and entries as above, then send `CMD 78` (216 bytes: `{78, 0, MAGN_ADAPTERTEXTURES[208]}`) to `m_pMagResource`. Trace 0x1CA.

### `HRESULT CMagnifier::OnCaptureRTBitsWorker(ULONG64 a2, BYTE flags, const MAGN_UPDATE_TEXTURES_PARAM* p, MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY* out)` — 0x7FF72FD851C
Synchronous capture of the render-target bits, through `MilChannel_SendSyncCommand`.
```
marshal = MilChannel_GetMarshalType(channel, &mt)   // mt = 0 on failure
if (m_cTextures == 0) return 0x88982F0C (-2003292404)       // no textures, trace none
cmd (72 bytes) = {DWORD 74 @0x00,
                  DWORD m_pMagResource->+0x18 (handle) @0x04,   // assert "cmd.Handle" if 0
                  DWORD m_width @0x08, DWORD m_height @0x0C,
                  QWORD a2 @0x10, DWORD (flags & 1) @0x18,
                  MAGN_UPDATE_TEXTURES_PARAM[40] @0x20}
reply = MilChannel_SendSyncCommand(74, 0x48, channel, &reply_buf, 0x3C)
if (reply_buf.tag @0x00 != 17) -> -2003303421 (0x88980403), trace 530, skip output
hr = reply.hr (+0x08); if (hr < 0) -> trace 538, skip output
// hr >= 0: fill out (40 bytes)
out.+0x08 = (marshal == 4) ? 1 : 0
out.+0x0C = (marshal == 4) ? reply.+0x10 (QWORD) : 0
out.+0x14 = reply.+0x0C (DWORD)
out.+0x18 = m_cTextures
out.+0x1C = m_format
out.+0x20 = m_width
out.+0x24 = m_height
MilChannel_FreeSyncCommandReplay(channel, &reply_buf, 0x3C)
return hr
```
The reply struct is 60 bytes. Its fields are read as tag `DWORD +0`, hr `DWORD +8`, `DWORD +0xC`, `QWORD +0x10`. The output struct is 40 bytes (0x28).

### `void CMagnifier::OnCaptureRTBits(a2, flags, p, out, int* hr)` — 0x7FF72FD8738
`*hr = OnCaptureRTBitsWorker(...)`. Void wrapper used by `CMagnifierControl::OnMagnifierSyncApiMessage`.

### PORT10: OpenDWM's slicer (`../../docs/magnifier-plan.md` §8)
- `OnCaptureRTBits` and the worker take two more arguments: `bool fSlicer` and `UINT *pcSlices`. With `fSlicer` the
  command's flags get bit 1 (`(flags & 1) | 2`, as 10240's 0x1800722A0 sends them): dwmcore stops the target's slicer and
  answers at once with its HRESULT, rendering nothing. On success `*pcSlices` is the reply's `cSlices` (`+0x18`, OpenDWM's
  field of the 60-byte reply; 10240 sends the count at `+0x0C`), else 0. Only OpenDWM's capture message `0x4F000018`
  sets `fSlicer`.
- `HRESULT OnSetSlicer(const MAGN_SLICER_PARAM *)` (10240 0x180072DEC): sends OpenDWM's command `0x4F43`
  (`MILCMD_METABITMAPRENDERTARGET_SETSLICER`, 32 bytes: type, handle, the 24-byte parameters at `+0x08`) to the off-screen
  target; trace line 0x272. Nothing is kept here: the target holds the slicer.

## Constants, strings, registry values, messages
- MIL resource type codes passed to `CResource::Create`: `0x22` colour transform, `0x23` magnifier, `0x2A` matrix, `0x35` filter list.
- MIL command ids sent by this class (payload size in parentheses, target resource in brackets):
  - `24` (108) colour transform on `[0x22]`;
  - `65` (16 header + handles) filter list data on `[0x35]` via `SendWithData`;
  - `69` (12) bind magnifier resource to a visual on `[0x23]`;
  - `74` (72) synchronous capture of the render target, reply tag `17` (`MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY`), reply size 60, output 40 bytes;
  - `75` (224) initial render-target textures on `[0x23]`;
  - `76` (12) link source matrix resource `[0x2A]` to magnifier `[0x23]`; `{76,0,0}` unlinks;
  - `77` (12) link colour resource `[0x22]` to magnifier; `{77,0,0}` unlinks;
  - `78` (216) update render-target textures on `[0x23]`;
  - `80` (12) link filter-list resource `[0x35]` to magnifier; `{80,0,0}` clears.
  - `135` (60) set the 2x3 affine matrix on `[0x2A]`.
- HRESULTs: `0x80070490` ERROR_NOT_FOUND (`-2147023728`, also treated as success by the DWMCMD dispatcher), `0x88980403` (`-2003303421`, unexpected reply tag or unknown DWMCMD in the wrapper), `0x88982F0C` (`-2003292404`, no textures), `0x8007000E` E_OUTOFMEMORY.
- Static instrumentation site `dword_7FF72FECD24` (`-2147023728`) is initialised lazily on first use (first-time flag bit 0 in `dword_7FF72FECD6C`).

## Relationships
- Created by `CMagnifierControl::OnMagnifierCreate`. Stored in its HWND table (one reference), used by `LookupAndValidateMagnifier` (no AddRef).
- Calls `CResource::Create`, `CResource::Send`, `CResource::SendWithData`, `MilChannel_GetMarshalType`, `MilChannel_SendSyncCommand`, `MilChannel_FreeSyncCommandReplay`, `CDesktopManager::s_pDesktopManagerInstance` (+0x38 window lookup), `CWindowData` (+0x120 top-level, +0xF0 child visual), `CVisual` (+0x10 resource, +0x18 handle).
- `CMagnifierControl` also owns `CFullScreenMagnifier` (the desktop magnifier). The two are separate.

## Re-implementation notes
- Layout: size 0x180 (`static_assert(sizeof(CMagnifier) == 0x180)`). Offsets +0xC0..+0x17F are the eight 24-byte texture descriptors.
- Keep the command layout byte-exact; the dwmcore side parses the raw payloads. Sizes in the table above are the values passed to `CResource::Send`.
- `OnSetRenderTargetTextures` must copy the descriptor array into `+0xC0` in the same order it sends it. The growth path resets everything (colour, matrix link, texture count) before re-applying.
- The sync capture path is the only one that waits for a reply. The reply tag `17` and reply hr offset `+8` are mandatory.
- Keep `m_colorTransform` in sync with what was sent, since `OnSetColorEffect` uses it to suppress redundant commands.
- Growth path: `and [this+0xB0], 0` runs before the clamp, so `min(src.count, 0)` = 0. The texture count is 0 after a growth, the descriptors are not copied and the `CMD 78` payload carries count 0 (the binary's behaviour, not a decompiler artifact). `/src` fixes this (`udwm.md` §16.6): after the growth path recreates the target it takes the create path (`CMD 75` with all textures).
- `CMD 24`'s transform starts at +0x08 (108 bytes in all), as the size says; there is no reserved DWORD.
- The capture worker zeroes the reply's QWORD at +0x10 after copying it, before `MilChannel_FreeSyncCommandReplay` (the shared handle is handed to the client when the marshal type is 4).
- Filter-list lookups: the first group skips a window dwmredir does not know; the second group fails the whole list with `ERROR_NOT_FOUND` (trace 0x141), which the dispatcher turns into success.

## Open questions
None open.

Resolved:
- ~~`MilColorTransform` layout~~ confirmed: 5×5 floats = 100 bytes. `gMilColorTransfIdentity` (`.data` 0x7FF72FEA420, 100 bytes) holds the identity (verified with `peek.py`).
- ~~`+0x48` (`m_bFlag`)~~ resolved: a dead store. The ctor writes it (0x7FF72FD79FE) and no code in the binary reads `CMagnifier+0x48`.
- ~~`MAGN_ADAPTERTEXTURES` header fields~~ resolved from dwmcore's consumer of `CMD 75`, `CSlaveOffScreenRenderTarget::ProcessCreate` (dwmcore 0x7FF4E145A60). It takes the HWND from `cmd+0x08`, copies the 208-byte block from `cmd+0x10`, and reads `block+4` as a `DXGI_FORMAT`: formats 2 and 10 (`R32G32B32A32_FLOAT`, `R16G16B16A16_FLOAT`) select the scRGB colour space, 11, 24, 28, 61, 87 and 88 sRGB, anything else fails with `0x88982F48`. `block+8` and `block+12` are stored as the target's width and height. So `m_dwFlags`/`m_dwParam1`/`m_dwParam2` are the format, width and height.
- ~~Texture descriptor entries~~ resolved as far as udwm needs: 24 bytes `{QWORD texture, QWORD id1, QWORD id2}`. `CMetaBitmapRenderTarget::Init` (dwmcore 0x7FF4E0EDD0C) looks for the entry whose `id1`/`id2` match two identifiers of each display (`CDisplay+0x2BC` and `+0x10`, presumably the adapter LUID and output) and passes that entry's first QWORD to the device's render-target creation (presumably a shared texture handle). udwm only copies them.
- ~~`MAGN_UPDATE_TEXTURES_PARAM`~~ resolved from `CSlaveOffScreenRenderTarget::ProcessUpdateParams` (dwmcore 0x7FF4E145BF8): 40 bytes `{int x; int y; double m11, m12, m21, m22;}`, the source offset and a 2x2 scale matrix, which dwmcore sends to the target's matrix transform (`MILCMD_MATRIXTRANSFORM`, offset 0).
- ~~Symbolic command names~~ resolved: the MILCMD numbers (24, 70, 72, 74..80) are named from dwmcore's dispatcher in `udwm.md` §5 (`METABITMAPRENDERTARGET_CREATE`, `_SETTRANSFORM`, `_SETCOLORTRANSFORM`, `_SETFILTERLIST`, …). The DWMCMD type is the `enum DWMCMD` of the `CMagnifierControl` handler signatures; its enumerator names are not in any symbol, so the numbers stay (see `CMagnifierControl.md`).
