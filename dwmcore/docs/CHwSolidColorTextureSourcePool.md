# CHwSolidColorTextureSourcePool
**Base:** none (`DynArrayImpl<0>` of pointers in the first 0x20 bytes) · **Implements:** none · **Size:** 0x30 bytes (dyn-array header 0x20, device at +0x20, used count at +0x28; embedded in `CD3DDeviceLevel1` at `+0xF50`, and in the bitmap-colour machinery through that offset)
**Source:** export/classes/CHwSolidColorTextureSourcePool.c (5 functions)

## Purpose
A pool of **solid-colour texture sources** (`CHwSolidColorTextureSource`, one 1x1-style texture per colour that is needed as a texture): when a constant colour has to be sampled as a texture (a device bitmap without content, a colour-key replacement, a constant colour in a vertex-mapped stage) a source is taken from this pool, its colour is set, and it is handed out with an `AddRef`. The pool grows on demand (`AddTexture`) and is released as a whole in the destructor. The users are `CHwConstantColorSource::SendVertexMapping` (`CHwConstantColorSource.md`) and `CHwBitmapColorSource::DeriveFromBitmapAndContext` (`CHwBitmapColorSource.md`), both through the device's pool at `device+0xF50`.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `CHwSolidColorTextureSource**` | m_items | pointer array (`DynArrayImpl<0>` data; the header occupies +0x00..+0x20) |
| +0x20 | `CD3DDeviceLevel1*` | m_pDevice | set by `Init` (device at `+0xF50`) |
| +0x18 | `UINT` | m_allocated | number of allocated entries (DWORD index 6); compared with the used count |
| +0x28 | `UINT` | m_used | index of the next entry to hand out (DWORD index 10); entries `< m_used` are in use |

## Methods
### 0x7FF4E104AF0 `CHwSolidColorTextureSourcePool::CHwSolidColorTextureSourcePool(void)` (ctor)
`DynArrayImpl<0>(this, NULL, 0)`; `m_pDevice = NULL`; `m_used = 0`.

### 0x7FF4E1179D4 `~CHwSolidColorTextureSourcePool(void)`
Releases every allocated entry (`vt[1]` on each non-null item, `m_allocated` entries), then `DynArrayImpl<1>::~DynArrayImpl<1>(this)` frees the array.

### 0x7FF4E1044D8 `HRESULT Init(CD3DDeviceLevel1 *device)`
`m_pDevice = device`; returns S_OK.

### 0x7FF4E15BA10 `HRESULT RetrieveTexture(D3DCOLORVALUE const &color, CHwSolidColorTextureSource **out)`
```
if (m_used < m_allocated || (hr = AddTexture()) >= 0) {            // room, or grow
    s = m_items[m_used]
    s->+104 (byte) = 0                                               // not yet realized / dirty
    s->+108 (16 bytes) = color                                       // the colour
    *out = s; s->AddRef()
    m_used++
} else DoStackCapture(hr, 0x54 (84))
return hr
```
So the pool is a bump allocator within a frame: `m_used` is the number of sources handed out; the set of used sources is reset elsewhere (not in this file: the reset/`m_used = 0` happens in the frame code; see Open questions).

### 0x7FF4E15BA9C `HRESULT AddTexture(void)` (protected)
Creates a new `CHwSolidColorTextureSource` on the device (its own D3D resource; the decompile calls the device's `CreateTexture`-style helpers with the 1x1 description) and appends it to `m_items`, incrementing `m_allocated`. `DoStackCapture` on failure (not read in detail).

## Constants
- `DoStackCapture` line 84 (0x54) for `RetrieveTexture` failure.
- Device offset of the pool: `+0xF50` (3920).
- Item fields: `+104` (byte, realized/dirty flag, cleared on hand-out), `+108` (colour, 16 bytes).

## Relationships
- Items are `CHwSolidColorTextureSource` (not in this group's list as a file; created by `AddTexture`).
- Users: `CHwConstantColorSource` (`SendVertexMapping`), `CHwBitmapColorSource::DeriveFromBitmapAndContext`, `CHwSolidBrush`-related paths.

## Open questions
1. Where `m_used` is reset to 0 (per frame or per pipeline build). Search the callers of `RetrieveTexture` and writes to `this+0x28` in `CD3DDeviceLevel1`-side code (`CD3DDeviceLevel1` at `+0xF50+0x28`).
2. `AddTexture` body (the texture description and creation call) was not read in detail.

## Re-implementation (layer 7b)
`src/CHwSolidColorTextureSourcePool.h/.cpp`: `RetrieveTexture`, `AddTexture` and the destructor done (layer 7a had `Init`/`ResetUsage`); the used count +0x28 is the shared data's +0xF60 that `DeriveHWShader` resets.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
