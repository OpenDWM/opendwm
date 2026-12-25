# CMilRectangleGeometryDuce

**Base:** `CMilGeometryDuce` (→ `CMilSlaveResource`) · **Implements:** none · **Size:** 0x58 bytes (88) (factory type 0x2C, `AllocClear(88)`, `CResourceFactory.md`; dtor 0x7FF4E105AB8)
**Source:** export/classes/CMilRectangleGeometryDuce.c (6 functions). Vtable `CMilRectangleGeometryDuce::vftable` (see `vtables.txt`).

## Purpose
An axis-aligned rectangle geometry `(x, y, width, height)` with an optional rectangle animation. Opcode 136 (`MILCMD_RECTANGLEGEOMETRY`, 44 bytes; udwm `ResourceHelper`, `CRectangleInstruction`, `CVisual` clips). Its shape is a `CRectangle` (160-byte shape object) or, for negative width or height, an empty `CShape` (296 bytes).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | `CMilSlaveResource` | base | flags bit0 = shape cache dirty (`CMilGeometryDuce`) |
| +0x20 | `CShapeBase*` | m_pShapeAlias | the base `GetShapeData` cache (non-owning in this class; the owned shape is at +0x28) |
| +0x28 | `CShapeBase*` | m_pShapeOwned | the shape built by `GetShapeDataCore` (owned: released with vtable +0x00 flag 1 on rebuild and in the dtor) |
| +0x30 | `MilPointAndSizeD` (4 doubles) | m_rect | `x, y, width, height` (from `cmd+8..+40`) |
| +0x50 | `CMilSlaveResource*` | m_rectAnim | rectangle value animation (`TMilSlaveValue<MilPointAndSizeD>`, value at +0x20, 32 bytes), or NULL. Registered as a notifier source. |

## Vtable
Slot 3 dtor, slot 6 `IsOfType`, slot 7 `UnRegisterNotifiers` (0x7FF4E105A50), slot 8 `OnChanged` (`CMilGeometryDuce::OnChanged`), slot 9 `GetShapeDataCore` (0x7FF4E11BF58). The vtable `CRectangle::vftable` is used for the shape object.

## Methods
### 0x7FF4E105BE0 `ProcessUpdate(handles, cmd)` (opcode 136, 44 bytes)
1. Copy 0x2C bytes; `UnRegisterNotifiers()` (vtable +0x38).
2. `m_rect = cmd+8` (32 bytes, the `MilPointAndSizeD`) → +0x30.
3. `h = cmd+40` (DWORD). If non-zero: `m_rectAnim = GetResource(handles, h)` (no type check); NULL → `0x88980403` (line 1940), `UnRegisterNotifiers`, return. Else `m_rectAnim = NULL`.
4. `RegisterNotifiers(handles)` (`RegisterNotifier(this, m_rectAnim)`; failure → line 1950).
5. `NotifyOnChanged(this, 0)`.

### 0x7FF4E105A50 `UnRegisterNotifiers()`: `UnRegisterNotifierInternal(this, m_rectAnim)`; `m_rectAnim = NULL`.
### 0x7FF4E105AB8 `~CMilRectangleGeometryDuce()`: vptr; `UnRegisterNotifiers()`; if `m_pShapeOwned` (+0x28): release it (vtable +0x00 with flag 1); `~CMilSlaveResource()`.
### 0x7FF4E11BF58 `GetShapeDataCore(CShapeBase **out)` (slot 9)
1. `*out = NULL`.
2. `hr = GetRectangleCurrentValue(&m_rect, m_rectAnim, &rectF)` (the rectangle value, or the animated value; `MilPointAndSizeF` result). Failure → `DoStackCapture(hr, 77)`, return.
3. If `rectF.width < 0 || rectF.height < 0`: allocate a `CShape` (296 bytes, `Alloc`, `CShape::CShape`); failure → `E_OUTOFMEMORY`, `DoStackCapture(0x8007000E, 82)`. The shape is empty.
4. Else: allocate a `CRectangle` shape (160 bytes, `Alloc`, vptr `CRectangle::vftable`) initialised with the rectangle (`x, y, width, height` as floats; `+152 = 0`, the remaining fields as the CRectangle ctor sets them); failure → `E_OUTOFMEMORY`.
5. Release the old owned shape (`m_pShapeOwned`, vtable +0x00 flag 1); `m_pShapeOwned = new`; `*out = new`.

### 0x7FF4E105C64 `RegisterNotifiers(handles)`: `RegisterNotifier(this, m_rectAnim)` (NULL-safe).

### 0x7FF4E105A38 `IsOfType(t)` → `t == 44 || t == 43`.

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
`SetProperty(property, value)`: an edge or a corner radius, 10240's `CRectangleGeometry::SetProperty` (0x180107D70):
left, top, right, bottom (0-3), then the radii in `m_rgRadii`'s order (4-11). 10240 keeps the edges; ours keeps a
position and a size, so moving the left or top edge keeps the right or bottom one. Notified when a value changed;
another id: `E_INVALIDARG` (40981). `GetSourcePropertyValue` (D7e1, `MilProperties.md`; 0x180107CC0 through
`GetProperty` 0x180107C00): the same ids as floats, the right and bottom edges from the position and size; another id:
40982. 19041's rectangles may also be a position and a size, vector2s (17, 18; its `CRectangleGeometry::SetProperty`
0x1801E8410): `SetProperty(property, valueType, pValue)` takes both kinds (40983 another type, 40984 another vector2 id).

## OpenDWM: rounded corners (`../../docs/dcomp-plan.md` D4)
`m_rgRadii` (+0x58, 8 floats; sizeof 0x78 in ours): `{x, y}` of the top left, top right, bottom left and bottom right
corners, from `RECTANGLEGEOMETRY_SETRADII` (0x4F20, `ProcessSetRadii`: notified when they change), 10240's
`RECTANGLEGEOMETRY_SETRECTANGLE` +0x18 (dcomp's `IDCompositionRectangleClip` radius properties 4-11); the decoder sends
it after every rectangle, so square corners replace rounded ones. Windows 7's senders never set them.
`GetShapeDataCore`: with a radius above 0 (10240's `IsRoundedRectangleGeometry` 0x180014E8C) the shape is a `CShape` of
one closed figure (lines 41301-41307), clockwise from the left side below the top left corner, as Windows 7's rounded
rectangles (`CFigureData::InitBufferWithRoundedRectanglePoints`): each corner a quarter ellipse of its radii, clamped to
half the side; a corner with a radius of 0 or less is square, as 10240's. 10240 cuts each corner from the rectangle
(`CRoundedRectangleShape::BuildRoundedRectangleShape` 0x18014B61C), which differs only for radii over half the side.
Windows 7's rasterizer takes lines only (`CFigureBase::Populate` draws a Bezier as a line to its first control point),
so each quarter ellipse is a polyline within 1/32 of a unit of it (about pi sqrt(r) segments, at most 128). It was 1/8 and
64 until 2026-12-22: antialiased (`CDrawingContext::IsSoftClip`), the coarser one showed.

## OpenDWM: the clip's transform (`../../docs/dcomp-plan.md` D7a)
`m_transform` (+0x78, `ClipTransform.md`; sizeof 0xC0 in ours): `GEOMETRY_SETTRANSFORM`'s matrix (0x4F2D,
`ProcessSetTransform`: notified), 10240's `CGeometry` +0x38. `GetShapeDataCore` builds the shape as above, then, when the
transform is set and not the identity, takes the shape's figures under it in a new `CShape` (line 41841; 10240's
`CGeometry::GetShapeDataNoRef` 0x180058BBC). Windows 7's senders never set it.

## OpenDWM: 19041's rectangles (`../../docs/dcomp-plan.md` §11)
- `RECTANGLEGEOMETRY_SETMODE` (0x4F61, `ProcessSetMode`): `m_fUseInset`: right and bottom are insets from the visual's layout
  size (`SetInsetLayoutSize`; an `InsetClip`); `m_fUseCornerRadius`: one radius for all corners
  (`RectangleCornerRadius`, a vector2).
- `m_rgTrim`: the outline's trims (`RectangleTrimStart`, `End`, `Offset`), for the shapes that stroke it: `BuildOutline`
  gives the figure from its top left corner on (`VectorShape.md`).
- `ProcessSetTransformResource`: `ClipTransform.md`.

## Constants
- Opcode 136; payload 44 bytes (`Type`, `Handle`, `MilPointAndSizeD` rect, `Reserved` = anim handle).
- Errors: `0x88980403` at line 1940 (missing animation), `DoStackCapture` 1950, 77, 82, `E_OUTOFMEMORY` 0x8007000E.

## Relationships
- Base: `CMilGeometryDuce`.
- Animation: `TMilSlaveValue<MilPointAndSizeD,MILCMD_RECTRESOURCE,31>` (`TMilSlaveValue.md`), read with `GetRectangleCurrentValue` (`_global.c`).
- Shape: `CRectangle` / `CShape` (the shape library; not in this group).
- Used by: clips (`CMilVisual`), `CDrawingContext::DrawGeometry`, window node clips.

## Open questions
1. The reserved handle at `cmd+40` is passed to `GetResource` without a type check; confirm it is a rectangle value resource when non-zero.
2. The `CRectangle` field initialisation (the exact fields beyond +152) is in the shape library; verify its size (160) and the empty-shape size (296) against `CShape`'s docs.
