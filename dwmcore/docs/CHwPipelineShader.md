# CHwPipelineShader

**Base:** `CMILRefCountBase` (vtable `CHwPipelineShader::vftable` at `0x7FF4E175CA0`) · **Implements:** `CMILRefCountBase` · **Size:** 104 bytes (0x68, `WPF::g_pProcessHeap->Alloc(104)` in `Create`)
**Source:** `export/classes/CHwPipelineShader.c` (10 functions, 337 lines; this document covers the object, the constant-table setup, and the per-draw state; the remaining helpers of the pixel-side table are summarised)

## Purpose
`CHwPipelineShader` is the **compiled shader pair of one pipeline**: the vertex shader and the pixel shader selected from the precompiled tables (dwmcore.md §19, "Shader selection"), plus the parameter tables that map each shader's constant registers to the values the pipeline sets. It is created by `CHwSurfaceRenderTargetSharedData::DerivePipelineShader` (`CreateVertexShader` and `CreatePixelShader` are called with the blobs `g_rgVertexShaders[vs]` and `g_rgPixelShaders[ps]`, see the notes), and it is held by `CHwShaderPipeline` at +0x470 for the draw. The shader cache (`CHwShaderCache`) keeps the instances for reuse.

Per draw, `SetState` binds the two shaders on the render-state manager and makes sure the transform constants and the constant buffers are current.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CHwPipelineShader::vftable` (`0x7FF4E175CA0`) |
| +0x08..+0x0F | `CMILRefCountBase` | base | refcount at +0x08 |
| +0x10 | `CD3DDeviceLevel1*` | m_device | set by the constructor argument; the render-state manager is `device+0x0F98` |
| +0x18 | `ID3D10VertexShader*` | m_vertexShader | AddRef'd in `Init` |
| +0x20 | `ID3D10PixelShader*` | m_pixelShader | AddRef'd in `Init` (the code also releases once in `Init`) |
| +0x28 | `DynArray<0>` (4-byte elements) | m_vsParams | data at +0x28, capacity at +0x3C, count at +0x40. Filled by `InitParameterTable`: one DWORD per VS parameter (the constant register index of each `VertexShaderFunction` parameter) |
| +0x48 | `DynArray<0>` (4-byte elements) | m_psParams | data at +0x48, capacity at +0x5C, count at +0x60. The PS parameter table |

The constant-register index convention used by `SetFloat4`: an index below `0x80000000` addresses the vertex constants (`SetVertexShaderConstantF`); an index `k + 0x80000000` addresses the pixel constants at `k` (`SetPixelShaderConstantF`).

## Vtable
`CHwPipelineShader::vftable` (`0x7FF4E175CA0`): `CMILRefCountBase` slots plus the `CHwPipelineShader` methods used by the pipeline (`SetState`, `SetMatrix3x2`, `SetFloat4`), see the `CHwPipelineBuilder` / `CHwShaderPipeline` code.

## Methods

### CHwPipelineShader(CD3DDeviceLevel1 *dev) `0x7FF4E0FAC38`
`CMILRefCountBase()`; sets the vptr; `m_device = dev`; constructs the two parameter DynArrays empty; `m_vertexShader = m_pixelShader = 0`.

### Create(const HwPipelineItem *items, uint count, CD3DDeviceLevel1 *dev, ID3D10VertexShader *vs, ID3D10PixelShader *ps, CHwPipelineShader **out) `0x7FF4E0FAFD0`
Allocates 104 bytes (line 0x44 = 68 on `E_OUTOFMEMORY`), constructs, `Init(items, count, vs, ps)` (line 0x4F = 79 on failure). On success `*out` is the object.

### Init(const HwPipelineItem *items, uint count, ID3D10VertexShader *vs, ID3D10PixelShader *ps) `0x7FF4E0FB080`
Stores `vs` and `ps` (AddRef'd; the pixel shader reference is released once more after the store, so the object holds the count from the store only; see open question 2). Then `InitParameterTable(items, count)` (line 0x207 = 519 on failure).

### InitParameterTable(const HwPipelineItem *items, uint count) `0x7FF4E0FB100`
For each of the `count` items (the items are 56-byte records, the kind is at item+32, DWORD):
- For each of the four vertex stages `s` (`0..3`): `fn = GetVertexShaderFunction(s, kind)` (the table `g_pVertexShaderFunctionTables`); for each of its `fn->count` parameter records (`fn->records + 16*j + 8`, a DWORD register index): append to `m_vsParams` (grow through `DynArrayImpl<0>::AddMultipleAndSet`; errors 176, 187, line 565 on failure).
- For each of the four pixel stages: `fn = GetPixelShaderFunction(s, kind)` (`g_pPixelShaderFunctionTables`); the same for `m_psParams` (the PS records are added with the high-bit index convention).

The tables describe, per stage, which constant registers the pipeline must set: the VS side for the transform and the colour sources, the PS side for the colour math (see the string fragments in dwmcore.md §19: `mat3x2TextureTransform`, `Output.Diffuse`, `Multiply_Premultiplied_Color`).

### SetState(bool twoD) `0x7FF4E0C05BC`
1. `rsm = device+0x0F98`. If `twoD`: `rsm->Set2DTransformForVertexShader()`; else `rsm->Set3DTransformForVertexShader()`.
2. `rsm->UpdateConstantBuffers()` (uploads the dirty constant buffers).
3. If the manager's current VS (`rsm+0x28`) differs from `m_vertexShader`: `ForceSetVertexShader(rsm, m_vertexShader)`.
4. If the current PS (`rsm+0x30`) differs from `m_pixelShader`: `ForceSetPixelShader(rsm, m_pixelShader)`.

### SetMatrix3x2(uint index, const MILMatrix3x2 *m) `0x7FF4E0D404C`
Expands the 2×3 affine matrix to two VS constant registers (`{m11, m21, dx, 0}` and `{m12, m22, dy, 0}` in the code's order: `v8[0..2] = m[0], m[2], m[4]`, `v8[4..6] = m[1], m[3], m[5]`, the zero words are the w components), and calls `rsm->SetVertexShaderConstantF(index, v8, 2)`.

### SetFloat4(uint index, const float *v) `0x7FF4E0E9A68` (thunk) and SetFloat4Internal `0x7FF4E0E9A70`
If `index < 0x80000000`: `rsm->SetVertexShaderConstantF(index, v, 1)`; else `rsm->SetPixelShaderConstantF(index + 0x80000000 (the masked index), v, 1)`. (The high bit is the pixel-side flag, see the constant convention above.)

## Constants
- Constant-register flag `0x80000000` (pixel side).
- `MILMatrix3x2` expansion into two float4 registers.
- DoStackCapture lines: 68, 79, 519 (`0x207`), 565 (`0x235`), and the `DynArray` growth errors 176, 187.

## Relationships
- Created by `CHwSurfaceRenderTargetSharedData::DerivePipelineShader` (group 5, `0x7FF4E0FADE8`). Held by `CHwShaderPipeline` (`CHwShaderPipeline.md`, +0x470) and cached by `CHwShaderCache` (`CHwShaderCache.md`).
- Uses `CHwRenderStateManager` (`CHwRenderStateManager.md`): `Set2DTransformForVertexShader`, `Set3DTransformForVertexShader`, `UpdateConstantBuffers`, `ForceSetVertexShader`, `ForceSetPixelShader`, `SetVertexShaderConstantF`, `SetPixelShaderConstantF`.
- The vertex and pixel function tables `g_pVertexShaderFunctionTables` (`0x7FF4E18CF18`) and `g_pPixelShaderFunctionTables` (`0x7FF4E18CF38`), and the stage function lists `g_pTransformDataFunctions` (`0x7FF4E189FE0`), `g_pMapInputDataFunctions` (`0x7FF4E18A020`), `g_pTransformColorFunctions` (`0x7FF4E18A038`), `g_pTranslateColorSpaceFunctions` (`0x7FF4E18A050`), `g_pLightingSetupFunctions` (`0x7FF4E18A070`), `g_pExpandDataFunctions` (`0x7FF4E18A090`), `g_pCalculateColorFunctions` (`0x7FF4E18A100`), `g_pMultiplyResultFunctions` (`0x7FF4E18A130`) (group 6 global tables, see `Globals.md`).

## Open questions
1. The layout of `VertexShaderFunction` and `PixelShaderFunction` records (count at +0x30, record pointer at +0x38, record size 16, register index at record +8): read the struct definitions from the PDB names or the `.rdata` of one function object.
2. `Init` releases the pixel shader after storing it, so the object's reference count for `ps` depends on the caller: confirm against `DerivePipelineShader` (which also releases its own references in `LABEL_20`).
3. The stage index loops (`s = 0..3`) and the kind index (`item+32`): confirm the item record layout (`HwPipelineItem`/`ShaderPipelineItem`, 8 DWORDs for the hash, see `CalcShaderDefinitionHash`).

## Re-implementation (layer 7b)
`src/CHwPipelineShader.h/.cpp` · tests: Diff_DerivePipelineShader.

- 0x68 bytes: device +0x10, vertex shader +0x18, pixel shader +0x20, the vertex fragments' constant types `DynArray<UINT>` +0x28, the pixel fragments' +0x48. The original's `DerivePipelineShader` run on our device makes objects with the same shaders and constant-type arrays for all 864 table rows.
- Register indices with 0x80000000 are pixel-shader registers (`c_uPixelShaderRegisterFlag`).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
