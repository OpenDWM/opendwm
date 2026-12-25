# CMilCompositionSurfaceBitmapDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D2e). **Base:** `CMilSlaveResource` · **Type:** 0x4F06
`TYPE_COMPOSITIONSURFACEBITMAP` (and the abstract 0x4F07, DComp content) · **Command:** 0x4F0C
`MILCMD_COMPOSITIONSURFACEBITMAP` (20 bytes: `{hSurface (8), flags}`).

## Purpose
10240's `CCompositionSurfaceBitmap` (type 79): a DirectComposition surface or composition swap chain, as a primitive
group's surface (`PRIMITIVEGROUP_ADDSURFACERESOURCES`) or a visual's content (`VISUAL_SETCONTENT`). The surface itself,
its binding, its buffers opened on dwmcore's device and the buffer it shows now, are the platform layer's
(`src/platform/DCompSurfaces.h`); the resource holds a reference and listens for its updates.

## State
- `m_pSurface`: a `DCompSurfaces::Surface` reference, or nullptr.
- `m_fIgnoreAlpha`: the command's flags are not 0. dcomp sets them on a surface of `DXGI_ALPHA_MODE_IGNORE`, whose
  buffer is a premultiplied atlas's (`CAtlasSurfacePool::GetSurfaceProxyNoRef`, dcomp 0x18003D98C: alphaMode !=
  PREMULTIPLIED); 10240 keeps them at +450 and draws such a bitmap with the pixel shader that ignores alpha
  (`CDrawingContext`, `CPrimitiveGroupDrawListGenerator`). `IsOpaque` counts them.

## Methods
- `ProcessUpdate`: a handle of 0 leaves no surface. Otherwise the surface of the handle (`DCompSurfaces::Resolve`,
  10240's `ProcessUpdate` 0x180071270 through `CCompositionSurfaceManager::GetOrCreateCompositionSurfaceInfo`
  0x18006E778); a handle that is no surface fails with `UCEERR_MALFORMEDPACKET` (OpenDWM's line 40801), as 10240's.
  The resource registers as a listener (40802) and drops the old surface. A surface that shows no buffer yet asks the
  kernel for the one it shows now (`DCompSurfaces::EnsureShown`, dcomp #508 `QueryCompositionSurfaceRenderingRealization`),
  as 10240's `UpdateSurfaceInfo` (0x1800710F8) does through `EnsureBitmapRealization` (0x180070E58) and
  `CCompositionSurfaceInfo::QueryRenderingRealization` (0x1800705A4): the kernel sends a buffer only in the updates of
  the frame it was presented in, so a surface presented before this DWM started (or before its surface was resolved
  again) would show nothing until its next present (D2g: Start's and Settings' atlases after a restart of our DWM).
  Then it notifies its own listeners. The handle stays
  the sender's (KernelFrame closes the kernel's handles after the item). On a build without composition surfaces every
  handle fails.
- `GetBitmapNoRef`: the shown buffer as a bitmap (`CBitmapOfDeviceBitmaps` over a `CD3DVidMemOnlyTexture`), or nullptr
  until an update, or the kernel's answer when the bitmap named the surface, showed one that could be opened.
- `IsOpaque`: the shown buffer's alpha means nothing: `m_fIgnoreAlpha`, or the buffer's alpha mode is unspecified or
  ignore (`DCompSurfaces::IsOpaque`, as 10240's `CCompositionSurfaceBitmap::IsOpaque` 0x18000AAC0).
- `IsSwapChain`: the surface's buffers are a swap chain's (`DCompSurfaces::IsSwapChain`: its binding's type, kept by
  `Bind`); `GetShownPart`: the shown part and its transform (`DCompSurfaces::GetShownPart`). For a Windows.UI.Composition
  primitive (`CMilPrimitiveDuce`, D7c), which sizes a swap chain by its shown part and another surface by its own source
  rectangle.
- `GetBounds`: the shown part of the buffer through the surface's transform (`DCompSurfaces::GetShownPart`), empty
  without a buffer.
- `Draw(context, prcDest, pClip)`, as a visual's content (no destination, no clip): the shown part (the source
  rectangle, else the whole buffer) under the surface's transform (the part moved to the origin, the rotation, the swap
  chain's matrix: 10240's `CDxHandleBitmapRealization::GetTransform` 0x180046F30), one shape in the target's space filled
  with the buffer through that transform (lines 40811/40812). As a window's FlipEx content (`CWindowNode.md`, "OpenDWM's
  FlipEx content"), the surface's space (`GetBounds`) is stretched over `*prcDest` too, and the shape cut by `pClip`
  (41502). An opaque buffer is drawn through a colour transform that sets its alpha to the opacity (41501, 41503-41504);
  otherwise an opacity below 1 (the multiply-opacity visuals' above, `CDrawingContext::GetContentOpacity`) is an alpha
  scale (41505). 10240's `Draw` (0x18000AE60) also honours the surface's size preferences, stretch and direct flip; ours
  does not.
- `OnSurfaceUpdated(prcDirty)` (`DCompSurfaces`'s listeners; 10240's `NotifyUpdate` 0x180070C60): a new picture
  (another buffer, other attributes) is a change of the bitmap (`NotifyOnChanged`); a part of the same picture that
  changed (the update's dirty region and scrolled rectangle, in the buffer's pixels) is redrawn in the visuals that show
  the bitmap, through the surface's transform (`CMilVisual::InvalidateContentRect`).
- Destructor: removes itself as a listener and releases the surface.

## Relationships
- `DCompSurfaces::ProcessUpdates` (KernelFrame, each frame's surface updates) changes the shown buffer and notifies the
  listeners: a primitive group that holds the bitmap, and through it its visual, redraw. It takes an update as 10240's
  `CCompositionSurfaceInfo::ProcessSurfaceUpdate` (0x180070748) does: a binding other than the surface's drops its
  buffers and shows nothing until a realization is found (binding 0: nothing); the realization is the buffer of its index
  and key (`+0xC8`/`+0xCC` of the update), and one that no buffer has binds again and looks again (a swap chain's buffers
  made anew under the same binding). Buffers are opened for the alpha mode of the update that bound them; an update with
  another binds again. Each update's GPU fence is released on the GPU timeline when the surface's binding opened the
  swap chain's fence on dwmcore's device (`IDXGIDeviceDWM::ReleaseResources`, as 10240's), else through the kernel within
  its frame (`SignalGpuFenceInFrame`, as 10240 does for an update it cannot take; `DCompSurfaces.h`).
- `CMilPrimitiveGroupDuce::DrawSurfacePrimitive` and `CMilVisual::RenderContent` read `GetBitmapNoRef`.
- Not kept: system-memory realizations, stereo and YUV buffers, direct flip, scroll copies (the scrolled rectangle is
  redrawn).
