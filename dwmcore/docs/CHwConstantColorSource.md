# CHwConstantColorSource
**Base:** `CMILRefCountBase` (+0x00 vptr, +0x08 refcount) · **Implements:** none directly; this is the base of the HW constant colour sources (`CHwConstantAlphaColorSource`, `CHwConstantMilColorFColorSource`, `CHwConstantAlphaScalableColorSource`, `CHwColorTransformColorSource`) and is embedded in the solid brush (`CHwSolidBrush`, at +0x18). · **Size:** 0x30 bytes (guess: vptr, refcount, device, child pointer, shader register, colour block; `CHwConstantAlphaColorSource` ctor writes at +0x28/+0x2C)
**Source:** export/classes/CHwConstantColorSource.c (9 functions)

## Purpose
A colour source whose value is constant over a draw. The pipeline asks it, through the shader-data and vertex-mapping protocol, to put its colour into a shader constant register (`SendShaderData`) or into a vertex attribute (`SendVertexMapping`). When the colour is needed as a texture (vertex-mapped path), the source hands the work to a `CHwSolidColorTextureSource` that it borrows from the device's solid-colour texture pool (`CHwSolidColorTextureSourcePool`, device offset +0xF50 = 3920). `Realize` and `SendDeviceStates` forward to that texture source.

Virtual protocol (used by the pipeline, see `CHwPipelineBuilder`/`CHwPipelineShader` outside this group):
- `GetColor(D3DCOLORVALUE*)`: slot 12 (+0x60). Overridden per subclass.
- `Realize()`: slot 8 (+0x40). Forwards to the child texture source's slot 8.
- `SendDeviceStates(a, reg)`: slot 9 (+0x48) of the child.
- `IsOpaque()`: calls `GetColor` and tests `alpha >= 1`.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CHwConstantColorSource::vftable` (`0x7FF4E0D7690` dtor) |
| +0x08 | `int` | m_cRef | from `CMILRefCountBase` |
| +0x10 | `CD3DDeviceLevel1*` | m_pDevice | the device (ctor argument, `RDX`) |
| +0x18 | `CHwSolidColorTextureSource*` | m_pChild | borrowed solid-colour texture source; NULL until `SendVertexMapping` needs it; `Release`d (vt[1]) when dropped |
| +0x20 | `int` | m_shaderReg | shader constant register index; -1 = not bound (set by the ctor and by `ResetForPipelineReuse`) |
| +0x28 | `D3DCOLORVALUE` (16 bytes) | m_color | the constant colour (base class); subclasses define their own use of this block |

## Vtable
`CHwConstantColorSource::vftable` (slots as listed above; the base only implements `GetSourceType`, `SendDeviceStates`, `SendVertexMapping`, `IsOpaque`, `ResetForPipelineReuse`, `SendShaderData`, `Realize`, and the destructor; `GetColor` is pure in the base and each concrete subclass implements it: `CHwConstantAlphaColorSource::GetColor` `0x7FF4E0D7E74`, `CHwConstantMilColorFColorSource::GetColor` `0x7FF4E0EC09C` (returns the colour at +0x28)).

## Methods
### 0x7FF4E0D76D0 `CHwConstantColorSource::CHwConstantColorSource(CD3DDeviceLevel1 *device)` (ctor)
`CMILRefCountBase::CMILRefCountBase(this)`; `m_pChild = NULL` (+0x18); `m_shaderReg = -1` (+0x20); `m_pDevice = device` (+0x10); `vptr = CHwConstantColorSource::vftable`.

### 0x7FF4E0D7690 `CHwConstantColorSource::~CHwConstantColorSource(void)`
`vptr = base vftable`; `if (m_pChild) m_pChild->Release()` (vt[1]); `CMILRefCountBase::~CMILRefCountBase(this)`.

### 0x7FF4E0D7700 `int GetSourceType(void)` (out parameter)
`*out = ((m_pChild != NULL) ? 2 : 0) | 1`. Bit 0 = "constant", bit 1 = "uses a texture child".

### 0x7FF4E0D771C `HRESULT SendDeviceStates(UINT64 a, int reg)`
`if (reg != -1) return m_pChild->vt[9](m_pChild)` (the child's device-state sender) else `S_OK`. (A `m_pChild` must exist when `reg != -1`.)

### 0x7FF4E0D80C8 `HRESULT SendVertexMapping(builder, MilVertexFormatAttribute attr)`
```
if (attr & 0xFF00) {                                   // a colour attribute is requested
    GetColor(&c)                                       // vt[12]
    if (m_pChild) {                                    // reuse the child: colour + clear its "dirty" flag
        child.+104 (byte) = 0; child.+108 (16 bytes) = c
    } else {
        hr = CHwSolidColorTextureSourcePool::RetrieveTexture(device + 0xF50, &c, &m_pChild)   // DoStackCapture 153 (0x99) on failure
    }
    hr = m_pChild->vt[7](m_pChild, builder, attr)     // send the child's vertex mapping; DoStackCapture 161 (0xA1) on failure
} else {
    if (m_pChild) { m_pChild->Release(); m_pChild = NULL }
    hr = builder->vt[7](builder, attr, this)           // send this constant directly; DoStackCapture 169 (0xA9) on failure
}
```
(The argument order in the decompile: `(a1 = this, a2 = builder, a3 = attribute)`.)

### 0x7FF4E0D86B0 `bool IsOpaque(void)`
`GetColor(&c)` (vt[12]); `return c.a >= 1.0f`.

### 0x7FF4E0EC03C `void ResetForPipelineReuse(void)`
`m_shaderReg = -1`.

### 0x7FF4E0EC060 `HRESULT SendShaderData(CHwPipelineShader *shader, CHwSurfaceRenderTarget *rt)`
```
if (m_shaderReg != -1) {
    GetColor(&c)                                        // vt[12]
    switch (rt->vt[6]() ) {                             // colour space of the target (0 = scRGB, 1 = MilColorF, other)
        case 0:  c = Convert_MilColorF_scRGB_To_MilColorF_sRGB(c)
        case 1:  (unchanged)
        default: (uses the caller-provided value; left as found)
    }
    Premultiply(&c)
    shader->SetFloat4(m_shaderReg, c)                   // CHwPipelineShader::SetFloat4
}
return S_OK
```

### 0x7FF4E15FB10 `HRESULT Realize(void)`
`if (m_pChild) return m_pChild->vt[8](m_pChild)` else `S_OK`.

## Constants
- `DoStackCapture` lines: 153 (0x99), 161 (0xA1), 169 (0xA9).
- Device offset of the solid-colour texture pool: `+0xF50` (3920).
- Shader register `-1` = unbound.

## Relationships
- Base of `CHwConstantAlphaColorSource` (`CHwConstantAlphaColorSource.md`), `CHwConstantAlphaScalableColorSource`, `CHwColorTransformColorSource`, `CHwConstantMilColorFColorSource`. Embedded (as a base or member) in `CHwSolidBrush` (`CHwSolidBrush.md`).
- Uses `CHwSolidColorTextureSourcePool::RetrieveTexture` (group 7, `CHwSolidColorTextureSourcePool.md`), `CHwPipelineShader::SetFloat4`, `Premultiply`, `Convert_MilColorF_scRGB_To_MilColorF_sRGB` (Globals).

## Open questions
1. `SendShaderData` default branch (colour space other than 0/1) uses a stack slot the decompile does not initialise (`v13`). Check the asm for the intended colour.
2. The layout beyond +0x30 and the exact vtable slot numbers (`vt[6]`, `vt[7]`, `vt[8]`, `vt[9]`, `vt[12]`) were read from the decompile offsets (`+0x30`, `+0x38`, `+0x40`, `+0x48`, `+0x60`); confirm against `vtables.txt` for `CHwConstantColorSource::vftable` (not fully listed there because it is folded).

## Re-implementation (layer 7b)
`src/CHwConstantColorSource.h/.cpp`.

- Base: device +0x10, the colour texture +0x18, the parameter handle +0x20. `CHwConstantMilColorFColorSource` (0x38, colour +0x28), `CHwConstantAlphaColorSource` (0x30, alpha +0x28, register +0x2C), `CHwConstantAlphaScalableColorSource` (pointer to the constant source +0x30; allocated from the pipeline's buffer dispenser, its `operator delete` goes to `CBufferDispenser::FreeInternal`).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
