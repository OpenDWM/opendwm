# CMilCyclicResourceListEntry

**Base:** none · **Size:** 0x18 bytes · **Embedded in:** the group resources (`CMilGeometry2DGroupDuce`, `CMilCombinedGeometryDuce`,
`CMilTransformGroupDuce`: their `{for CMilCyclicResourceListEntry}` vtables, whose one slot is `GetResource`) · **Source:**
`export/classes/CMilCyclicResourceListEntry.c` (2 functions, 29 lines) · **Re-implemented:** `src/CMilCyclicResourceListEntry.h/.cpp`
(layer 4)

## Purpose
Links a resource that can take part in a reference cycle into its handle table's list, so that
`CMilSlaveHandleTable::BreakLinksForCyclicResources` can break the cycles when the table goes.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | one slot, `GetResource()`; the constructor's vtable is a folded pure one (named after `CBaseSurfaceRenderTarget<...>{for IRenderTargetCreator}`) |
| +0x08 | LIST_ENTRY | `m_link` | in the table's list (`CMilSlaveHandleTable +0x38`) |

## Methods

**0x7FF4E0DEA90 `CMilCyclicResourceListEntry(CMilSlaveHandleTable *)`**: inserts the entry at the head of the table's list.

**0x7FF4E0DE9C4 `~CMilCyclicResourceListEntry()`**: unlinks it (an entry the table has already taken out is self-linked, so this is
harmless).

## Open questions
The offsets of the embedded entry in each group resource: with the resources (layer 5).
