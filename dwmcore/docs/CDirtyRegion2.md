# CDirtyRegion2

**Base:** none (value type embedded at CPreComputeContext+0x28; no vptr) · **Implements:** none · **Size:** 0x348 bytes (840), from the embedding in CPreComputeContext (+40 to +880)
**Source:** export/classes/CDirtyRegion2.c (16 functions)

## Purpose
Accumulates the dirty area of one render pass as a small set of clusters. Every visual that changed (or has a dirty
rectangle) contributes its pixel-aligned rectangle through `Add(visual, rect)`. The class keeps at most 8 clusters
(slots). A new rectangle either starts a slot, or is merged into the cluster where the added empty area (the
"overhead") is smallest, or two existing clusters are merged, whichever has the lower overhead below a threshold.
Each cluster keeps a list of per-visual annotations (`CDirtyRegionAnnotation`, one per contributing visual), so the
draw pass can subtract occluders per visual. If an inverted rectangle arrives, the region collapses into a single
bounding rectangle ("full mode").

Owned by CPreComputeContext (+40). Filled during PreCompute / PreSubgraph / PostSubgraph (see CPreComputeContext.md)
and read by the draw pass through `GetDirtyRegion` and `GetOccludedDirtyRegion`. Used from the render thread only.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x000 | MilRectF[8] | m_slotRect | cluster dirty rectangles (16 bytes each: left, top, right, bottom). Empty cluster: left>=right or top>=bottom. |
| +0x080 | MilRectF[8] | m_clusterBase | per-cluster base rectangle: union of the cluster's rectangles that have no annotation; the base that GetOccludedDirtyRegion starts from (name is a guess) |
| +0x100 | MilRectF[8] | m_dirtyOut | compacted list of non-empty slot rectangles, filled by GetDirtyRegion (valid when +0x32C is set) |
| +0x180 | LIST_ENTRY[8] | m_rgAnnotations | one circular doubly linked list per cluster of CDirtyRegionAnnotation objects (new nodes go to the head) |
| +0x200 | float[9][8] | m_overhead | overhead matrix, index `(row*8 + col)`; row 0..8 (row 8 = the incoming rectangle), col 0..7. Only the lower triangle (row > col) is stored; GetOverhead mirrors it. Initialize zeroes 0x200..0x320. |
| +0x320 | float | m_threshold | merge threshold, passed to Initialize (PreCompute's float argument) |
| +0x324 | float | m_totalArea | running sum of accepted merge costs (wasted area estimate) |
| +0x328 | int32 | m_disableCount | Disable() increments, Enable() decrements; Add() is ignored while non-zero |
| +0x32C | byte | m_outValid | GetDirtyRegion cache-valid flag |
| +0x330 | int32 | m_outCount | number of rectangles in m_dirtyOut (valid when m_outValid); set to 1 when entering full mode |
| +0x334 | MilRectF | m_bounds | bounding rectangle of the region: the rect passed to Initialize; returned as-is in full mode |
| +0x344 | byte | m_fullMode | 1 = region collapsed into m_bounds; Add() is then a no-op |
| +0x348 | - | (end) | |

The owner (CPreComputeContext) sees the disable count at +0x350 (= CDirtyRegion2 +0x328 + 0x28); PreSubgraph tests it
as `this[212]` (dword index 212 = byte 848).

## Vtable
None (no virtual functions).

## Methods
### 0x7FF4E0E4A78 CDirtyRegion2()
Initializes the 8 list heads at +0x180 as empty circular lists (next = prev = self) and m_fullMode = 0.

### 0x7FF4E0E5484 ~CDirtyRegion2()
Calls `ClearDirtyRegionAnnotationLists`.

### 0x7FF4E0B59D8 ClearDirtyRegionAnnotationLists()
For each of the 8 lists: while non-empty, unlink the head, call `~CDirtyRegionAnnotation` and free the object with the process heap's Free (vt+0x20).

### 0x7FF4E0B6040 Initialize(const MilRectF *bounds, float threshold)
- m_disableCount = 0; m_threshold = threshold.
- memset(0x000..0x080) (slot rects); memset(0x200..0x320) (overhead); a loop zeroes 16-byte entries from +0x080 (the cluster base).
- m_totalArea = 0; m_outValid = 0; m_fullMode = 0.
- m_bounds = *bounds if bounds != NULL, else `TMilRect::sc_rcEmpty`.
- ClearDirtyRegionAnnotationLists.

### 0x7FF4E0B8BDC Add(CMilVisual *visual, const MilRectF *rect)
If m_disableCount != 0: returns S_OK, nothing added. Otherwise returns `_Add(visual, rect)`. (The pseudocode drops the arguments; asm 0x7FF4E0B8BED passes them through.)

### 0x7FF4E0B8C00 _Add(CMilVisual *visual, const MilRectF *rect)
1. If m_fullMode → return S_OK.
2. If the rectangle is inverted (right < left or bottom < top): `Initialize(&m_bounds, m_threshold)`, then m_fullMode = 1, m_outCount = 1. (The region becomes its bounding box.)
3. Else `r = Intersect(rect, m_bounds)`. If the intersection is non-empty:
   a. Pixel alignment: left and top are floored, right and bottom are ceiled (floorf / ceilf; values with |x| >= 2^23 are left alone).
   b. If `visual != NULL`: allocate a CDirtyRegionAnnotation (40 bytes, process heap) bound to (visual, r). Failure: E_OUTOFMEMORY, DoStackCapture line 385 (0x181). If visual is NULL, no annotation is made.
   c. If `g_pMediaControl` is set: increment the statistics counter `dword_7FF4E1891E0`.
   d. For i in 0..7: `overhead[8][i] = Union(slot[i], r).wasted`.
   e. Scan the lower triangle (rows 8 down to 1, cols 0..row-1) for the pair with minimum overhead. The pseudocode's loop variables are mangled (`v23 = v26`, `v25 = v26 + 1`); by the structure they are the column `v25`. If no pair is below the threshold the scan still yields a minimum and the merge proceeds; when the minimum pair has no finite value, the code raises `MilUnexpectedError(0x80004005, L"Invalid dirty region")` (pseudocode line 232).
   f. Row 8 chosen (the incoming rectangle joins existing cluster `col`):
      - annotation present: link it into cluster `col`'s list; otherwise union r into `m_clusterBase[col]`.
      - `res = Union(r, slot[col])`: if the union rectangle is non-empty and it grew beyond slot[col] on any side, m_totalArea += res.wasted, slot[col] = union rect, UpdateOverhead(col).
   g. Otherwise (clusters `row` and `col` merge, row > col):
      - res = Union(slot[row], slot[col]); `m_totalArea += res.wasted`; slot[row] = res.bounds; UpdateOverhead(row) and UpdateOverhead(col).
      - m_clusterBase[row] = union(m_clusterBase[row], m_clusterBase[col]), and the base of `col` is zeroed.
      - AppendDirtyRegionLists(row, col): the annotation list of `col` is moved onto the list of `row`.
      - slot[col] = r, and m_clusterBase[col] = r if there is no annotation; otherwise the annotation is linked into `col`'s list.
4. Return S_OK or E_OUTOFMEMORY.

### 0x7FF4E0B8F68 Union(const MilRectF *a, const MilRectF *b) -> CUnionResult
Returns 24 bytes: `{ float wasted; float boundsArea; MilRectF bounds; }`. bounds = bounding box of a and b; boundsArea = its area; wasted = max(0, boundsArea - (area(a) + area(b) - area(a∩b))). This is the merge cost.

### 0x7FF4E0B90E0 UpdateOverhead(uint index)
For every other slot i: `SetOverhead(i, index, Union(slot[i], slot[index]).wasted)`.

### 0x7FF4E0B9154 SetOverhead(a, b, value)
Stores at row max(a,b), column min(a,b). (Row 8 is written only by the `_Add` scan setup.)

### 0x7FF4E0B73D4 GetOverhead(a, b)
Returns the stored value at row max, column min; returns FLT_MAX (3.4e38) when a == b.

### 0x7FF4E0C201C GetDirtyRegion() -> const MilRectF *
- If m_fullMode → returns &m_bounds.
- Else if m_outValid == 0: memset m_dirtyOut (0x80 bytes); copy every slot whose left < right and top < bottom into m_dirtyOut (compacted); m_outCount = count; m_outValid = 1.
- Returns &m_dirtyOut (count in m_outCount).

### 0x7FF4E0C2130 GetOccludedDirtyRegion(COcclusionContext *occ, uint cluster, float inflate, bool *hasVisible) -> MilRectF
- Full mode: returns m_bounds; *hasVisible stays 0.
- Else: *hasVisible = 0. If cluster >= m_outCount → E_INVALIDARG (0x80070057, DoStackCapture line 744 = 0x2E8) and the function returns the zero rect. Otherwise:
  - result = m_clusterBase[cluster]; if non-empty, grow it by `inflate` and set *hasVisible = 1.
  - For each annotation in the cluster's list: `id = *(DWORD *)(annotation.visual + 0x98)`; rect = annotation.rect. If `COcclusionContext::IsGlassOnTop(occ, rect, id)` → grow rect by `inflate` and set *hasVisible = 1. If `!COcclusionContext::IsOccluded(occ, rect, id)` → result = Union(result, rect).
  - If !*hasVisible and `!COcclusionContext::IsGlassIntersectingOccluded(occ, result)` → *hasVisible = 1.
- Returns the visible part of the cluster after occlusion.

### 0x7FF4E0D9550 Enable() / 0x7FF4E0D9594 Disable()
m_disableCount-- / ++. PreSubgraph disables the region for the subtree of a bit-2 visual; PostSubgraph re-enables it.

### 0x7FF4E0C1800 UpdatePerFrameStatistics() (static)
If `g_pMediaControl`: stores `CPerformanceCounter::GetCurrentRate(&g_addedRectStatistics)` in the media-control data DWORD at +0x14. Telemetry only.

### 0x7FF4E0F025C AppendDirtyRegionLists(uint dst, uint src)
Splices the annotation list of cluster `src` onto the list of cluster `dst` and leaves `src` empty.

## Constants
- 8 slots; overhead sentinel FLT_MAX (`FLOAT_3_4028235e38`); threshold from the caller.
- E_OUTOFMEMORY 0x8007000E (line 385, 0x181 in `_Add`); E_INVALIDARG 0x80070057 (line 744, 0x2E8 in GetOccludedDirtyRegion); 0x80004005 with "Invalid dirty region" (MilUnexpectedError, pseudocode line 232).
- Line numbers are the original source line numbers passed to DoStackCapture.

## Relationships
- Owned by CPreComputeContext (+40). Consumers: CDrawingContext (GetDirtyRegion, GetOccludedDirtyRegion) and CComposeTop.
- Holds CDirtyRegionAnnotation objects (see CDirtyRegionAnnotation.md). Uses COcclusionContext (IsGlassOnTop, IsOccluded, IsGlassIntersectingOccluded) and reads CMilVisual+0x98.
- `g_pMediaControl`, `g_addedRectStatistics`, `dword_7FF4E1891E0` (telemetry).

## Open questions
Settled by the layer 2 re-implementation (`src/CDirtyRegion2.h/.cpp`; `Diff_CDirtyRegion2` compares the whole object, the
annotation lists, GetDirtyRegion and GetOccludedDirtyRegion with the original over 20,000 random sequences):
1. +0x00 are the cluster bounds (what GetDirtyRegion returns); +0x80 is, per cluster, the union of the rectangles added
   without a visual (`m_rgUnannotated`), the part GetOccludedDirtyRegion cannot test for occlusion.
2. The `cluster >= m_outCount` check holds because the draw pass passes indices into GetDirtyRegion's compacted list, but the
   arrays are indexed by slot: when an empty slot precedes a used one the two numberings differ. Kept as in the binary.
3. CMilVisual +0x98 is the occlusion id (int) the occlusion pass assigned; `/src` reads it by offset until CMilVisual exists
   (layer 5).
4. Resolved from the asm: the scan is `for row = 8..1, col = 0..row-1`, taking a pair when `best >= overhead` (NaN skipped)
   and stopping at the first one under the threshold. Without any pair, `MilUnexpectedError(E_FAIL, "Invalid dirty region")`
   and the merge goes on with row 0, column 0.
- `m_outValid` is cleared only by Initialize: GetDirtyRegion's cache is not invalidated by later Adds (as in the binary).
- The counter `dword_7FF4E1891E0` is `g_addedRectStatistics.m_cEvents` (+0x10).

