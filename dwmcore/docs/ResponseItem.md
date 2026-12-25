# ResponseItem

**Base:** `CMILRefCountBase` · **Derived:** `AsyncFlushResponse`, `CaptureBitsResponse`, `CaptureMetaRTBitsResponse` · **Size:** 0x20 ·
**Source:** `export/classes/ResponseItem.c` · **Re-implementation:** `src/ResponseItem.h/.cpp` (layer 6)

## Purpose
A reply that waits for presents (`CPresentHistory`). Every outstanding DX surface update that must be presented first holds a "DX surface
reference" on it (added by `CWindowNode::AddResponseToOutstandingDxSurfaces` and `CSurfaceManager::SetCaptureBitsResponse`). When the last
one is dropped the item is queued in the present history, and after the next present `CPresentHistory::ProcessPostPresentResponse` calls
`PresentComplete`, which sends the reply. A failure is sent once, through `SendFailure`.

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr, refcount | | `CMILRefCountBase` |
| +0x10 | CPresentHistory * | m_pPresentHistory | |
| +0x18 | LONG | m_cDxSurfaceReferences | starts at 1, the creator's |
| +0x1C | HRESULT | m_hrFailure | the failure sent, or S_OK |

## Vtable
`ResponseItem::vftable` 0x7FF4E175668: `CMILRefCountBase`'s three slots, then +0x18 `PresentComplete()` and +0x20 `SendFailure(hr)`
(pure).

## Methods

**0x7FF4E10ED70 `ResponseItem(presentHistory)`**: one DX surface reference and one COM-style reference (the creator's).
**0x7FF4E10D4D4 `~ResponseItem()`**: clears the present-history pointer.

**`AddDxSurfaceReference()`** / **`ReleaseDxSurfaceReference()`** (inlined): the count; going from 1 to 0 calls
**0x7FF4E10EB9C `DxSurfaceReferenceReachedZero()`**: unless a failure was sent, `QueuePostPresentResponse(this)`; when that fails (87, a
zombie partition: `UCEERR_CHANNELSYNCABANDONED`) the failure is sent instead.

**`SetFailure(hr)`** (inlined everywhere in the binary; its trace is line 95): the first failure is stored and sent with `SendFailure`.

**0x7FF4E141DE0 `AdjustCaptureRef(n)`**: sets the DX surface count. Its only caller, `CComposition::MetaBitmapRenderTarget_CaptureBits`
(0x7FF4E1477B0, layer 8), passes 0 (the store is a constant in the binary).

## Relationships
`CPresentHistory` (queue, completion), `CWindowNode` and `CSurfaceManager` (the DX surface references, layer 10).
