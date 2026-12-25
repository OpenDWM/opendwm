# CMilHwndBitmapDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` §10, "dcompsuite"). **Base:** `CMilSlaveResource` ·
**Type:** 0x4F20 `TYPE_HWNDBITMAP` (and the abstract 0x4F07, DComp content) · **Command:** 0x4F45 `MILCMD_HWNDBITMAP`
(16 bytes: `{hwnd (8)}`).

## Purpose
10240's `CHwndBitmap` (type 81): a window as a visual's content, what `IDCompositionDesktopDevice::CreateSurfaceFromHwnd`
makes. The decoder creates it for type 81 and translates `HWNDBITMAP` (0x91); `HWNDBITMAP_UPDATEVISUAL` (0x92, a visual
instead of a window) is on no tape and has no row.

## State
- `m_hwnd`: the window of the last command.
- `m_pNode`: the window's node (`CWindowNode`, whose host key is its window), registered on, or nullptr while the window
  has none. The window manager keeps it current (`CWindowManager.md`, "OpenDWM: hwnd bitmaps").
- `m_fInUse`: set while it draws or measures, so that a window whose tree shows its own bitmap is not drawn inside itself.

## Methods
- `ProcessUpdate` (10240's 0x18010B550): keeps the window and asks the window manager for its node
  (`CWindowManager::AddHwndBitmap`). 10240 refuses the window it already has; ours takes it again.
- `SetNode` (10240's `SetVisual` 0x180006E44): registers on the new node, drops the old one and notifies its own
  listeners. Registered, it hears every change in the node's tree (`CMilVisual::PropagateFlags` notifies the tree
  listeners of the changed visual and its ancestors), and passes it on to the visuals that show it.
- `Draw` (10240's 0x180006F90): the node's tree through `CDrawingContext::DrawVisual`, under a translation that takes
  back the node's own offset (`GetWalkOffset`): the window at the content's origin, as 10240's `DrawVisual(visual, true)`
  draws it (`GetEffectiveOffset` subtracted).
- `GetBounds` (10240's `GetBoundsInternal` 0x180007040): the node tree's bounds (`m_rcBounds`, its parent's space)
  without the node's offset, after a precompute of the tree as `DrawVisual` runs one
  (`CMilCachedVisualImageDuce::PreComputeHelper`: what changed goes to the parent's additional dirty rectangles). Empty
  without a node.
- Destructor: leaves the window manager's list and unregisters from the node.

## Not kept
10240's cached visual image of the window (`EnsureCachedVisualImage`, for an hwnd bitmap as an image source or a brush)
and its command-list representations (Direct2D's): ours is a visual's content only.
