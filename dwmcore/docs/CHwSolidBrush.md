# CHwSolidBrush
**Base:** `CHwBrush` (primary `IMILRefCount` view; abstract brush base, not in this file) and an embedded `CHwConstantColorSource` (at +0x18) · **Implements:** `IMILRefCount` [primary], `IHwPrimaryColorSource` [+0x08 view, `CHwSolidBrush::vftable{for IHwPrimaryColorSource}` @ `0x7FF4E17EE60`] · **Size:** not known here (the object holds the device pointer, the constant source and the colour)
**Source:** export/classes/CHwSolidBrush.c (3 functions)

## Purpose
A solid-colour brush for the HW pipeline. It is a primary colour source (`IHwPrimaryColorSource`: `SendOperations` tells the pipeline builder how to get the colour) whose colour lives in an embedded `CHwConstantColorSource` (see that doc for the constant-colour machinery). `SetColor` stores the colour; `SendOperations` forwards the constant source to the pipeline builder.

## Field layout (as far as the decompile shows; LTCG merged some stores, see Open questions)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (IMILRefCount) | `CHwSolidBrush::vftable{for IMILRefCount}` @ `0x7FF4E179DE0` |
| +0x08 | `void*` | vptr (IHwPrimaryColorSource) | `CHwSolidBrush::vftable{for IHwPrimaryColorSource}` |
| +0x10 | `CD3DDeviceLevel1*` | m_pDevice | device passed to the constructor |
| +0x18 | `CHwConstantColorSource` | m_source | embedded constant colour source (its own fields, see `CHwConstantColorSource.md`) |
| +0x40 | `D3DCOLORVALUE` (16 bytes) | m_color | the colour, written by `SetColor` (`this[4]` as `__m128i`) |

The constructor writes a second vptr at `+0x08` (the `CBaseSurfaceRenderTarget` `IRenderTargetCreator` view name in `vtables.txt` is a folded/PDB name for the constant-source view; treat the slot as the constant source's secondary vptr).

## Vtable
- Primary (`CHwSolidBrush::vftable`) @ `0x7FF4E179920`.
- `{for IMILRefCount}` @ `0x7FF4E179DE0` (the brush's refcount view; `CHwBrush`'s implementation).
- `{for IHwPrimaryColorSource}` @ `0x7FF4E17EE60`: slot 0 `SendOperations` (this class's, `0x7FF4E0EBFF0`).

## Methods
### 0x7FF4E104560 `CHwSolidBrush::CHwSolidBrush(CD3DDeviceLevel1 *device)` (ctor)
Sets the device pointer (+0x10), the `IMILRefCount` primary vptr, initialises the embedded `CHwConstantColorSource` (`CHwConstantColorSource::CHwConstantColorSource(this+0x18, device)`), then the `IHwPrimaryColorSource` view at +0x08 and the class vptr. (The decompile's stores to `v3`/`v4` are the view and class vptrs.)

### 0x7FF4E0EBFF0 `HRESULT CHwSolidBrush::SendOperations(CHwPipelineBuilder *pb)` (IHwPrimaryColorSource slot 0)
```
hr = pb->vt[0](pb, constantSourceOf(this))         // the embedded constant source (this+0x18 view), DoStackCapture 0x48 (72) on failure
return hr
```
The pipeline builder slot 0 takes the constant colour source and emits the operations that load the colour into the shader (see `CHwPipelineBuilder`, outside this group).

### 0x7FF4E0EC900 `void CHwSolidBrush::SetColor(D3DCOLORVALUE const &c)`
`m_color (+0x40) = c` (16 bytes).

## Constants
- `DoStackCapture` line 72 (0x48) for the SendOperations failure.

## Relationships
- Derived from `CHwBrush` (the `IMILRefCount` base, `CHwBrush::vftable{for IMILRefCount}` @ `0x7FF4E17FDD0` is the same family).
- Uses `CHwConstantColorSource` (`CHwConstantColorSource.md`), `CHwPipelineBuilder` (outside group 7), `CD3DDeviceLevel1`.
- Made by the brush factory side (`CHwBrushContext` / `CHwBrushPool`, group 7).

## Open questions
1. The constructor's first stores are garbled by LTCG (`v3`, `v4` and `*v4` in the decompile): the layout above assumes the usual order (primary vptr at +0, device at +0x10, constant source at +0x18, the `IHwPrimaryColorSource` view at +0x08). Verify with `disasm/CHwSolidBrush.asm`.
2. The folded name `CBaseSurfaceRenderTarget<CHwRenderTargetLayerData>::vftable{for IRenderTargetCreator}` appears at the constant-source vptr: the `CHwConstantColorSource` base uses a render-target-creator secondary interface (guess), check `CHwConstantColorSource.md`.

## Re-implementation (layer 7b)
`src/CHwSolidBrush.h/.cpp`: 0x50 bytes; AddRef returns 1 and Release 0 (it lives in the brush pool).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
