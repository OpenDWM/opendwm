# CRenderDataDrawFrame

**Base:** `CMILRefCountBase`-style (interlocked refcount) · **Implements:** none (its only method is Release) · **Size:** at least 0x30 bytes (refcount at +0x28; the object is freed with the process heap)
**Source:** export/classes/CRenderDataDrawFrame.c (1 function: Release)

## Purpose
A per-frame holder used when render data is drawn: it keeps three references alive while a frame's render-data
instructions are executed (one object at +0x00 released directly, one at +0x08 released through its sub-interface,
and a chained CRenderDataDrawFrame at +0x20). The holder is reference-counted with an interlocked counter, so the
last owner frees it. Used by CMilSlaveRenderData::Draw (the instruction replay) during CDrawingContext::DrawVisual
and by CContentBounder's dry run.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | object* | m_a | released with its vt[2] (Release) on final release |
| +0x08 | object* | m_b | released through `m_b + 8` (sub-interface) with its vt[2] |
| +0x20 | CRenderDataDrawFrame* | m_next | chained frame; Released recursively |
| +0x28 | int32 | m_refCount | interlocked; Release decrements it |

## Methods
### 0x7FF4E14F960 Release() -> ULONG
`count = InterlockedDecrement(&m_refCount)`. If the count reached 0 and `this` is non-null: release m_a (vt[2]), release m_b's sub-interface at m_b+8 (vt[2]), release m_next (recursively), then free `this` with the process heap's Free (vt+0x20). Returns the new count.

## Relationships
- Used by CMilSlaveRenderData (group 3) and the draw path (CDrawingContext).

## Open questions
1. The types of m_a, m_b and m_next are not known from this class (only their release calls). Address 0x7FF4E14F960.
2. No AddRef is in this export: the creator is in another class (search for the constructor/`Create` that stores +0x28 = 1). Check group 3 (CMilSlaveRenderData).
