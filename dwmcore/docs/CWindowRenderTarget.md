# CWindowRenderTarget

**Base:** `CRenderTarget` (-> `CMilSlaveResource`) · **Implements:** the `CRenderTarget` command slots and the `CMilSlaveResource` draw interface · **Size:** not recovered (the constructor and the members used reach +0x80; the allocation site is `CWindowManager`/`CComposition`)
**Source:** export/classes/CWindowRenderTarget.c (15 functions). Summary depth for `CreateBackgroundRenderData` (207 lines) and `EnsureCachedVisualImage` (67 lines).

## Purpose
The **per-window target of a redirected window**: a render target whose content is a visual tree (`CMilVisual` root) with a cached visual image and a background. It is the server-side counterpart of a top-level window that dwmredir redirects (the window's content is composed as a `CWindowNode`/visual into this target). Unlike `CSlaveHWndRenderTarget` (which presents to an HWND on the desktop), a `CWindowRenderTarget` is not presented on its own: it is registered with the composition's `CWindowManager` (`AddWindowTarget`, and `SetRootWindowTarget` for the window with id 1, the root/desktop window), and the window manager draws it into the desktop as a visual (`CMilCachedVisualImageDuce`) with its dimensions taken from the window's rectangle.

Lifetime: created by `MILCMD_HWNDTARGET_CREATE` (opcode 66, the window-target variant), attached to the window manager; removed by `Detach` (dtor calls `Detach` if attached).

## Field layout (selected)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x87 | `CRenderTarget` | | base (composition at +0x20, root visual +0x28, drawing context +0x30) |
| +0x80 | `BYTE` | m_attached | 1 after `AddWindowTarget`; `Detach` clears it |
| +0x38 | `QWORD` | m_windowId | `MILCMD_HWNDTARGET_CREATE` `cmd+8` (1 = the root window) `(guess)` |
| +0x40 | `CMilVisual *` | m_pVisual | root visual of the window (232-byte `CMilVisual`, `ProcessHeap->Alloc(232)`), `InsertChildAt` in `Initialize` |
| +0x48 | `CMilSlaveRenderData *` | m_pBackground | background render data (128-byte object) created by `CreateBackgroundRenderData`, released in the destructor |
| +0x58 | `CComposition *` | m_pComposition | copy of the composition pointer, used by the visual and window manager calls |
| +0x60 | `DWORD` | m_flags | `cmd+16` (`this[24]`) |
| +0x64 | `DWORD` | m_flags2 | `cmd+20` (`this[25]`) |
| +0x68 | `RECT` (16 bytes) | m_windowRect | `cmd+24` at create; used for the cached image dimensions |

## Vtable
`CWindowRenderTarget::vftable` at 0x7FF4E176810: QI (folded CMILCOMBase), AddRef (`CMilSlaveResource::AddRef`), Release (folded), deleting destructor (0x7FF4E1481A4), `CFlipChain::ProcessSection` stub (+0x20), `Initialize()` (+0x28, 0x7FF4E148284), `IsOfType` (+0x30, 0x7FF4E148C24: TYPE_WINDOWRENDERTARGET 0x1A), `UpdatePresentProperties` (no-op), `OnChanged` (`CMilSlaveResource`), `CFlipChain::ProcessSection` stubs (+0x48, +0x50), `SendGeometryModifiers` (no-op, +0x58), `ProcessSetRoot` (+0x60, 0x7FF4E148548), `ProcessSetClearColor` (+0x68, 0x7FF4E148600), `SendGeometryModifiers` (+0x70, +0x78), `ProcessUpdateWindowSettings` (+0x80, 0x7FF4E148638), `CRenderTarget::ProcessSetFlags` (+0x88, +0x90).

## Methods

### 0x7FF4E148170 `CWindowRenderTarget(CComposition *)`
Calls `CRenderTarget(comp)`, sets the vptr; members zeroed.

### 0x7FF4E1481E4 `~CWindowRenderTarget()`
If attached: `Detach()`. Releases the visual (`Release`, vtable +16). Destroys the background render data (`CMilSlaveRenderData` ctor-then-free, 128 bytes), then `~CRenderTarget`.

### 0x7FF4E148284 `Initialize()`
Creates the root visual: `ProcessHeap->Alloc(232)` and `CMilVisual(comp)` (error line 85 = `E_OUTOFMEMORY`); `AddRef`/`Release` pair; `visual->...+40` (`SetClip`-style setup) and `InsertChildAt` into the window's visual list (line 88 on failure). Creates a second visual (for the background) with the same pattern.

### 0x7FF4E148480 `ProcessCreate(CMilSlaveHandleTable *, MILCMD_HWNDTARGET_CREATE const *)` (opcode 66, window variant)
Returns early when the composition's device state is 1 (`comp+408`). Otherwise stores `m_windowId = cmd+8`, `m_flags = cmd+16`, `m_flags2 = cmd+20`, and the rectangle (`cmd+24`, 16 bytes); then:
- if `windowId == 1` and the window manager exists (`comp+200`): `CWindowManager::SetRootWindowTarget(manager, this)` and `AddWindowTarget(manager, this)` (error line 255);
- otherwise `AddWindowTarget(manager, this)` (error line 232).

### 0x7FF4E148548 `ProcessSetRoot(CMilSlaveHandleTable *, MILCMD_TARGET_SETROOT const *)` (opcode 69)
Looks up the visual (`GetResource(h, 0x12)`), removes the previous root from the visual (`CMilVisual::RemoveChild`) and inserts the new one (`CMilVisual::InsertChildAt`) under `m_pVisual`; then `RefreshBackground()` when the root changes (summary).

### 0x7FF4E148600 `ProcessSetClearColor(...)` (opcode 70) and 0x7FF4E148638 `ProcessUpdateWindowSettings(...)` (opcode 67)
`SetClearColor` calls `RefreshBackground()`. `UpdateWindowSettings` stores the new rectangle and flags, calls `RefreshBackground()` and `UpdateCachedVisualImageDimensions()`.

### 0x7FF4E1489D0 `RefreshBackground()` (55 lines)
Rebuilds the background render data for the current clear colour: `CreateBackgroundRenderData(colour, width, height, &m_pBackground)`, then `CMilVisual::SetContent` on the background visual and `CMilCachedVisualImageDuce::SetClearColor`, `PropagateFlags`.

### 0x7FF4E1486A4 `CreateBackgroundRenderData(D3DCOLORVALUE, UINT w, UINT h, CMilSlaveRenderData **out)` (207 lines)
Builds a render-data stream (`CMilDataStreamWriter::AddBlockData`) containing a solid-colour `CMILBrushSolid` rectangle of the window size, registers the render data with `CMilSlaveResource::RegisterNotifier`, and returns it. Summary depth: the stream layout is the `MILCMD_RENDERDATA` record format (see docs/dwmcore.md).

### 0x7FF4E148ABC `EnsureCachedVisualImage()` (67 lines)
Creates the `CMilCachedVisualImageDuce` (the window's cached image) on first use: `CMilCachedVisualImageDuce(comp)`, `SetClearColor`, `SetRootVisual(m_pVisual)`, `CMilVisual::SetClip`, `SetContent`, `SetWindowTargetDimensions` (through `UpdateCachedVisualImageDimensions`).

### 0x7FF4E148BD8 `UpdateCachedVisualImageDimensions()` (11 lines)
`CMilCachedVisualImageDuce::SetWindowTargetDimensions(rect)` with the window rectangle.

### 0x7FF4E1483E4 `Detach()` (40 lines)
`CWindowManager::RemoveWindowTarget(this)`; if this was the root window, `CWindowManager::SetRootWindowTarget(manager, NULL)`; clears `m_attached`.

### 0x7FF4E148388 `SetClip(CMilGeometryDuce *)`, 0x7FF4E1483AC `SetOffset(float, float)`
Forward to the root visual (`CMilVisual::SetClip`, `SetOffset`) and refresh the cached image dimensions.

### 0x7FF4E148C24 `IsOfType(MIL_RESOURCE_TYPE)`
`type == 0x1A` (TYPE_WINDOWRENDERTARGET) or the base `CRenderTarget` answer.

## Constants
| Value | Meaning |
|---|---|
| 0x1A (26) | `TYPE_WINDOWRENDERTARGET` |
| 232 | `CMilVisual` allocation size |
| 128 | `CMilSlaveRenderData` allocation size |
| 1 | window id of the root (desktop) window; also the `comp+408` state check in `ProcessCreate` |
| 0x80004001 / 0x8007000E | `E_NOTIMPL` stub / `E_OUTOFMEMORY` |
| Stack-capture lines | 85, 88 (Initialize), 232, 255 (ProcessCreate), and others in `CreateBackgroundRenderData` |

## Relationships
- Base: `CRenderTarget`. Registered with `CWindowManager` (see that doc or the window-manager group).
- Owns: root `CMilVisual`, background `CMilSlaveRenderData`, `CMilCachedVisualImageDuce` (cached image, created by `EnsureCachedVisualImage`).
- Used by: `CWindowNode` (redirected window content is placed under the visual), `CWindowManager` (ordering and the root window), `CSlaveHWndRenderTarget` (not directly).

## Open questions
1. `m_windowId` (+0x38) vs. the `cmd+8` field: confirm the command field name and whether `1` is the root window in all cases (`ProcessCreate`).
2. `CreateBackgroundRenderData` (207 lines): exact render-data record layout and the brush construction need a field pass.
3. The allocation site of `CWindowRenderTarget` (`CWindowManager::AddWindowTarget` path, not in this class) and the total size.
4. `Initialize`'s second visual (background) insertion order vs. the first (root): read lines 105-139.

## Re-implementation (layer 10)

`src/CWindowRenderTarget.{h,cpp}`. Fields: `+0x38` hwnd, `+0x40` root visual, `+0x48` content visual, `+0x50` client root, `+0x60`/`+0x64` width and height (from the
command's `reserved10`), `+0x68` clear colour, `+0x78` window node, `+0x88` cached visual image. The background is a render-data record `{48, 109, rect, brush index 1}`.
