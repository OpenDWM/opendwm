# CMilBrushDuce

**Base:** `CMilGeometryDuce`-style vtable layout (`CMilSlaveResource` at +0x00; the brush vtable inherits the notifier and `OnChanged` slots) · **Implements:** none · **Size:** abstract (concrete: solid colour 0xA0, linear gradient 0x1E8, tile brush 0x220, image brush 0x220+; see `CResourceFactory.md`)
**Source:** export/classes/CMilBrushDuce.c (4 functions: `GetRealizer`, `GetBrushRealizationNoRef`, dtor, `IsOfType`). Vtable `CMilBrushDuce::vftable` (`vtables.txt`, 0x7FF4E176900).

## Purpose
Abstract base of the brush resources (category type 47 = 0x2F). A brush is used by drawing instructions (`DrawRectangle`, `DrawGeometry`, `DrawGlyphRun`), by glyph runs and by the realisation path, which turns a brush into a hardware realisation (`CBrushRealizer`, `CHwSolidBrush`, ...). The base defines the realisation entry points; each concrete brush implements them.

## Vtable (base slots, from `CMilBrushDuce::vftable`)
| Slot | Offset | Method |
|---|---|---|
| 3 | +0x18 | vector deleting destructor (0x7FF4E148C44) |
| 6 | +0x30 | `IsOfType(t)` (0x7FF4E148C84): brush category 47 and the concrete exact types |
| 7 | +0x38 | `UnRegisterNotifiers()` (concrete) |
| 8 | +0x40 | `OnChanged(flags)` → `CMilGeometryDuce::OnChanged` (0x7FF4E0D7290): sets the realisation dirty flag, returns 1 |
| 9 | +0x48 | `GetRealizer(BrushContext const *, CBrushRealizer **)` (0x7FF4E0CBAA4) |
| 10 | +0x50 | `ShouldComputeClipPlanes` (folded name; returns false for brushes) |
| 11 | +0x58 | `SendGeometryModifiers` (folded no-op) |
| 12 | +0x60 | `IsConstantOpaque()` (concrete; default false) |
| 15 | +0x78 | `GetBrushRealizationInternal(BrushContext const *, DXGI_FORMAT, bool, ColorSpace, CMILBrush **)` (concrete) |

## Methods
### 0x7FF4E0CBAA4 `GetRealizer(const BrushContext *ctx, CBrushRealizer **out)`
Returns the cached realizer for the brush in `ctx` (creating one through `GetBrushRealizationInternal` when absent). Caching is per realisation context (`BrushContext`); not traced in full.

### 0x7FF4E0CBD20 `GetBrushRealizationNoRef(ctx, DXGI_FORMAT fmt, bool flag, ColorSpace cs, CMILBrush **out)`
Non-referenced realisation: calls `GetBrushRealizationInternal` (vtable +0x78) and returns the `CMILBrush` without AddRef.

### 0x7FF4E0DF540 `~CMilBrushDuce()`: vptr; `~CMilSlaveResource()`. Concrete dtors release the brush's own references first.

### 0x7FF4E148C84 `IsOfType(t)`: `t == 47` (category) or the exact type of the concrete class (solid 48, linear 50, tile 51, image 52; the concrete `IsOfType` overrides answer their own exact type plus 47).

## Constants
- Brush category type 47 (0x2F). Exact types: 48 (0x30 solid), 50 (0x32 linear gradient), 51 (0x33 tile, base not creatable), 52 (0x34 image).
- Realisation formats: `DXGI_FORMAT` and `ColorSpace` parameters.

## Relationships
- Concrete: `CMilSolidColorBrushDuce`, `CMilGradientBrushDuce` (base of linear), `CMilLinearGradientBrushDuce`, `CMilTileBrushDuce`, `CMilImageBrushDuce`.
- Users: `CDrawingContext` drawing instructions, `CMilGlyphRun`, the HW pipeline (`CBrushRealizer` family, group 2/4).

## Open questions
1. The base `GetRealizer` cache policy (per `BrushContext` key) was not traced; read `CMilBrushDuce.c` (0x7FF4E0CBAA4) before implementing.
2. The `IsOfType` overrides in the concrete classes answer their exact type; the base answers 47 only, so the table in `CResourceFactory.md` is the reference.
