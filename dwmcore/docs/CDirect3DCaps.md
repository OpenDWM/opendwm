# CDirect3DCaps

**Base:** none · **Implements:** none · **Size:** 0x... (embedded at `CD3DDeviceLevel1+0x11C0`; the struct occupies at least 0x54 bytes, indices 0..20 are written, see Field layout)
**Source:** `export/classes/CDirect3DCaps.c` (2 functions)

## Purpose
`CDirect3DCaps` is a small table of the Direct3D 10.1 device limits that the composition engine uses: the adapter LUID, the feature level, maximum texture dimensions, and some capability flags. It is embedded in `CD3DDeviceLevel1` (at +0x11C0) and filled once per device by `Initialize`, which reads the feature level from the new `ID3D10Device1`. The values drive the render-target checks, the tier logic (`GraphicsAccelerationTier`) and the swap-chain size check in `CD3DDeviceLevel1::CreateSwapChain`.

## Field layout
DWORD indices as written by the code; byte offsets in brackets.

| Index [byte] | Type | Name | Set by | Notes |
|---|---|---|---|---|
| 0, 1 [+0x00] | `LUID` | m_adapterLuid | `Initialize(LUID, device)` | copied from the argument; the device passes it to `HandleAdapterUnexpectedError` |
| 2 [+0x08] | `DWORD` | m_cap2 | `Initialize` | 2 for feature level >= 0x9100, 4 for >= 0xA000 (the tier test uses it: tier 2 needs >= 2) |
| 3 [+0x0C] | `DWORD` | m_cap3 | `Initialize` | same values as index 2 |
| 4 [+0x10] | `DWORD` | (zero) | ctor / `Initialize` | |
| 5 [+0x14] | `DWORD` | m_featureLevel | `Initialize` | value of `ID3D10Device1::GetFeatureLevel` (e.g. 0x9100, 0x9300, 0xA000, 0xA100) |
| 6 [+0x18] | `DWORD` | m_cap6 | `Initialize` | 1 (tier 2 needs non-zero) |
| 7, 8 [+0x1C, +0x20] | `DWORD` | m_cap7, m_cap8 | `Initialize` | 1 each |
| 9 [+0x24] | `DWORD` | m_minFlag9 | `Initialize` | 8 for feature level >= 0x9100 (required >= 2 by `HwCaps`; tier 2 needs >= 4) |
| 10 [+0x28] | `DWORD` | m_minFlag10 | `Initialize` | 8 for feature level >= 0x9100 (required >= 2 by `HwCaps`) |
| 11 [+0x2C] | `DWORD` | m_maxTexWidth | `Initialize` | 2048 (< 0x9300), 4096 (>= 0x9300), 8192 (>= 0xA000). If below 4096 a probe texture is created and 4096 is used when it succeeds |
| 12 [+0x30] | `DWORD` | m_maxTexHeight | `Initialize` | same as width |
| 14 [+0x38] | `QWORD` | m_limit (guess) | ctor 0xFFFF; `Initialize` 0xFFFF / 0xFFFFF / 0x55555555 for the three feature-level bands | a limit (guess: maximum primitive or vertex count) |
| 16 [+0x40] | `DWORD` | m_flagA | zero | used by `HwCaps::CheckDeviceLevel1` |
| 17 [+0x44] | `DWORD` | m_flagB | zero | |
| 18 [+0x48] | `DWORD` | m_flagC | zero | `HwCaps` fails when non-zero |
| 19, 20 [+0x4C, +0x50] | `DWORD` | (zero) | | |

Note the device's copies: `CD3DDeviceLevel1` reads `caps+44` and `caps+48` as its maximum texture size (`device+0x11EC`, `+0x11F0`).

## Methods

### CDirect3DCaps() `0x7FF4E0F894C`
Zeroes indices 0..20 except `QWORD [+0x38] = 0xFFFF`.

### Initialize(LUID luid, ID3D10Device1 *dev) `0x7FF4E0F8C10`
1. `FL = dev->GetFeatureLevel()` (vtbl; stored at index 5). Store the LUID.
2. Feature-level bands (the code tests `>=` in this order):
   - `FL >= 0x9100` (37120): index 9 = 8, index 10 = 8, index 2 = index 3 = 2, index 11 = index 12 = 2048, `QWORD[+0x38] = 0xFFFF`.
   - `FL >= 0x9300` (37632): index 11 = index 12 = 4096, `QWORD[+0x38] = 0xFFFFF`.
   - `FL >= 0xA000` (40960): `QWORD[+0x38] = 0x55555555` (1431655765), index 2 = index 3 = 4, index 11 = index 12 = 0x2000 (8192).
3. If the max texture width (index 11) is still below 4096: create a probe texture (`PopulateSurfaceDesc(0x834, 1, DXGI_FORMAT_R8_UNORM, D3D10_USAGE_DEFAULT, 8, 0)` and `CreateTexture2D`); on success set index 11 = index 12 = 4096. The probe texture is released.
4. Zero indices 4, 16, 17, 18, 19, 20; set index 5 = `FL`, indices 6, 7, 8 = 1.
5. Returns 0.

## Constants
- Feature levels: `0x9100` (9_1, 37120), `0x9300` (9_3, 37632), `0xA000` (10_0, 40960); `0xA100` (10_1) falls into the last band.
- `0x834` (2100) is the probe texture width (guess: the probe checks a non-power-of-two width).
- DXGI_FORMAT 61 = R8_UNORM; D3D10_USAGE_DEFAULT = 0; D3D10_BIND_SHADER_RESOURCE = 8.

## Relationships
- Embedded in `CD3DDeviceLevel1` (+0x11C0), read by `HwCaps::CheckDeviceLevel1`, `GraphicsAccelerationTier::GetTier`, `CD3DDeviceLevel1::CreateSwapChain` (texture size) and `CD3DDeviceLevel1::Init`.

## Open questions
1. The meaning of indices 2, 3, 6, 7, 8 and the flags 16..18 (names not known; check how `GetTier` and `HwCaps` interpret them).
2. Whether `0x834` is a width or a bit pattern (the probe uses it as the width argument of `PopulateSurfaceDesc`).

## Re-implementation (layer 7a)
`src/CDirect3DCaps.h/.cpp` · tests: Device_WarpInit (10.1 and 9.1).

The field comments and `static_assert`s in `src/CDirect3DCaps.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- 0x58 bytes; named fields: `m_cMaxTextureStages` +0x24, `m_uMaxTextureWidth` +0x2C, `m_uMaxTextureHeight` +0x30, the feature level, pixel-shader version (4 for 10.x, 2 for 9.x), max primitives (0x55555555 for 10.x, 0xFFFF for 9.x). 9.1/9.2 report 4096 when a 2100-texel texture can be created, else 2048.
