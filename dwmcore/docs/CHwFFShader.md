# CHwFFShader

**Base:** `CHwShader` (primary vtable `CHwFFShader::vftable{for CHwShader}` at `0x7FF4E17AA48`) · **Implements:** `CMILRefCountBase` (secondary base at +0x40, vtable `CHwFFShader::vftable{for CMILRefCountBase}` at `0x7FF4E175CD0`) · **Size:** 0x58 bytes (88) from the constructor's field use (+0x50 is the last field)
**Source:** `export/classes/CHwFFShader.c` (3 functions, 80 lines)

## Purpose
`CHwFFShader` is the **fixed-function shader**: one pass that draws a brush (`CHwBrush`) through its effect list (`IMILEffectList`) with the default (fixed) pixel path. It is the shader used for ordinary filled geometry when the brush needs no custom shader. The pass count is 1 and the pass entry is `{1, 1}`. `CHwDiffuseShader` derives from it (`CHwDiffuseShader.md`), so the layout is shared.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x3F | `CHwShader` | base | device +0x08, pass count +0x10 (=1), pass array +0x18 (see `CHwShader.md`) |
| +0x40 | `CMILRefCountBase` | secondary base | refcount at +0x48; vptr `CHwFFShader::vftable{for CMILRefCountBase}` at +0x40 |
| +0x50 | `CHwBrush*` | m_brush | set by `Init` (`a2`) |
| +0x58 | `IMILEffectList*` | m_effects | set by `Init` (`a3`), AddRef'd; released in the destructor |
| +0x60 | `CHwBrushContext const*` | m_context | set by `Init` (`a4`, not owned) |

The pass array (`+0x18`) receives one 8-byte entry `{1, 1}` in `Init` (the code stores the QWORD `0x100000001`; the two DWORD values are not named in the code, guess: vertex type and pixel path ids).

## Vtable
Primary `CHwFFShader::vftable{for CHwShader}` (`0x7FF4E17AA48`): the `CHwShader` slots (`SetupPass` etc., see `CHwShader.md`). Secondary `CHwFFShader::vftable{for CMILRefCountBase}` (`0x7FF4E175CD0`) at +0x40 for `AddRef`/`Release`.

## Methods

### CHwFFShader(CD3DDeviceLevel1 *dev) `0x7FF4E0EA014`
`CHwShader(dev)`; constructs the secondary `CMILRefCountBase` at +0x40 and sets both vptrs; `m_brush = m_effects = m_context = 0`; `m_passCount = 1`.

### ~CHwFFShader() `0x7FF4E0EACCC`
Resets the vptrs, releases the brush (`m_brush`, vtbl +0x08) if set, releases the effect list (`m_effects`, vtbl +0x10) if set, destroys the `CMILRefCountBase` at +0x40, destroys the pass array.

### Init(CHwBrush *brush, IMILEffectList *effects, const CHwBrushContext *ctx) `0x7FF4E0EB77C`
1. Appends the pass entry `0x100000001` to the pass array (`DynArrayImpl<0>::AddMultipleAndSet`, element 8, error 187 on failure; `E_INVALIDARG`-class `-2147024362` on overflow, line 176).
2. `m_brush = brush`; `m_effects = effects` (AddRef'd); `m_context = ctx`.
Returns 0 or the first failure (`DoStackCapture(hr, 94)`).

## Relationships
- Created by `CHwDiffuseShader::Create`-style factories and by the brush code of group 5 (`CHwBrush`, `CBrushRealizer`). Uses `CHwShader` for the drawing (`DrawHwVertexBuffer`, `DrawMesh3D`), `CHwBrush` (group 7), `IMILEffectList`.

## Open questions
1. The meaning of the pass entry `{1, 1}`: find which `SetupPass` implementation reads it (the `CHwPipeline` vtable slot in `CHwFFShader`'s virtuals).
2. The layout size: the constructor writes up to +0x60; `CHwDiffuseShader::Create` allocates 104 bytes, so the allocation is larger than the fields used here. Check the `CHwFFShader` allocation site.

## Re-implementation (layer 7b)
`src/CHwFFShader.h/.cpp`.

- 0x68 bytes: `CHwShader`, `CMILRefCountBase` at +0x40, the HW brush +0x50, the effect list +0x58 (AddRef'd), the brush context +0x60 (a pointer to the caller's).
- `Init` does not AddRef the brush but the destructor releases it: the caller hands its reference over (`DeriveHWShader`). `CreateCompatibleVertexBufferBuilder` is `E_FAIL`, `End` `S_OK`.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
