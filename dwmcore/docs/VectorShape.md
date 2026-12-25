# VectorShape

**OpenDWM** (namespace; not in the original; `../../docs/dcomp-plan.md` §11). The geometry of 19041's shape visuals:
outlines from ellipses, lines and path data, trimmed, stroked, and turned into antialiased coverage. Windows 7's
tessellator fills without antialiasing, so shapes do not go through it.

Strokes and paths use Direct2D's geometries, as 19041's own dwmcore does. `D2D1CreateFactory` is bound at run time, on
19041-19045 only (`platform/Bindings.inl`); without it a path or a stroke fails with `E_NOTIMPL`. Only shapes of the 19041
decoder ask for one.

## Functions
- `AddEllipse`, `AddLine`: an ellipse begins at its rightmost point and runs clockwise, as Direct2D's: a trim starts there.
- `AddPath`: 19041's serialized path (`CPathData::PushIntoSink` 0x180220CC0): segments of a type, flags, a length and
  points (`Path::Segment::GetSize` 0x18021F908).
- `Trim`, `IsTrimmed`: the part of the outline between two fractions of its length, both moved by an offset
  (`CTrimPathOperation::Trim` 0x18021EB4C). Trimmed figures are open. A Bezier's length is measured by 64 chords.
- `Finish`: a geometry's outline under its transform, then trimmed.
- `Flatten`: curves as chords within 1/16 of a unit (Wang's bound). Finer chords were further from what Windows draws.
- `GetBounds`: with the curves. Windows 7's `GetTightBounds` takes a segment's first point only.
- `Widen`: the area a stroke covers (`VectorStroke`).
- `CreateCoverage`: how much of each pixel the shape covers, exactly, as a premultiplied BGRA bitmap in system memory.
  Signed areas: each edge adds its height within the row to the pixels right of it, and its part to those it crosses; the
  running sum along a row is the pixel's winding weighted by its area.
