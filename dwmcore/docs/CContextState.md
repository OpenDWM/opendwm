# CContextState

**Base:** none · **Implements:** none · **Size:** at least 0x280 bytes (the highest field written by the constructor is at +0x278); the allocation site is outside group 4 (open question 1)
**Source:** export/classes/CContextState.c (1 function: the constructor)

## Purpose
The per-draw-call state carried through the immediate drawing paths (the software bounds target, the brush realizers,
the 3D draw and the effect paths): the current world matrix, several auxiliary matrices, an aliased clip (unclipped
flag plus rectangle), a bitmap-info pointer, the 3D transform, the ambient light state and the display-settings
pointer. A CContextState is handed to the render target's draw methods (`IMILRenderTarget::DrawPath(ctx, …)`,
`DrawBitmap(ctx, …)`, `DrawMesh2D(ctx, …)`) together with the brush context, so those methods can read the current
transform and clip without the drawing context's stacks.

## Field layout (byte offsets; from the constructor and from the callers that read it)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x000 | CBaseMatrix (64 bytes) | m_worldMatrix | copied from the global `IdentityMatrix` |
| +0x040 | D2DMatrix (64 bytes: the offsets are 64 apart, so it is the same 4x4 float matrix as CBaseMatrix) | m_matrix1 | identity when the ctor argument is 0 |
| +0x080 | D2DMatrix | m_matrix2 | identity when the argument is 0 |
| +0x0C0 | D2DMatrix | m_matrix3 | identity when the argument is 0 |
| +0x100 | CBaseMatrix | m_matrix4 | identity when the argument is 0 |
| +0x140 | byte | m_flag140 | 0 |
| +0x141 | byte | m_flag141 | 0 |
| +0x142 | bool | m_fWindowBackdrop | OpenDWM (padding in the original), false: `BlurShapes` samples the window's capture layer, not the target (`CHwSurfaceRenderTarget`; set around one call by `CDrawingContext::DrawBackdropBlur`, `../../docs/accent-plan.md` §10) |
| +0x144 | uint32 | m_u144 | 4 when the argument is 0 (guess: sample or quality count) |
| +0x148 | uint32 | m_u148 | 1 when the argument is 0 (guess) |
| +0x14C | uint32 | m_clipUnbounded | aliased clip flag, 1 = no clip (`CAliasedClip` at +0x14C: flag, then the rect) |
| +0x150 | MilRectF | m_clipRect | the aliased clip rectangle (used when the flag is 0) |
| +0x160 | pointer | m_bitmapInfo | pointer to a record with a flags byte at +0 and int fields at +0x44, +0x48, +0x4C, +0x50 (read by CSwRenderTargetGetBounds::DrawBitmap); NULL in the ctor |
| +0x168 | CBaseMatrix | m_transform3D | identity; the transform used by Transform2DBounds in the bounds target and by CombineContextState3DTransforms |
| +0x1A8 | uint32 | m_u1A8 | 0 |
| +0x1B0 | CDisplaySet* | m_displaySettings | `&CDisplaySet::sc_hardCodedDisplaySettings` |
| +0x1B8 | CMILLightData | m_lightData | Reset (see CMILLightData.md) |
| +0x210 | CMILLightAmbient | m_ambientLight | vptr at +0x210 (see CMILLightAmbient.md) |
| +0x228 | DynArrayImpl<0> | m_lightsA | empty (inline) |
| +0x248 | DynArrayImpl<0> | m_lightsB | empty (inline) |
| +0x278 | pointer | m_p278 | 0 |

The offsets come from the pseudocode's DWORD/QWORD indices (`*((_DWORD*)this + 83)` = +0x14C, `+ 106` = +0x1A8,
`*((_QWORD*)this + 79)` = +0x278, etc.).

## Vtable
The constructor installs `CMILLightAmbient::vftable` at +0x210 (the embedded light); CContextState itself has no vptr.

## Methods
### 0x7FF4E0C8DFC CContextState(int a2)
1. `m_clipUnbounded = 1`; `m_ambientLight.vptr = CMILLightAmbient::vftable`.
2. Two `DynArrayImpl<0>` constructed empty (+0x228, +0x248). `CMILLightData::Reset` on +0x1B8.
3. `m_bitmapInfo = NULL`; `m_flag140 = 0`; `m_flag141 = 0`.
4. `m_worldMatrix = IdentityMatrix` (memcpy 64 bytes).
5. `m_transform3D = identity` (CBaseMatrix::SetToIdentity).
6. If `a2 == 0`: m_matrix1, m_matrix2, m_matrix3 = identity (D2DMatrixIdentity), m_matrix4 = identity; `m_u148 = 1`; `m_u144 = 4`.
7. `m_u1A8 = 0`; `m_p278 = 0`; `m_displaySettings = &CDisplaySet::sc_hardCodedDisplaySettings`.
When `a2 != 0` the matrices and the two DWORDs are not written (the caller initializes them).

## Relationships
- Used by: CSwRenderTargetGetBounds (DrawPath, DrawMesh2D, DrawMesh3D, DrawBitmap, DrawGlyphs, BlurShapes read +0x14C/+0x150 clip, +0x168 transform, +0x160 info), CDrawingContext (draw paths), the brush realizers.
- Embeds: CMILLightData (+0x1B8), CMILLightAmbient (+0x210).
- Global: IdentityMatrix, CDisplaySet::sc_hardCodedDisplaySettings.

## Open questions
1. Allocation site and the real size of CContextState (the ctor reaches +0x278). Find the `new`/Alloc calls that construct it (CDrawingContext or the brush realizers). Address 0x7FF4E0C8DFC.
2. Meaning of +0x144 (4) and +0x148 (1) when the argument is 0: possibly a sample count and a quality mode (guess). Address 0x7FF4E0C8DFC.
3. The 4 matrices at +0x40, +0x80, +0xC0 are D2DMatrix (6 floats in D2D, but the matrices are 64-byte CBaseMatrix in the rest of this build); check the D2DMatrix type in group 8 before re-implementing the sizes.
