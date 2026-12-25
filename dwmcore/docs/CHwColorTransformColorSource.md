# CHwColorTransformColorSource
**Base:** `CMILRefCountBase` · **Implements:** the colour-source virtuals (`GetSourceType`, `IsOpaque`, `SendShaderData`, `ResetForPipelineReuse`, `AlphaScale`, `SetContext`) · **Size:** 0x68 bytes (104, from `Create`: `g_pProcessHeap->Alloc(104)`, error 0x4D = 77)
**Source:** export/classes/CHwColorTransformColorSource.c (10 functions)

## Purpose
A colour source that applies a **colour transform** (`MilColorTransform`: a 5x4 matrix in the MIL colour-matrix sense, 4x5 floats with an offset row) to the colour of what is drawn. The transform is sent to the shader as a 4x4 matrix plus a 4-float offset (`SendShaderData`). Used for MIL colour-transform effects (for example the DWM's colour-matrix brushes or the greyscale/opacity transforms of redirected windows). `AlphaScale` lets the owner fold an opacity into the transform.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CHwColorTransformColorSource::vftable` |
| +0x08 | `int` | m_cRef | `CMILRefCountBase` |
| +0x10 | `UINT` | m_matrixReg | shader register of the 4x4 matrix; -1 = unbound (`ResetForPipelineReuse`) |
| +0x14 | `UINT` | m_offsetReg | shader register of the 4-float offset (row 4 of the transform); -1 = unbound |
| +0x18 | `float[20]` (the colour transform, 80 bytes, `SetContext` copies 5 x 16 bytes; the decompile's 0x50 block at +0x18..+0x68 has 4 rows of 4 floats plus the offset row at +0x48 = `this+22`) | m_transform | the colour matrix, rows of 4 floats: the components used are `+36`, `+52`, `+68` (diagonal row elements, used by `IsOpaque`/`AlphaScale`) and `+84`, `+100` (offset) |

Notes on the matrix: `IsOpaque` reads the alpha row (`+9`, `+13`, `+17` = the first three elements of the R, G, B rows' alpha column, and `+25 + +21` the alpha offset): the colour transform is opaque if the non-negative conditions hold and the alpha output is at least 1.

## Vtable
`CHwColorTransformColorSource::vftable` (the methods below).

## Methods
### 0x7FF4E15D1C0 `CHwColorTransformColorSource(void)` (ctor)
`CMILRefCountBase::CMILRefCountBase(this)`; `vptr = CHwColorTransformColorSource::vftable`. (The matrix and register fields are set by `SetContext` and `ResetForPipelineReuse`; the ctor does not initialise `m_matrixReg`/`m_offsetReg`: callers must call `ResetForPipelineReuse` or `SetTransformHandles`.)

### 0x7FF4E15D218 `~CHwColorTransformColorSource(void)`
`vptr` restore; `~CMILRefCountBase`.

### 0x7FF4E15D230 `HRESULT Create(CHwColorTransformColorSource **out)` (static)
`p = g_pProcessHeap->Alloc(104)`; `obj = ctor(p)`; `AddRef`; on failure `E_OUTOFMEMORY` with `DoStackCapture` 77 (0x4D).

### 0x7FF4E15D298 `SetContext(MilColorTransform const &t)`
Copies the transform (`0x50` bytes, five 16-byte loads from `t` at offsets 0, 20, 40, 60, 80, i.e. the MIL colour-transform layout with 20-byte rows of 5 floats) into `m_transform` (`+0x18..+0x68`).

### 0x7FF4E15D2D0 `SetTransformHandles(UINT matrixReg, UINT offsetReg)`
Sets `m_matrixReg` (+0x10) and `m_offsetReg` (+0x14): the shader registers.

### 0x7FF4E15D2E0 `GetSourceType(int *out)`
`*out = 8` (colour transform). Compare with the other source types: 1 constant, 2 textured, 4 component (`CHwColorComponentSource.md`).

### 0x7FF4E15D2F0 `bool IsOpaque(void)`
`return m_transform[R-row alpha] >= 0 && m_transform[G-row alpha] >= 0 && m_transform[B-row alpha] >= 0 && (m_transform[A-row alpha offset] + m_transform[A-row alpha]) >= 1` (the alpha of the output is at least 1 for any input).

### 0x7FF4E15D334 `AlphaScale(float s)`
Multiplies the alpha row and the alpha offset of the transform by `s` (the first element of each row is scaled as well, as decompiled: `+9`, `+13`, `+17` and `+25` are multiplied; `+21` too).

### 0x7FF4E15D37C `HRESULT SendShaderData(CHwPipelineShader *shader, CHwSurfaceRenderTarget *rt)`
```
if (m_matrixReg != -1 && m_offsetReg != -1) {
    D2DMatrixTranspose(&m4x4, &m_transform)                     // the shader wants the transpose
    shader->SetMatrix4x4(m_matrixReg, &m4x4)
    shader->SetFloat4(m_offsetReg, the offset row (this+22 floats))
}
return S_OK
```

### 0x7FF4E15D3DC `ResetForPipelineReuse(void)`
`m_matrixReg = m_offsetReg = -1`.

## Constants
- Source type code `8`.
- Allocation size 104 (0x68); `DoStackCapture` line 77 (0x4D).
- Register sentinel -1.

## Relationships
- Base of nothing in the file set; a standalone colour source (no textured base).
- Uses `CHwPipelineShader::SetMatrix4x4`, `SetFloat4`, `D2DMatrixTranspose`, `Convert` helpers.
- Created by the MIL colour-transform brush/effect path (outside this group).

## Open questions
1. The exact `MilColorTransform` layout (5x4 vs 4x5 floats, which row is the offset): the copy uses 20-byte stride, so it is a 5-column row layout; confirm with `udwm/src/milcore.h` (`MilColorTransform`).
2. `IsOpaque` uses element offsets `+9`, `+13`, `+17`, `+21`, `+25` (float indices), which are the alpha-related entries of the 4x5 transform; verify with the asm.

## Re-implementation (layer 7b)
`src/CHwColorTransformColorSource.h/.cpp`: 0x68 bytes; one per device (`GetHwColorTransform`).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
