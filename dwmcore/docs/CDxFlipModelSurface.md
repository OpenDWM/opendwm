# CDxFlipModelSurface

**Base:** `CMilSlaveResource` · **Implements:** none (its content is the DX flip-model swap chain's back buffers, bound to textures) · **Size:** 0x148 bytes (328) (factory type 0x39, `AllocClear(328)`, `CResourceFactory.md`; ctor 0x7FF4E111B40, dtor 0x7FF4E111130)
**Source:** export/classes/CDxFlipModelSurface.c (19 functions). Command: opcode 100 (`MILCMD_DXFLIPMODELSURFACE`, 16 bytes: a 64-bit swap-chain handle). Owner lists: `CSurfaceManager` (the SFM surface list) and `CWindowNode` (+0x258 list, back-list at +0x108 of this object). Related: `CWindowNode.md` (flip-model surfaces, `SetDxFlipModelSurface`), `CSurfaceManager.md`, `CFlipChain.md`.

## Purpose
A DirectX **flip-model** surface: the back buffers of an application's DXGI swap chain that dwmredir shares with dwmcore (the DX redirection path, "DX flip model" = Windows 7's `DxgKrnl` shared present). The composition does not own the swap chain; it opens it by its shared handle (`CSurfaceManager::DxOpenSwapChain`), creates textures on the composition's device, and presents the window's content from the latest completed back buffer. Each present is tracked by a `D3DKMT_FLIPMODEL_PRESENTHISTORYTOKEN`; `AddTokenForRenderContent` attaches a frame-timing token (`FRAME_TIME_INFO`, group 2) to the surface when it is drawn.

Lifetime: created by the factory; `ProcessUpdate` (opcode 100) opens the swap chain; `Reset(bool)` / `ReleaseBinding` close it when the application goes away. Registered in the surface manager's list (`AddDxFlipModelSurface`) and in each `CWindowNode` that shows it (`CWindowNode::SetDxFlipModelSurface`, back-list `+0x108`).

## Command layout (opcode 100)
`Type` (+0), `Handle` (+4), `QWORD hSharedSwapChain` (+8: the DX shared handle, passed to `CSurfaceManager::DxOpenSwapChain`). 16 bytes (the dispatcher's size check is `> 2` on the op group; the payload is 16).

## Field layout (partly recovered)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x20 | `CComposition*` | m_pComposition | set by the ctor (`this[15]` (+0x78) is used as composition in some paths: `this[15]`) |
| +0x28 | `DWORD` | m_width | from the swap chain info (`_DWM_SWAPCHAIN_INFO`) |
| +0x2C | `DWORD` | m_height | |
| +0x30 | `DWORD` | m_format | `DXGI_FORMAT` of the back buffer |
| +0x38 | `DWORD` | m_bufferCount | |
| +0x3C | `BYTE` | m_hasAlpha | `HasAlphaChannel(format)` |
| +0x40 | `UINT64` | m_hSharedSwapChain | the shared handle (`cmd+8`, stored as `this[16]`) |
| +0x50 | `UINT64` | m_swapChainId | `this[17]` (`v27` from the open call) |
| +0x58 | `UINT64` | m_presentToken | `this[19]` (`v31`), the present-history key (`ProcessPresentHistoryToken`) |
| +0x68 | `DynArrayImpl<0>` (0x20 B) | m_tokens | present-history records (40-byte elements: `D3DKMT_FLIPMODEL` token copies), data +0xA8, count +0xC0 (`this[21]`, `this[48]`) |
| +0xD0 | `BYTE` | m_bindingValid | `this+206`: set to 1 after `AddDxFlipModelSurface` |
| +0xF8 | `LIST_ENTRY` | m_pendingUpdates | list head used by `CheckForNoPendingUpdates`, `ProcessPresentHistoryToken` (`this+248` in `AddTokenForRenderContent`) |
| +0x148 | | (end) | sizeof 0x148 |

The field table is incomplete (open questions). Offsets are from the pseudocode's `this[N]` (QWORD) and `*(DWORD*)(this+4N)` forms.

## Vtable
Slot 6 `IsOfType` (0x7FF4E110024; `t == 57`), `GetBounds(CContentBounder *, MilRectF *, bool *)` (0x7FF4E110260), `CheckForNoPendingUpdates()` (0x7FF4E112230), `AddTokenForRenderContent()` (0x7FF4E1103B0), `ApplyUpdates()` (0x7FF4E10FD20), `ProcessPresentHistoryToken(token, uint)` (0x7FF4E110498), `PropagateVisualTreeUpdates(token)` (0x7FF4E1105B8), `Reset(bool)` (0x7FF4E110E04), `ReleaseBinding(bool)` (0x7FF4E110E34), `ReleaseDeviceResources()` (0x7FF4E110F70), `EnsureBitmapObjects()` (0x7FF4E111704), `EnsureTextures()` (0x7FF4E111C20), `EnsureAssociatedDisplayId(CDisplaySet const *)` (0x7FF4E111F6C), `OpenPresentLimitSemaphore(UINT64, void **)` (0x7FF4E112054), `RecreateTextures()` (0x7FF4E14B710), `SetDisplayRestriction(UINT, bool)` (0x7FF4E14B7A0).

## Methods
### 0x7FF4E111830 `ProcessUpdate(handles, cmd)` (opcode 100)
1. `Reset(false)`: drops any previously opened swap chain.
2. `m_hSharedSwapChain = cmd+8`.
3. `sfm = comp.GetSfmSurfaceManager()`; `hr = CSurfaceManager::DxOpenSwapChain(sfm, hShared, &info, &swapChainId)`. Failure: if `hr` is one of the "swap chain gone / not accessible" codes (`-2003304304` (0x88982F10-family), `-2147019873`, `E_ACCESSDENIED` `0x80070005`, `E_HANDLE` `0x80070006`, `0x80070002`), call `Reset(true)` and return 0 (the update is silently dropped). Other failures → `DoStackCapture`, return `hr`.
4. Store the info: `m_width`, `m_height`, `m_format`, `m_bufferCount`, `m_hasAlpha = HasAlphaChannel(format)`.
5. Choose the display-restriction class from the format (`this[16] = 2` for formats 2 and 10, `1` for 11, 24, 28, 61 and 87..88, else the default); stored at +0x40 (`this[16]` DWORD, guess).
6. `m_swapChainId`, `m_presentToken` from the open call.
7. `CSurfaceManager::AddDxFlipModelSurface(sfm, this)`; `m_bindingValid = 1`.
8. `EnsureBitmapObjects()` then `EnsureTextures()`. Failures → `DoStackCapture`, return.

### 0x7FF4E1103B0 `AddTokenForRenderContent()`
If the pending-update list is not empty (`this+248` not self-linked): `FRAME_TIME_INFO::AddTokenForRenderContent(comp.frameInfo (comp+488), this+224, …)` (failure → `DoStackCapture(hr, 0x3F4)`); when the render-content ETW event is enabled, the surface's counters are logged.

### 0x7FF4E110498 `ProcessPresentHistoryToken(token, uint)`: the completion of a present (`D3DKMT_FLIPMODEL_PRESENTHISTORYTOKEN`): matches the token against the pending records (the `m_tokens` array and the list at +0xF8), marks them complete, calls `PropagateVisualTreeUpdates(token)` for the windows that show the surface.

### 0x7FF4E1105B8 `PropagateVisualTreeUpdates(token)`: for each `CWindowNode` in the surface's back-list (+0x108), marks the node dirty (`CMilVisual::PropagateFlags` / `CWindowNode::ProcessPresentHistoryToken` path), so that the frame re-composes the new back buffer.

### 0x7FF4E112230 `CheckForNoPendingUpdates()`: true when `m_tokens` is empty and the pending list is empty (used by `CWindowNode::DiscardOutdatedDxFlipModelSurfaces`).

### 0x7FF4E111704 `EnsureBitmapObjects()` / 0x7FF4E111C20 `EnsureTextures()` / 0x7FF4E14B710 `RecreateTextures()`: create (or recreate after device loss) the texture objects for each back buffer on the composition's device; errors `DoStackCapture`.

### 0x7FF4E110E04 `Reset(bool releaseHandle)` and 0x7FF4E110E34 `ReleaseBinding(bool)`: release the swap chain (`CSurfaceManager::DxReleaseSwapChain`) and clear the binding; `ReleaseBinding` also removes the surface from the surface manager list (`RemoveDxFlipModelSurface`).

### 0x7FF4E110F70 `ReleaseDeviceResources()`: releases the textures (device lost path).

### 0x7FF4E111130 `~CDxFlipModelSurface()`: `ReleaseBinding(true)`, `ReleaseDeviceResources()`, frees the token array, `~CMilSlaveResource()`.

### 0x7FF4E110024 `IsOfType(t)` → `t == 57`.

### 0x7FF4E14B7A0 `SetDisplayRestriction(UINT, bool)`: marks the surface's display restriction (per display id) when it is shown on a display set; `EnsureAssociatedDisplayId` maps a display set to its id (0x7FF4E111F6C).

### 0x7FF4E112054 `OpenPresentLimitSemaphore(UINT64, void **)`: opens the present-limit semaphore of the swap chain (for frame pacing).

## Constants
- Opcode 100; payload 16 bytes. Type 57 (0x39) exact.
- `DXGI_FORMAT` values 2 and 10, 11, 24, 28, 61, 87..88 select the display restriction class.
- Swap-chain error codes tolerated in `ProcessUpdate`: `-2003304304`, `-2147019873`, `0x80070005`, `0x80070006`, `0x80070002`.
- `DoStackCapture` lines: 0x3F4 (AddTokenForRenderContent), others not traced.

## Relationships
- Owner lists: `CSurfaceManager` (`AddDxFlipModelSurface` / `RemoveDxFlipModelSurface`), `CWindowNode` (+0x258 list and the reverse back-list at this+0x108).
- Uses: `CSurfaceManager::{DxOpenSwapChain, DxReleaseSwapChain, DxQuerySwapChainBindingStatus, DxSetSwapChainBindingStatus}`, `CComposition::GetSfmSurfaceManager`, `FRAME_TIME_INFO`, `CDisplaySet`, texture creation on the device (`CD3DDeviceLevel1`, group 2/4).
- Used by: `CWindowNode::RenderContent` (current DX flip-model surface, +0x250), `CWindowNode::ProcessNotifyDxUpdate`, `CSurfaceManager`.

## Open questions
1. The full field layout (after +0x58) is not mapped; the token array element (40 bytes) and the list head (+0xF8) need the asm.
2. The meaning of `this[16]` (+0x40) as the display-restriction class, and the mapping of the format list, are inferred from the branch structure; confirm in `ProcessUpdate` (0x7FF4E111830).
3. The `ProcessPresentHistoryToken` matching rules were only summarised.
4. The opcode-100 dispatch size is listed in dwmcore.md §19 as 16 bytes; confirm against the dispatcher (`CComposition.c`, case 0x64).

## Re-implementation (layer 10)

`src/CDxFlipModelSurface.{h,cpp}`: 0x148 bytes, `DWM_FLIPMODEL_TOKEN`, `IsReady`, `MarkOutdated`. Runs on the VM under a D3D9Ex FlipEx window.

On the first `EnsureTextures` of a surface, `CDesktopRenderTarget::GetBitmapSharedHandle` can fail once with `MILERR_ADAPTER_NOT_FOUND` (`CDisplaySet::GetDisplayIndexFromAdapterLUID`,
line 1240). The next frame succeeds: the window shows its content, as it does under the original.
