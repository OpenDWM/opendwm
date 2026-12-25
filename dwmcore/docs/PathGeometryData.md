# PathGeometryData

**Base:** `CShapeBase` (shape interface; its vtable at `0x7FF4E1798B0` is the abstract base, slots 1..7 `_purecall`) ·
**Implements:** the shape interface used by the path/region code, with the `IFigureData` cursor delegated to an embedded
`PathFigureData` · **Size:** at least 0xF0 bytes (embedded `PathFigureData` at +0x38, 0xB8 bytes).
**Source:** `export/classes/PathGeometryData.c` (12 functions). Vtable `0x7FF4E179840`. Ctor `0x7FF4E0E0F2C`.

## Purpose
A read-only **view** of a whole WPF `MilPathGeometry` in the command buffer (the form udwm sends with opcode 138 for
region/path geometry, see PathFigureData.md for the figure and segment formats). It knows the figure list, the fill
mode, the cached bounds in the header, and whether the geometry is a region (set of axis-aligned rectangles with
holes). The figure cursor (`GetFigure`) returns the embedded `PathFigureData` after pointing it at the requested figure.
Built from a MIL path geometry by `SetPathData` (called by the resource code with the owning command's data, see
the `MilPathGeometry` note in udwm `docs/udwm.md` §5). It does not own the command-buffer memory.

## MilPathGeometry header (as read here)
| Offset | Type | Meaning |
|--------|------|---------|
| +0x00 | (not read) | |
| +0x04 | DWORD | geometry flags: bit 1 (0x2) bounds cached, bit 2 (0x4) closed (`IsClosed` via the folded slot), bit 3 (0x8) has hollows (`HasHollows`), bit 4 (0x10) is a region (`IsARegion`) |
| +0x08 | `double[4]` | cached bounds `{left, top, right, bottom}` (valid when bit 1 is set; `GetCachedBoundsCore` / `SetCachedBounds`) |
| +0x28 | DWORD | figure count |
| +0x30 | `MilPathFigure[]` | the figures, one after another; each figure's byte size is at `fig+12` (see PathFigureData.md) |

## Field layout (PathGeometryData, offsets from the start of the object)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `PathGeometryData::vftable` @ `0x7FF4E179840` |
| +0x08 | `MilPathGeometry*` | m_geom | the geometry in the command buffer |
| +0x10 | `DWORD` | m_uintArg | the `uint` argument of `SetPathData` (not read elsewhere in this group; name unknown) |
| +0x14 | `DWORD` | m_fillMode | `MilFillMode` (1 = winding, 0 = alternate). `GetFillMode` returns `m_fillMode != 0` |
| +0x18 | `CMILMatrix*` | m_matrix | transform for the figures; always 0 after `SetPathData` in this binary (the matrix argument is ignored, see open questions) |
| +0x20 | `DynArray*` | m_resources | `DynArray<CMilSlaveResource*,1>*` passed to `SetPathData`, kept for the resource references of the geometry |
| +0x28 | `DWORD` | m_figIdx | index of the current figure (0-based) |
| +0x30 | `MilPathFigure*` | m_curFig | pointer to the current figure in `m_geom` |
| +0x38 | `PathFigureData` | m_figure | embedded view of the current figure (its vptr at +0x38; its `m_fig` is at +0x40, `m_figSize` at +0x48, `m_matrix` at +0x50, cursor at +0x68, see PathFigureData.md) |
| +0x58 | `DynArray*` | (copy of m_resources) | `SetPathData` writes the same pointer here; this overlaps PathFigureData's `+0x20` field (unused there) |

Ctor (`0x7FF4E0E0F2C`): vptr; `PathFigureData(this+56)` (empty); `SetPathData(this, 0, 0, 0, 0, 0)`.

## Vtable
`PathGeometryData::vftable` @ `0x7FF4E179840`:

| Slot | Offset | Method |
|------|--------|--------|
| 0 | +0x00 | `vector deleting destructor` (`0x7FF4E152050`) |
| 1 | +0x08 | `IsClosed()` (body: the `PathFigureData::IsClosed` code, `geom.flags & 4`) |
| 2 | +0x10 | `HasHollows()` |
| 3 | +0x18 | `IsEmpty()` |
| 4 | +0x20 | `GetFigureCount()` |
| 5 | +0x28 | `GetFigure(uint)` |
| 6 | +0x30 | `GetFillMode()` |
| 7 | +0x38 | `ShouldComputeClipPlanes` (folded COMDAT, unused for this class) |
| 8 | +0x40 | `GetCachedBoundsCore(MilRectF &)` (protected) |
| 9 | +0x48 | `SetCachedBounds(const MilRectF &)` (protected) |
| 10 | +0x50 | `IsARegion()` |
| 11 | +0x58 | `CShapeBase::GetTightBounds(TMilRect&, const CMILMatrix*, double, bool, bool)` |
| 12 | +0x60 | `CShapeBase::GetTightBounds(TMilRect&)` |

## Methods
- `0x7FF4E0B7970 HasHollows()`: `(geom.flags >> 3) & 1`.
- `0x7FF4E0B7A3C GetFigureCount()`: `geom.figCount` (DWORD at +0x28).
- `0x7FF4E0B7A4C GetFigure(uint i)` returns `const IFigureData*` (the embedded view):
  ```c
  if (i != m_figIdx) {
      if (i == 0) { m_figIdx = 0; m_curFig = geom + 48; }      // rewind
      else {
          if (m_figIdx < i) while (m_figIdx < i) { if (!NextFigure()) return NULL; }
          while (m_figIdx > i) { if (!PrevFigure()) return NULL; }
      }
  }
  m_figure.SetFigureData(m_curFig, m_curFig->size /* +12 */, m_matrix);
  return &m_figure;
  ```
  (The decompiled loop structure: forward while `m_figIdx < i`, then backward while `m_figIdx > i`.)
- `0x7FF4E0B7A90 GetCachedBoundsCore(MilRectF &r)` (protected): if `geom.flags & 2`: `r = (float)bounds[0..3]`, return true;
  else return false (r untouched).
- `0x7FF4E0B7AD0 IsARegion()`: `(geom.flags >> 4) & 1`.
- `0x7FF4E0C8034 IsEmpty()`: true if `geom.figCount == 0`. Otherwise walks every figure from `geom+48`, step
  `fig += fig.size` (`+12`), and returns false at the first figure that has segments (the test is the figure
  `IsEmpty` slot of `PathFigureData`, which is a folded `CMilMatrixCameraDuce::ShouldComputeClipPlanes` body; by
  behaviour it is "has no segments"). Returns true if all figures are empty.
- `0x7FF4E0D3AB0 NextFigure()` returns bool: `if (m_figIdx >= figCount) return false; m_curFig = (char*)m_curFig + m_curFig.size; m_figIdx++; return true`.
- `0x7FF4E152094 PrevFigure()` returns bool: `if (m_figIdx == 0) return false; m_curFig = m_curFig - m_curFig.prevSize (DWORD at fig+0); m_figIdx--; return true`.
  So each figure's first DWORD (`+0x00`) is the byte size of the **previous** figure (back link), and `+0x0C` is its own size.
- `0x7FF4E0D7310 SetPathData(MilPathGeometry *g, uint u, MilFillMode fill, const CMILMatrix *m, DynArray<CMilSlaveResource*,1> *res)`:
  ```c
  m_geom = g; m_uintArg = u; m_fillMode = fill;
  m_curFig = g + 48; m_figIdx = 0;
  m_matrix = 0;                  // the m argument is not stored in this binary
  m_resources = res; (copy at +0x58)
  ```
- `0x7FF4E0E0F2C PathGeometryData()`: described above.
- `0x7FF4E115CE0 GetFillMode()`: `m_fillMode != 0` (true = winding).
- `0x7FF4E1520C0 SetCachedBounds(const MilRectF &r)` (protected): `geom.bounds[0..3] = (double)r.{left,top,right,bottom}`;
  `geom.flags |= 2`.

## Constants
| Value | Meaning |
|-------|---------|
| geometry flag 0x2 | bounds cached |
| geometry flag 0x4 | closed |
| geometry flag 0x8 | hollows |
| geometry flag 0x10 | region |
| `MilFillMode` 1 | winding (fill mode DWORD != 0) |
| header offsets | figure count +0x28, first figure +0x30, bounds +0x08..+0x27 |

## Relationships
- Embeds `PathFigureData` (PathFigureData.md) and returns it from `GetFigure`.
- `CShapeBase` is the base; `GetTightBounds` (CShapeBase.md) computes bounds over the figures through this interface.
- Built from MIL commands by the resource code (`SetPathData`), used by `CShape`, `CCompoundShapeNoRef`, and the
  tessellation paths (see those docs).

## Open questions
1. `SetPathData`'s `a4` (`CMILMatrix const*`) is not stored in this binary (`+0x18 = 0`). Either the matrix is applied
   elsewhere before `SetPathData`, or the parameter is ignored (LTCG specialization: all callers pass null or identity).
   Check the callers.
2. `m_uintArg` (+0x10): name and meaning unknown. Check the callers of `SetPathData` (in the `CMilPathGeometryDuce`
   code, `CMilPathGeometryDuce.c`).
3. `PathGeometryData::IsEmpty` and the `PathFigureData` vtable slots 1 and 14 are COMDAT-folded (same body as
   `CMilMatrixCameraDuce::ShouldComputeClipPlanes`). The intent (figure has no segments) is taken from the loop structure;
   confirm in the asm.
4. The vtable slots 1 (`IsClosed`) and 10 (`IsARegion`) of PathGeometryData reuse the bodies of
   `PathFigureData::IsClosed` and `PathGeometryData::IsARegion`; slot 1 reads `geom.flags & 4` (the closed bit of the
   geometry header), which may be "all figures closed" in the producer. Confirm.
5. `m_resources` (+0x20 and the copy at +0x58): the `DynArray<CMilSlaveResource*>` is the resource list of the geometry
   (for lifetime). Its use is not in this file.
