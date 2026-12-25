# CHwConstantAlphaScalableColorSource
**Base:** `CHwConstantAlphaColorSource` (white with a constant alpha; see `CHwConstantAlphaColorSource.md`) · **Implements:** as the base, plus `IsAlphaScalable` · **Size:** 0x38 bytes (56, from `Create`: `CBufferDispenser::Allocate(0x38, 8)`, error 0x20E = 526)
**Source:** export/classes/CHwConstantAlphaScalableColorSource.c (7 functions; 127 lines)

## Purpose
A constant-alpha colour source whose alpha can be **scaled by an enclosing opacity** without re-creating the source: it may hold a pointer to another constant colour source (`+0x30`, the "parent" whose colour is multiplied by this source's alpha). When a parent exists, the scaled colour is taken from the parent's colour register; otherwise it uses its own register. This lets the pipeline combine nested opacity (for example a faded solid colour inside a faded layer) into one shader constant.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00..+0x2F | | (CHwConstantAlphaColorSource) | base layout: `m_alpha` at +0x28, `m_shaderReg` at +0x2C, base `CHwConstantColorSource` fields |
| +0x2C | `UINT` | m_shaderReg | (the base's register; -1 = unbound) |
| +0x30 | `CHwConstantColorSource*` | m_pParent | optional parent colour source; `AddRef`'d in the ctor (vt[1] on the parent in the dtor releases it) |

## Vtable
`CHwConstantAlphaScalableColorSource::vftable` (overrides `IsAlphaScalable`, `SendShaderData`, dtor; the rest is the base's).

## Methods
### 0x7FF4E0D7DD0 `CHwConstantAlphaScalableColorSource(CD3DDeviceLevel1 *device, float alpha, CHwConstantColorSource *parent)` (ctor)
`CHwConstantAlphaColorSource::CHwConstantAlphaColorSource(this, device, alpha)`; `m_shaderReg = -1` (+0x2C); `m_pParent = parent` (+0x30) and `parent->AddRef()` when non-null; vptr set.

### 0x7FF4E0D7ACC `~CHwConstantAlphaScalableColorSource(void)`
vptr restore; `m_pParent->Release()` (vt[1]) if set; `~CHwConstantAlphaColorSource`.

### 0x7FF4E0D7D48 `HRESULT Create(CD3DDeviceLevel1 *device, float alpha, CHwConstantColorSource *parent, CBufferDispenser *dispenser, CHwConstantAlphaScalableColorSource **out)` (static)
Allocates 0x38 bytes from the buffer dispenser (`CBufferDispenser::Allocate(size 56, align 8)`), constructs, AddRef-s; on failure `DoStackCapture` 526 (0x20E) and `E_OUTOFMEMORY`.

### 0x7FF4E0BA48C `bool IsAlphaScalable(void)`
`return true`. The pipeline may fold an opacity into this source.

### 0x7FF4E0D7750 `HRESULT SendShaderData(CHwPipelineShader *shader, CHwSurfaceRenderTarget *rt)`
```
reg = (m_pParent != NULL) ? m_pParent->m_shaderReg (parent+0x20) : m_shaderReg (+0x2C)
if (reg != -1) {
    GetColor(&c)                                         // the alpha-only colour: (1, 1, 1, alpha) (vt[12])
    colour-space convert by rt (as in CHwConstantColorSource::SendShaderData)
    Premultiply(&c)
    shader->SetFloat4(reg, c)
}
```
(When a parent exists the parent's register receives this source's colour, so the parent's constant absorbs this alpha.)

## Constants
- `DoStackCapture` line 526 (0x20E).
- Object size 0x38.

## Relationships
- Base: `CHwConstantAlphaColorSource` (`CHwConstantAlphaColorSource.md`) → `CHwConstantColorSource` (`CHwConstantColorSource.md`).
- Parent colour source: `CHwConstantColorSource` family (`CHwSolidBrush`'s embedded source, `CHwConstantMilColorFColorSource`).
- Created by the opacity-folding code of the brush layer (outside this group).

## Open questions
1. Which caller passes a parent and what the parent register convention is: the parent's `+0x20` (its `m_shaderReg`) is read in the decompile; confirm that the parent's register is the one the parent's shader data uses.
2. Allocation from `CBufferDispenser` (not the process heap): the lifetime is that of the dispenser, so the object is not freed individually; the dtor is therefore called explicitly by the owner.

## Re-implementation (layer 7b)
See CHwConstantColorSource.md: the wrapped constant source +0x30; allocated from the pipeline's `CBufferDispenser`.
