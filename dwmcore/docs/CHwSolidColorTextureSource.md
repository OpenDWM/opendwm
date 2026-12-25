# CHwSolidColorTextureSource

**Base:** `CHwTexturedColorSource` (group 7; this class is a textured colour source whose texture is a single colour) · **Implements:** the colour-source interface (`GetSourceType` returns 2 = needs realisation with a texture) · **Size:** 128 bytes (0x80, `WPF::g_pProcessHeap->Alloc(128)` in `Create`)
**Source:** `export/classes/CHwSolidColorTextureSource.c` (9 functions, 178 lines)

## Purpose
`CHwSolidColorTextureSource` is the colour source for a **solid colour that must be sampled as a texture**: the colour is written into a 1×1 dynamic `B8G8R8A8_UNORM` texture, and the pipeline samples it like any other texture (so the shader path is the same as for a bitmap). It is used when a brush or a pipeline step needs a texture input for a colour that is not a shader constant. Realisation (`Realize`) creates the texture once and refills it when the colour changes; `SendDeviceStates` binds it on the device.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x67 | `CHwTexturedColorSource` | base | the device at +0x10 (`this[2]`), sampler and wrap state (set by `SetFilterAndWrapModes`), see group-7 docs |
| +0x68 | `BYTE` | m_dirty | 0 = the texture needs refilling; 1 = up to date (set by `Realize`); cleared by the colour change |
| +0x6C..+0x7B | `MilColorF` (16 bytes) | m_color | the colour (`this+108` in the code's byte numbering, the bytes used by `FillTexture`); initialised to `(1,1,1,1)` |
| +0x60 | `CD3DLockableTexture*` | m_texture | the 1×1 lockable texture (`this[12]`); released in the destructor |

The constructor sets the colour components (`this[27..30]`) to 1.0, the dirty byte to 0, the filter and wrap modes to mode 1 (`SetFilterAndWrapModes(this, 1)`), `this[84] = 1` (byte, opaque flag set), `this[22] = 1`, and clears `this[15]`, `this[16]`, `this[18]`, `this[19]`, `this[14]`/`this[17]` to 1.0 (the transform identity).

## Vtable
`CHwSolidColorTextureSource::vftable`. Overrides `GetSourceType` (`0x7FF4E0BB80C`), `SendDeviceStates` (`0x7FF4E15E640`) and `Realize` (`0x7FF4E15E6A0`); the destructor is `0x7FF4E15E588`.

## Methods

### GetSourceType(int *out) `0x7FF4E0BB80C`
`*out = 2`. (The pipeline's `RealizeColorSources` realises sources of type 2 and 3, see `CHwPipeline.md`.)

### CHwSolidColorTextureSource(CD3DDeviceLevel1 *dev) `0x7FF4E15E4C0`
Constructs the base, sets the vptr, the colour and state fields above.

### ~CHwSolidColorTextureSource() `0x7FF4E15E588`
Sets the vptr, releases `m_texture` (vtbl +0x08), `~CHwTexturedColorSource`.

### Create(CD3DDeviceLevel1 *dev, CHwSolidColorTextureSource **out) `0x7FF4E15E5C0`
Allocates 128 bytes (line 101 = 0x65 on `E_OUTOFMEMORY`), constructs, `*out` set.

### SendDeviceStates(ulong a, ulong stage) `0x7FF4E15E640`
`CHwTexturedColorSource::SendDeviceStates` (error 156), then `CD3DDeviceLevel1::SetTexture(device, stage, m_texture)` (error 158).

### Realize() `0x7FF4E15E6A0`
1. If `m_texture == 0`: `CreateLockableTexture()` (error 181); `m_dirty = 0`.
2. If `m_dirty == 0`: `FillTexture()`; on success `m_dirty = 1` (error 194).

### CreateLockableTexture() `0x7FF4E15E704`
Describes a 1×1 texture: `Format = DXGI_FORMAT_B8G8R8A8_UNORM (87)`, `Width = Height = 1`, `MipLevels = ArraySize = 1`, `SampleDesc = {1, 0}`, `Usage = D3D10_USAGE_DYNAMIC (2)`, `BindFlags = D3D10_BIND_SHADER_RESOURCE (8)`, `CPUAccessFlags = D3D10_CPU_ACCESS_WRITE (0x10000)`, `MiscFlags = 0`, then `CD3DDeviceLevel1::CreateLockableTexture(device, &desc, &m_texture)` (error 256 = 0x100).

### FillTexture() `0x7FF4E15E7B4`
`CD3DLockableTexture::LockRect(m_texture, &rect, NULL, D3D10_MAP_WRITE_DISCARD)`; convert the colour with `Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(&m_color)` (the premultiplied sRGB DWORD), store it at `rect.pBits`, `UnlockRect`. Errors on the lock path (line 212-ish).

## Constants
- `DXGI_FORMAT_B8G8R8A8_UNORM` = 87; `D3D10_USAGE_DYNAMIC` = 2; `D3D10_BIND_SHADER_RESOURCE` = 8; `D3D10_CPU_ACCESS_WRITE` = 0x10000; `D3D10_MAP_WRITE_DISCARD` = 4.
- Source type 2.
- DoStackCapture lines: 101, 156, 158, 181, 194, 256 (0x100), and the lock error path.

## Relationships
- Base `CHwTexturedColorSource` (group 7). Uses `CD3DDeviceLevel1::CreateLockableTexture`, `CD3DDeviceLevel1::SetTexture`, `CD3DLockableTexture` (`CD3DLockableTexture.md`), `Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB` (group 5/7 colour conversion).
- The pipeline interacts through `GetSourceType`, `Realize` and `SendDeviceStates` (`CHwPipeline.md`).

## Open questions
1. The exact byte offsets of `m_color` (the code uses `this+108`, i.e. the colour starts at +0x6C) and `m_dirty` (`this+104`, +0x68): confirmed by `FillTexture` and `Realize`.
2. Whether the texture sampler is point or linear for a 1×1 texture: `SetFilterAndWrapModes(this, 1)` (mode 1) is used as is.

## Re-implementation (layer 7b)
`src/CHwSolidColorTextureSource.h/.cpp`: 0x80 bytes: lockable 1x1 texture +0x60, valid flag +0x68, colour +0x6C (scRGB, opaque white at first).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
