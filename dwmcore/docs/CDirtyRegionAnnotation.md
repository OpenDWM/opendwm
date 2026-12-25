# CDirtyRegionAnnotation

**Base:** none · **Implements:** none · **Size:** 0x28 bytes (40), from `CDirtyRegion2::_Add` (`g_pProcessHeap->Alloc(40)`, 0x7FF4E0B8C00)
**Source:** export/classes/CDirtyRegionAnnotation.c (2 functions)

## Purpose
One entry of a CDirtyRegion2 cluster: "visual V contributed rectangle R to this cluster". The per-cluster list lets the
draw pass ask, per visual, whether its contribution is occluded (CDirtyRegion2::GetOccludedDirtyRegion). The annotation
holds a reference to its visual.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | LIST_ENTRY | m_link | Flink/Blink; the list head is in CDirtyRegion2 at +0x180 + 16*cluster |
| +0x10 | CMilVisual* | m_visual | AddRef'd in the constructor, Released in the destructor |
| +0x18 | MilRectF | m_rect | the contributed rectangle (pixel-aligned by CDirtyRegion2::_Add) |

Constructor writes: +0x10 visual, +0x08 = 0, +0x00 = 0, +0x18 rect (the list links are set by the caller).

## Vtable
None.

## Methods
### 0x7FF4E0B7390 CDirtyRegionAnnotation(CMilVisual *visual, const MilRectF *rect)
Stores the visual, calls `visual->vt[1]()` (AddRef, CMILRefCountBase convention), zeroes m_next and m_prevLink, copies rect into +0x18.

### 0x7FF4E0B7338 ~CDirtyRegionAnnotation()
Calls `m_visual->vt[2]()` (Release). The object's memory is freed by the owner with the process heap's Free.

## Relationships
- Created and linked by CDirtyRegion2::_Add; unlinked and destroyed by CDirtyRegion2::ClearDirtyRegionAnnotationLists and moved between lists by AppendDirtyRegionLists.
- Read by CDirtyRegion2::GetOccludedDirtyRegion (+0x10 for the visual id at visual+0x98, +0x18 for the rect).

## Open questions
None beyond CDirtyRegion2.md.
