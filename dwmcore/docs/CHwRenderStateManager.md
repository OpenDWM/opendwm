# CHwRenderStateManager

**Base:** none (refcounted object, `vtable` at +0x00; the constructor is `CHwRenderStateManager::CHwRenderStateManager`) · **Implements:** none · **Size:** 0x3B8 bytes (952, from `Create` `WPF::g_pProcessHeap->Alloc(952)`, 0x7FF4E104C30)
**Source:** `export/classes/CHwRenderStateManager.c` (26 functions, 734 lines)

## Purpose
`CHwRenderStateManager` is the **state cache** between the composition engine and the D3D10 immediate context. Every state change goes through a `Force*` method (or a `Set*` method that writes a constant), which compares nothing: it calls the D3D10 setter (`PSSetShader`, `OMSetBlendState`, `IASetVertexBuffers`, and so on), releases the previously cached object, stores the new one with an `AddRef`, and keeps the copy so the next caller can skip redundant calls. The callers (`CD3DRenderState`, `CHwTVertexBuffer`, `CHwShaderPipeline`, the render-target code) first compare against the cached values and call `Force*` only when they differ. The manager also owns the two **constant buffers** (vertex constants 208 bytes, pixel constants 176 bytes), the cached 2-D and 3-D transform matrices, and the scissor and viewport.

Lifetime: created once per device by `CD3DRenderState::Init` (`CD3DDeviceLevel1::Init`), destroyed with the device. Thread: composition thread, under the device lock.

## Field layout
Byte offsets from the object base, as the code addresses them (DWORD index N = +4N, QWORD index N = +8N, `__m128i` index N = +16N).

| Offset | Type | Name | Set by / used by |
|---|---|---|---|
| +0x00 | vptr | | refcounted object |
| +0x10 | `ID3D10Device*` | m_device | `Init` (AddRef) |
| +0x18 | `ID3D10RasterizerState*` | m_rasterizer | `ForceSetRasterizerState` |
| +0x20 | `ID3D10InputLayout*` | m_inputLayout | `ForceSetInputLayout` |
| +0x28 | `ID3D10VertexShader*` | m_vertexShader | `ForceSetVertexShader` |
| +0x30 | `ID3D10PixelShader*` | m_pixelShader | `ForceSetPixelShader` |
| +0x38 | `DWORD` | m_srvCount | `PSSetShaderResources` (count of cached SRVs) |
| +0x48 | `ID3D10ShaderResourceView*[]` | m_srvs | `PSSetShaderResources` (entries, AddRef'd) |
| +0x68 | `DWORD` | m_samplerCount | `ForceSetPSSamplers` |
| +0x78 | `ID3D10SamplerState*[]` | m_samplers | `ForceSetPSSamplers` (entries, AddRef'd) |
| +0x98 | `DWORD` | m_rtCount | `ForceSetRenderTargets` |
| +0xA0 | `ID3D10RenderTargetView**` | m_rtArray | `ForceSetRenderTargets` (release loop reads it; see open question 1) |
| +0xA8 | `ID3D10RenderTargetView*[]` | m_rtEntries | `ForceSetRenderTargets` writes here (see open question 1) |
| +0xB0 | `ID3D10BlendState*` | m_blendState | `ForceSetBlendState` |
| +0xB8 | `DWORD` | m_blendFactorValid | `ForceSetBlendState` |
| +0xBC | `D3DCOLORVALUE` (16 bytes) | m_blendFactor | `ForceSetBlendState` |
| +0xD0 | `D3D10VertexBufferState` (16 bytes) | m_streamState | `{ID3D10Buffer* buffer (+0xD0), UINT stride (+0xD8), UINT offset (+0xDC)}`, `ForceSetStreamSource` |
| +0xE0 | `D3D10IndexBufferState` (16 bytes) | m_indexState | `{ID3D10Buffer* buffer (+0xE0), DXGI_FORMAT (+0xE8), UINT offset (+0xEC)}`, `ForceSetIndices` |
| +0xF0 | `ID3D10Buffer*` | m_cb0 | constant buffer 0 (vertex constants, 208 bytes), created in `Init` |
| +0xF8 | `ID3D10Buffer*` | m_cb1 | constant buffer 1 (pixel constants, 176 bytes) (guess: second `CreateBuffer` target) |
| +0x100 | `MilPointAndSizeL` (16 bytes) | m_scissor | `ForceSetScissorRect`; sentinel in `SetDefaultState` |
| +0x110 | `MilPointAndSizeL` (16 bytes) | m_viewport | `SetViewport` |
| +0x120 | `DWORD` | m_maxStages | `Init` (tier/stage argument) |
| +0x128 | `float[16]` (64 bytes) | m_transform2D | `Define2DTransforms`; read by `Set2DTransformForVertexShader` |
| +0x168 | `DWORD` | m_2dRegBase | VS constant index where the 2-D block sits (checked by `Check2DTransformInVertexShader`) |
| +0x16C | `DWORD` | m_2dDirty | 1 when the 2-D block must be re-uploaded (`Set2DTransformForVertexShader`) |
| +0x170 | `float[]` | m_vsConstants | VS constant data, `+0x170 + 16*index` (`SetVertexShaderConstantF`); 208 bytes |
| +0x240 | `float[]` | m_psConstants | PS constant data, `+0x240 + 16*index` (`SetPixelShaderConstantF`); 176 bytes |
| +0x2F0 | `CMILMatrix` (64 bytes) | m_world3D | `Define3DTransforms` (`a1+188` DWORD index) |
| +0x330 | `CMILMatrix` (64 bytes) | m_view3D | `Define3DTransforms` (`a1+204` DWORD index) |
| +0x370 | `D2DMatrix` (64 bytes) | m_viewProj3D | `Define3DTransforms` result (`a1+220` DWORD index) |
| +0x3B0 | `DWORD` | m_cb0Dirty | `SetVertexShaderConstantF` (DWORD index 236) |
| +0x3B4 | `DWORD` | m_cb1Dirty | `SetPixelShaderConstantF` (DWORD index 237) |

Notes on the table: rows at +0xA0 and +0xA8 are the RT state as the code writes it; the two cannot both be right in a 952-byte object with the blend state at +0xB0 (open question 1). The 3-D block at +0x2F0..+0x3AF and the 2-D dirty pair at +0x168/+0x16C are also DWORD-index conversions of the code's `a1+188`, `a1+204`, `a1+220`, `this[90]`, `this[91]`.

## Vtable
`CHwRenderStateManager` vtable: AddRef, Release, scalar deleting destructor (`0x7FF4E1183C0`). No virtuals beyond these.

## Methods

### UpdateConstantBuffers() `0x7FF4E0BA374`
If CB0 is dirty: `UpdateSubresource(cb0, 0, NULL, data at +0x170, 208, 208)` (vtbl +0x110), then `VSSetConstantBuffers(0, 1, &cb0)` (vtbl +0x18); clear the flag. If CB1 is dirty: `UpdateSubresource(cb1, 0, NULL, data at +0x240, 176, 176)`, then `PSSetConstantBuffers(0, 1, &cb1)` (vtbl +0x50); clear the flag.

### Set2DTransformForVertexShader(uint) `0x7FF4E0C0630`
If the 2-D block is dirty (`m_2dDirty (+0x16C) == 0` or `m_2dRegBase (+0x168) != 0`): transpose the 64-byte matrix at +0x128 and write it to VS constants 0..3 with `SetVertexShaderConstantF(0, m, 4)`; clear the flag and set the cached flag.

### ForceSetScissorRect(const MilPointAndSizeL *r) `0x7FF4E0C1360`
`RSSetScissorRects(1, {x, y, x+w, y+h})` (vtbl +0xF8); cache `r` at +0x100. Emits the ETW clip event when enabled (`Template_dddd`).

### ForceSetPixelShader(ID3D10PixelShader *ps) `0x7FF4E0C75C4`
`PSSetShader(ps)` (vtbl +0x28); release the cached PS, store `ps` with AddRef.

### ForceSetBlendState(ID3D10BlendState *bs, const D3DCOLORVALUE *factor) `0x7FF4E0C78D8`
`OMSetBlendState(bs, factor, 0xFFFFFFFF)` (vtbl +0xC8); cache `bs` (AddRef). If `factor` is non-null: cache it at +0xBC and set the valid flag (+0xB8 = 1); else clear the flag.

### ForceSetVertexShader(ID3D10VertexShader *vs) `0x7FF4E0C7968`
`VSSetShader(vs)` (vtbl +0x38); cache with AddRef.

### SetViewport(const MilPointAndSizeL *vp) `0x7FF4E0C9914`
`RSSetViewports(1, {x, y, w, h, 0.0, 1.0})` (vtbl +0xF0); cache at +0x110.

### Define2DTransforms(const D2DMatrix *m) `0x7FF4E0CA0FC`
Copies 64 bytes to +0x128 and clears the 2-D dirty flag (+0x16C).

### SetPixelShaderConstantF(uint index, const float *v, uint n) `0x7FF4E0CA2F0`
Copies `16*n` bytes to the PS constant block at `+0x240 + 16*index`; sets CB1 dirty. OpenDWM: not when the values are the ones it holds (this and the VS one below); after `SetDefaultState` they count as unknown (`c_constantsUnknown`), so the next ones are always sent.

### ForceSetStreamSource(const D3D10VertexBufferState *s) `0x7FF4E0CA7F0`
`IASetVertexBuffers(0, 1, &s.buffer, &s.stride, &s.offset)` (vtbl +0x60); release the cached buffer, copy `s` to +0xD0 (16 bytes), keep the buffer reference.

### ForceSetPSSamplers(const D3D10ShaderSamplersState *s) `0x7FF4E0CC290`
`PSSetSamplers(0, count, array)` (vtbl +0x30); release the cached samplers, store the new array (AddRef each) and the count (+0x68).

### SetVertexShaderConstantF(uint index, const float *v, uint n) `0x7FF4E0CC3E0`
Calls `Check2DTransformInVertexShader(index, n)` (clears the cached 2-D flag if the range overlaps the 2-D block at VS constants 0..3), copies `16*n` bytes to `+0x170 + 16*index`, sets CB0 dirty.

### Check2DTransformInVertexShader(uint index, uint n) `0x7FF4E0CC42C`
If `index + n > 0` and `index < 4` (the 2-D block occupies VS constants 0..3): clear the 2-D cache flag.

### ForceSetRenderTargets(const D3D10RenderTargetsState *s) `0x7FF4E0CC454`
`OMSetRenderTargets(count, array, NULL)` (vtbl +0xC0); release the cached RTVs, store the new ones (AddRef each) and the count at +0x98.

### ForceSetInputLayout(ID3D10InputLayout *il) `0x7FF4E0CC540`
`IASetInputLayout(il)` (vtbl +0x58); cache with AddRef.

### ForceSetIndices(const D3D10IndexBufferState *s) `0x7FF4E0D3A0C`
`IASetIndexBuffer(s.buffer, s.format, s.offset)` (vtbl +0x68); cache at +0xE0 (AddRef).

### Define3DTransforms(...) `0x7FF4E0EB544`
Copies the world and view matrices (64 bytes each) to +0x2F0 and +0x330 (`a1+188`, `a1+204` DWORD indices), multiplies view-projection and writes the product to +0x370, clears the 2-D dirty flag (`+0x16C`, DWORD index 91).

### Set3DTransformForVertexShader(uint) `0x7FF4E0EB818`
Multiplies the world and view matrices, transposes the product, and writes it to VS constants 0..3; then multiplies the result with the projection (+0x370) and writes VS constants 4..7.

### ForceSetRasterizerState(ID3D10RasterizerState *rs) `0x7FF4E0EFAE0`
`RSSetState(rs)` (vtbl +0xE8); cache with AddRef.

### ReleaseD3DResources(int releaseDevice, int releaseConstantBuffers) `0x7FF4E0FDF28`
Releases the device (if requested), the two constant buffers (if requested), and every cached state object (rasterizer, input layout, VS, PS, blend state, SRVs, RTVs, samplers, streams, indices), nulling each slot.

### SetDefaultState() `0x7FF4E0FE090`
`ReleaseD3DResources(0, 0)`, then resets the cache: the scissor and viewport to the sentinel extents `0x7FFFFFFF` / `0x80000000`, the max stage count to 4, zeroes the blend and SRV state, and calls `ForceSet*` with null for the rasterizer, input layout, VS, PS and blend state, and `PSSetShaderResources` with an empty list.

### PSSetShaderResources(const D3D10ShaderResourcesState *s) `0x7FF4E0FE200`
`PSSetShaderResources(0, count, views)` (vtbl +0x20); release the cached SRVs, store the new ones (AddRef) and the count (DWORD index 14).

### Create(ID3D10Device *d3d, uint maxStages, int tier, CHwRenderStateManager **out) `0x7FF4E104C30`
Allocates 952 bytes (`WPF::g_pProcessHeap->Alloc`), constructs, `Init(d3d, maxStages, tier)`; on failure `DoStackCapture(hr, 67)`; else `*out = object`.

### Init(ID3D10Device *d3d, uint maxStages, int tier) `0x7FF4E104CDC`
`m_device = d3d` (AddRef); `m_maxStages = maxStages` (+0x120? the code keeps it at DWORD index 18); creates the two constant buffers: `CreateBuffer({208, 0, D3D10_BIND_CONSTANT_BUFFER (4), 0, 0}, NULL, &cb0)` (vtbl +0x238; error 119) and `CreateBuffer({176, ...}, NULL, &cb1)` (error 0x..); the tier argument selects behaviour elsewhere.

### CHwRenderStateManager() / ~CHwRenderStateManager() `0x7FF4E104498`, `0x7FF4E1183C0`
Constructor zeroes the cache; the destructor calls `ReleaseD3DResources(1, 1)`.

## Constants
- Constant buffer sizes: 208 bytes (CB0, 13 float4) and 176 bytes (CB1, 11 float4).
- `D3D10_BIND_CONSTANT_BUFFER` = 4.
- Sentinel scissor/viewport extents `0x7FFFFFFF` and `0x80000000`; default max stages 4.
- Blend write mask `0xFFFFFFFF`.
- DoStackCapture lines: 67, 119, 0x... (constant-buffer creation), 206, 210, 212, 214, 223, 239, 241 (the device draw sequence in `CHwShader`, not here).
- D3D10 vtable offsets used: `PSSetShaderResources` +0x20 (slot 4), `VSSetConstantBuffers` +0x18 (slot 3), `PSSetConstantBuffers` +0x50 (slot 10), `UpdateSubresource` +0x110 (slot 34), `IASetVertexBuffers` +0x60 (slot 12), `IASetIndexBuffer` +0x68 (slot 13), `IASetInputLayout` +0x58 (slot 11), `VSSetShader` +0x38 (slot 7), `PSSetShader` +0x28 (slot 5), `PSSetSamplers` +0x30 (slot 6), `OMSetRenderTargets` +0xC0 (slot 24), `OMSetBlendState` +0xC8 (slot 25), `RSSetViewports` +0xF0 (slot 30), `RSSetScissorRects` +0xF8 (slot 31), `RSSetState` +0xE8 (slot 29), `CreateBuffer` +0x238 (slot 71).

## Relationships
- Owned by `CD3DRenderState` (`CD3DRenderState.md`, the device's +0x0F98 holder). Used by `CD3DDeviceLevel1` (viewport, scissor, transforms, draw), `CHwTVertexBuffer` (`ForceSetStreamSource`, `ForceSetIndices`, `ForceSetInputLayout`), `CHwShader`/`CHwShaderPipeline` (shaders, constants), `CHwSurfaceRenderTarget` (`ForceSetRenderTargets`).
- `CHwSurfaceRenderTargetSharedData` (the state objects it caches are created there).

## Open questions
1. **Overlapping storage.** The decompiled code writes the render-target array (`ForceSetRenderTargets`, entries from `this+168`, count at DWORD index 38) and the blend state (`this+176`, DWORD 46) into overlapping ranges, and the constant-buffer pointers (`this+240`, `+248`) lie inside the 0xB0-byte block that `SetDefaultState` clears. Either the object is larger than the offsets used in the tables above, or the decompilation mis-indexes some of the fields. Verify the offsets with the `.asm` of `ForceSetRenderTargets` (`0x7FF4E0CC454`) and `ForceSetBlendState` (`0x7FF4E0C78D8`) before fixing the port's layout; the table above uses the DWORD and QWORD indices as the code writes them.
2. The tier argument of `Init` (`this[18]`) is stored but its use is not in this class; check callers.
3. The exact ID3D10Device vtable slot numbers were taken from the code's byte offsets (consistent with `d3d10.h` for the slots named above).

## Re-implementation (layer 7a)
`src/CHwRenderStateManager.h/.cpp` · tests: every `Device_*` and `Pipeline_*` test that draws.

The field comments and `static_assert`s in `src/CHwRenderStateManager.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- Open question 1 is answered: there is no overlap. The render-target array holds **one** RTV (`D3D10RenderTargetsState` at +0x98 with its single entry at +0xA8), the blend state is at +0xB0, the blend factor flag +0xB8 and colour +0xBC, stream source +0xD0, indices +0xE0, the constant buffers +0xF0 (208 bytes) / +0xF8 (176 bytes), scissor +0x100, viewport +0x110, then the matrices and constants to +0x3B8 (size 0x3B8).
