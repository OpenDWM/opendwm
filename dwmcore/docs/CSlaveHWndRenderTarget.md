# CSlaveHWndRenderTarget

**Base:** `CRenderTarget` (-> `CMilSlaveResource`) · **Implements:** the slave render-target command slots of `CRenderTarget`, `CMilSlaveResource`'s notifier and capture hooks; it is the server-side target for an HWND (a top-level window that dwmcore presents to) · **Size:** 0xD0-ish (fields up to +0x18F seen; the `CMILCOMBase` sub-object and the `DynArrayImpl<0>` at +0xD8 are in the ctor; the allocation is 168 bytes `ProcessHeap->Alloc(168)` for the `CCaptureBitmap`-path twin; the object itself is allocated by `CComposition` (not confirmed))
**Source:** export/classes/CSlaveHWndRenderTarget.c (46 functions). Summary depth for the composition (`Render`, 316 lines) and capture (`CompleteCaptureResponse`, 213 lines) paths.

## Purpose
The **window target**: the server-side render target that owns one HWND's composition. The `MILCMD_HWNDTARGET_CREATE` command (udwm opcode 66) creates it with the HWND, the target flags and the window rectangle. The target:
- owns (via `CMILFactory::CreateDesktopRenderTarget`) the **desktop render target** (`IMILRenderTargetHWND`, see `CDesktopRenderTarget` / `CDesktopHWNDRenderTarget`) that actually presents the content to the window's displays. The desktop RT pointer is kept at +0x38;
- renders the compose tree (`CComposeTop`, the top-level content list, and `CDrawingContext` for each frame) into that desktop RT in `Render`;
- presents at the end of the frame (`Present` -> the desktop RT's `Present(NULL)`);
- turns DXGI/D3D failures into window-level behaviour (`HandleWindowErrors`): release resources, deny screen access, invalidate the window, record telemetry;
- services the composition's requests for display changes (`NotifyInvalidDisplaySet`, `ReleaseTargetForDisplayChange`), and captures (magnifier, `CompleteCaptureResponse`).

It is owned by `CRenderTargetManager` (see that doc), which creates/destroys them as windows appear.

## Field layout (selected)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x37 | `CRenderTarget` | | base (CMilSlaveResource base, CComposition at +0x20, root visual at +0x28, drawing context at +0x30) |
| +0x38 | `IMILRenderTargetHWND *` | m_pDesktopRT | the desktop RT (`CMILFactory::CreateDesktopRenderTarget`); `Present` calls its slot +0x78 (`Present(RECT const *)`) |
| +0x40 | `IRenderTargetInternal *` | m_pRenderInterface | `GetRenderInterface` AddRefs and returns it (`MILERR_NO_HARDWARE_DEVICE`, line 600, when NULL); `GetPixelFormat` calls its +0x18 |
| +0x50 | `HWND` | m_hwnd | from `MILCMD_HWNDTARGET_CREATE` (`cmd+8`) |
| +0x58 | `float[4]` | m_rcWindow | the window rect of `TARGET_UPDATEWINDOWSETTINGS` (`cmd+8`, converted from `RECT`) |
| +0x68 | `BOOL` | m_fRTL | `cmd+0x28 != 0` (WPF `isRTL`) |
| +0x6C | `UINT` | m_windowLayerType | `cmd+0x18` (0..2); a change releases the resources |
| +0x70 | `UINT` | m_transparencyMode | `cmd+0x1C` (bits 0-2; 0 for layer type 0, without bit 1 for type 1) |
| +0x74 | `DWORD` | m_createFlags | flags from the create command (`cmd+0x28`), `& 0xFFFFFBEF` in marshal type 4; 0x10 marks the desktop target (`CRenderTargetManager::GetDesktopRenderTarget`); `SetNewUCETargetFlags` adds 0x40 for a translucent clear colour |
| +0x78 | `DWORD` | m_rtFlags | `MilRTInitialization` flags after `UpdateRenderTargetFlags` (bit 16 cleared); a change releases the resources |
| +0x7C | `D3DCOLORVALUE` | m_clearColor | from `cmd+0x18` at create and `TARGET_SETCLEARCOLOR`; alpha (+0x88) 1.0 in the ctor |
| +0x8C | `D3DCOLORVALUE` | m_colorKey (guess: name) | `cmd+0x30` of the window settings (compared as four floats) |
| +0x9C | `float` | m_constantAlpha | `cmd+0x20` |
| +0xA0 | `UINT` | m_disableCookie | `cmd+0x40`, stored when rendering is disabled |
| +0xA8 | `CPtrArrayBase` | m_deviceDependentResources | `CDeviceDependentResource *` registered by `RegisterDeviceDependentResource` (`InsertAt`, line 1667) |
| +0xC0 | `UINT64` | | 0 in the ctor |
| +0xD8 | `DynArrayImpl<0>` (0x20) | | inline storage of 8 elements at +0xF8 (layer 8) |
| +0x178 | `BYTE` | | `cmd+0x2C != 0` at create; 1 in the ctor |
| +0x179 | `BYTE` | m_fClearColorSet (guess) | 1 in the ctor and after `TARGET_SETCLEARCOLOR` |
| +0x17A | `BYTE` | m_windowGone | 1 when `HWND` is invalid or access is denied |
| +0x17D | `BYTE` | | 0 in the ctor |
| +0x17E | `BYTE` | m_presentInProgress | 0 in the ctor; cleared at the start of `Present` |
| +0x17F | `BYTE` | m_fRenderingEnabled | 1 in the ctor; the window settings' `renderingEnabled` with its cookie (WPF), 1 for a child; `Present` requires it |
| +0x180 | `BYTE` | | cleared by `TARGET_INVALIDATE`; `Present` skips when set |
| +0x181 | `BYTE` | m_fIsChild | `cmd+0x24 != 0` |
| +0x182 | `BYTE` | m_fSettingsChanged | 1 in the ctor and when a window setting changes |
| +0x183 | `BYTE` | m_fRecreateDisplaySet | `HWNDTARGET_RECREATEDISPLAYSET` sets it (with a desktop RT and `m_rtFlags & 0x10`) |
| +0x184 | `CComposition *` (unaligned) | | the ctor zeroes +0x184..+0x193 and writes the composition at +0x184 |
| +0x194 | `DWORD` | | 1 in the ctor |
| +0x1A0 | | (end) | sizeof 0x1A0 (factory types 0x18 and 0x19, `AllocClear(416)`) |

Ctor (`0x7FF4E1026B0`): `CRenderTarget(composition)`; vptr; `+0xA8 = 0`; array `DynArrayImpl<0>(this+0xD8, this+0xF8, 8)`; the window rect, `+0x6C..+0x78` and `m_disableCookie` 0; the clear colour's alpha 1.0; the byte flags as listed above. Layer 5 implements the command handlers, the device-dependent list and the flag updates (`src/CSlaveHWndRenderTarget.cpp`); the swap chain, `Render` and `Present` are layer 8 stubs.

## Vtable
Primary `CSlaveHWndRenderTarget::vftable` at 0x7FF4E176B90 (CMilSlaveResource and CRenderTarget slots):

| Slot | Method | Address |
|---|---|---|
| +00 | `CBitmapColorKey::QueryInterface` (folded CMILCOMBase QI) | 0x7FF4E0B5748 |
| +08 | `CMilSlaveResource::AddRef` | 0x7FF4E0B10A8 |
| +10 | `CSlaveHWndRenderTarget::Release` | 0x7FF4E0B2C70 |
| +18 | scalar deleting destructor | 0x7FF4E11937C |
| +20 | `CFlipChain::ProcessSection` (E_NOTIMPL stub) | 0x7FF4E155628 |
| +28 | `CFillTessellator::SendGeometryModifiers` (no-op) | 0x7FF4E0B44A8 |
| +30 | `IsOfType` (MIL type check) | 0x7FF4E0B30E0 |
| +38 | `UpdatePresentProperties` (no-op) | 0x7FF4E0B44CC |
| +40 | `OnChanged` (stub returns 1) | 0x7FF4E0B44B4 |
| +48 | `Render(bool *)` | 0x7FF4E0C1BA0 |
| +50 | `Present()` | 0x7FF4E0C2528 |
| +58 | `NotifyInvalidDisplaySet()` | 0x7FF4E11AB54 |
| +60 | `CRenderTarget::ProcessSetRoot` | 0x7FF4E0FE75C |
| +68 | `ProcessSetClearColor(CMilSlaveHandleTable *, MILCMD_TARGET_SETCLEARCOLOR const *)` | 0x7FF4E14A384 |
| +70 | `ProcessInvalidate(CMilSlaveHandleTable *, MILCMD_TARGET_INVALIDATE const *, void const *, UINT)` | 0x7FF4E14A3CC |
| +78 | `CFlipChain::ProcessSection` (E_NOTIMPL) | 0x7FF4E155628 |
| +80 | `ProcessUpdateWindowSettings(CMilSlaveHandleTable *, MILCMD_TARGET_UPDATEWINDOWSETTINGS const *)` | 0x7FF4E14A1C0 |
| +88 | `InvalidateRect(RECT *)` | 0x7FF4E0F6F5C |
| +90 | `ReleaseTargetForDisplayChange()` | 0x7FF4E0FD978 |

Other slots of this class are the inherited `CRenderTarget` ones (`ProcessSetFlags` E_UNEXPECTED, `GetDrawingContext`, etc.). The `IRenderTargetInternal`-style calls the composition makes (`GetRenderInterface`, `GetPixelFormat`, `GetNumberOfDisplays`, `GetPresentStatistics`, `GetLastPresentCount`, `AdvanceFrame`, `WaitForVBlank`, `KeepOnlyFullValidRealizations`, `TryReleaseNonResidentVideoMemoryResources`, `DestroyReleasedVideoMemoryResources`, `CompleteCaptureResponse`, `RenderForCapture`) are ordinary (non-vtable) methods here.

## Methods

### 0x7FF4E0C1BA0 `Render(bool *presented)` (316 lines)
Per frame:
1. If the window is not visible or suspended (`m_visible`/`m_suspended`) or `m_windowGone`: return without rendering.
2. `GetDrawingContext(&ctx)` (inherited, creates `CDrawingContext` on first use); `ctx->BeginFrame`; `CComposeTop::Render` / `FullRender` (full repaint when `m_needsRecreate`, else only dirty content), `SubtractOverdraw` (occlusion removal), `NewContentRendered` (bookkeeping), `CDrawingContext::Render` (walks the visual content into the desktop RT via its IMILRenderTarget), `EndFrame`.
3. The monitor rotation transform (`CalculateMonitorRotationTransform`, rotation 90/180/270 of the window's display) is applied to the top-level matrix.
4. Errors from the draw calls are routed through `HandleWindowErrors`.
Output: `*presented` = whether anything was drawn.

### 0x7FF4E0C2528 `Present()`
1. `m_presentInProgress = 0`.
2. If the desktop RT exists and `m_visible && !m_suspended && !m_windowGone`: `hr = m_pDesktopRT->Present(NULL)` (IMILRenderTargetHWND slot +0x78; `CDesktopHWNDRenderTarget::Present` -> `CDesktopRenderTarget::Present`). Error -> `DoStackCapture(hr, 422)` and `HandleWindowErrors(hr)`.
3. If `g_uMilPerfInstrumentationFlags & 2`: `PostMessageW(hwnd, WM_USER (0x400), 0x7B, 456)` (perf marker).
4. `m_needsRecreate = 0`; `HandleWindowErrors(0)`.

### 0x7FF4E0B3AE0 `HandleWindowErrors(HRESULT hr)` (policy table, see below)
### 0x7FF4E0B3050 `CheckDeviceState()`
Calls `EnsureRenderTargetInternal` when needed, then `HandleWindowErrors` on the result of `CD3DDeviceLevel1::CheckDeviceState` for the desktop RT's swap chain (`CSwapChainBase`).

### 0x7FF4E0B5860 `EnsureRenderTargetInternal()` (151 lines)
Creates the desktop RT when missing: `CComposition::GetSfmSurfaceManager`, `CLogicalSurfaceHandleMap::EnsureTextures` (the window's sprite textures), `CMILFactory::CreateDesktopRenderTarget(hwnd, flags, layer, displaySet)` (the factory picks `CDesktopHWNDRenderTarget` or the full-screen one), `SetupMonitorRotation`, `SetNewUCETargetFlags`. If it fails, `HandleWindowErrors`.

### 0x7FF4E0FBDC4 `SetupMonitorRotation(CMILFactory *, bool *changed)`
Reads the display for the window (`CDisplayManager::GetCurrentDisplaySet` -> `CDisplaySet::GetDisplay(index)`), derives the rotation from `CDisplay+0x2F8` (rotation) and returns whether it changed (then `ReleaseResources`).

### 0x7FF4E0B63B8 `CalculateMonitorRotationTransform(CMatrix *out)`
Builds the rotation (90/180/270 degrees, `CBaseMatrix::Rotate`) and translation (`CBaseMatrix::Translate`) for the display; returns 0 (identity) or 1.

### 0x7FF4E0FD990 `ReleaseInternalSwapChainResources(bool keepDesktop)` and 0x7FF4E0FBEB4 `ReleaseResources(bool)`
`ReleaseResources` flushes the present history (`CPresentHistory::FlushPresentHistory`), releases the drawing context (`CRenderTarget::ReleaseDrawingContext`) and the desktop RT (unless `keepDesktop`), and the swap chain resources. `ReleaseInternalSwapChainResources` is the display-change variant (called from `ReleaseTargetForDisplayChange`).

### 0x7FF4E11AB54 `NotifyInvalidDisplaySet()`
`ReleaseResources(...)`: the display set changed; the next frame rebuilds the desktop RT.

### 0x7FF4E0F7108 `InvalidateOccludedRTs(long)`
Forwards to `InvalidateInternal` for occluded displays and returns `DXGI_STATUS_OCCLUDED` (0x087A0001).

### 0x7FF4E0F6F5C `InvalidateRect(RECT *)` / 0x7FF4E0F6F64 `InvalidateInternal(RECT const *)`
Marks the given rectangle (or the whole window when NULL) dirty in the compose tree (`CComposeTop::AddDirtyRect`-equivalent) and sets `m_dirty`. `InvalidateInternal(MilRectF const *)` (0x7FF4E0B458C) is the float overload.

### 0x7FF4E14A1C0 `ProcessUpdateWindowSettings(...)` (MILCMD_TARGET_UPDATEWINDOWSETTINGS, opcode 67)
Stores the new window settings (flags via `UpdateRenderTargetFlags`, the window rect via `CalculateWindowRect` (GetClientRect) in `UpdateWindowSettingsInternal`), releases resources if the flags changed.

### 0x7FF4E1024A4 `ProcessCreate(...)` (MILCMD_HWNDTARGET_CREATE, opcode 66)
`m_layered = (cmd+44 != 0)`; `m_windowRect = cmd+24 (16 bytes)`; `m_hwnd = cmd+8`; `m_createFlags = cmd+40` (masked when the device state is 4); `UpdateRenderTargetFlags(flags)`.

### 0x7FF4E14A364 `ProcessRecreateDisplaySet(...)` (MILCMD_HWNDTARGET_RECREATEDISPLAYSET, opcode 68)
Returns S_OK; the actual re-creation happens at the next `Render` through `NotifyInvalidDisplaySet` (no-op here).

### 0x7FF4E14A384 `ProcessSetClearColor(...)` (opcode 70) and 0x7FF4E14A3CC `ProcessInvalidate(...)` (opcode 71)
`SetClearColor` stores the `MilColorF` clear colour and sets the UCE target flags (`SetNewUCETargetFlags`). `ProcessInvalidate` calls `InvalidateInternal` with the rectangle in the command.

### 0x7FF4E10C6E4 `CompleteCaptureResponse(IMilServerChannel *, MilPointAndSizeL const &, DXGI_FORMAT, long *)` (213 lines) and 0x7FF4E10E50C `RenderForCapture(RECT const *)` (92 lines)
Magnifier capture (`MILCMD_TARGET_CAPTUREBITS` path): `RenderForCapture` draws the target into a `CDrawingContext` created for the capture (`CDrawingContext::Create`), with the monitor rotation; `CompleteCaptureResponse` creates a `CCaptureBitmap`, copies the back buffer rectangle (`CCaptureBitmap::CopyBitsFromBackBuffer`, `GetRenderRect`), and sends the response. `CaptureResponseFailure` (0x7FF4E14A524) sends the failure reply.

### 0x7FF4E0C34F0 `GetLastPresentCount(UINT *, UINT *)`, 0x7FF4E0B3E4C `GetPresentStatistics(UINT *, DXGI_FRAME_STATISTICS *)`, 0x7FF4E0DCC40 `GetRenderInterface(bool, IRenderTargetInternal **)`, 0x7FF4E0E5B70 `GetPixelFormat(DXGI_FORMAT *)`, 0x7FF4E14A4B0 `GetNumberOfDisplays(UINT *)`, 0x7FF4E0C19E8 `WaitForVBlank()`, 0x7FF4E0C35C8 `AdvanceFrame(UINT)`
Thin wrappers over the desktop RT (`EnsureRenderTargetInternal` first). Errors go through `HandleWindowErrors`.

### 0x7FF4E0F52CC / 0x7FF4E0F53A8 `Register/UnRegisterDeviceDependentResource(CDeviceDependentResource *)`
`CPtrArrayBase::InsertAt` / `Remove` on the target's array (+0x58).

### 0x7FF4E0FD978 `ReleaseTargetForDisplayChange()`
`ReleaseInternalSwapChainResources(false)`; returns 0.

### 0x7FF4E11C4F0 `AddNewComposeTopContent(CMilImageSource *, CMilGeometryDuce *, CMILMatrix const &)` (59 lines)
Adds one content item (an image plus clip geometry and transform) to the window's `CComposeTop` list (`CComposeTop::AddNewContent`), used by the top-level composition.

### 0x7FF4E14A07C `CalculateWindowRect()`
`GetClientRect(hwnd)` then converts to the target's coordinates; returns the window rectangle used by `Present`/SetPosition (failure stores `GetLastError`).

### 0x7FF4E1193BC `~CSlaveHWndRenderTarget()`
`CPtrArrayBase::Clear`, `ReleaseResources(true)`, `CRenderTarget::~CRenderTarget`.

## HandleWindowErrors (policy)
`hr` values, with the action taken (`ReleaseResources(1)` = drop D3D resources and rebuild later; `SetScreenAccessDenied` = mark no access; `InvalidateRect(hwnd)` = repaint the window):

| HRESULT | Name / meaning | Action |
|---|---|---|
| 0x80070578 | `ERROR_INVALID_WINDOW_HANDLE` (HWND gone) | `m_windowGone = 1` (line 0x4E3 = 1251 stack capture) |
| 0x800705B6 | (Win32 `ERROR_...`, no action beyond invalidate) | invalidate window |
| 0x88980005 | access denied to the screen | `SetScreenAccessDenied`, invalidate |
| 0x88980006 | `WGXERR_DISPLAYSTATEINVALID` (name `(guess)`) | `ReleaseResources(1)`, `SetScreenAccessDenied`, invalidate; `m_needsRecreate = 1`, `m_dirty = 1` |
| 0x8898008D | DXGI/display "not usable" | `ReleaseResources(1)`, `SetScreenAccessDenied`, invalidate |
| 0x8898008E | driver-related (records the display driver name in WinSQM if opted in) | falls into the 0x88980006 path |
| 0x88980084, 0x8898008B | handled as "ignore" (LABEL_33) | |
| any other negative | `ReleaseResources(1)` | `m_needsRecreate = 1`, `m_dirty = 1` |
| 0x80000003 | fatal state used by the desktop HWND RT on error (see CDesktopHWNDRenderTarget) | not handled here |
| 0x087A0001 | `DXGI_STATUS_OCCLUDED` | returned by `InvalidateOccludedRTs` |

## Constants
| Value | Meaning |
|---|---|
| 0x400 (WM_USER) | perf marker message |
| 0x7B, 456 | perf marker arguments |
| 0x3F800000 | 1.0f initial value of +0x88 |
| 0x80070578, 0x800705B6, 0x88980005, 0x88980006, 0x8898008D, 0x8898008E | error codes above |
| 0xFFFEFFFF | mask applied in `UpdateRenderTargetFlags` (clear flag bit 16) |
| 0xFFFFFBEF | mask applied to create flags when the device state is 4 |
| 4 | device state (composition +408) that means "display lost" |
| 1251 (0x4E3) | HandleWindowErrors stack capture for invalid HWND |
| 422 (0x1A6) | Present stack capture |

## Relationships
- Base: `CRenderTarget`. Owned by: `CRenderTargetManager` (see that doc) and referenced from the composition (`CComposition`'s target list).
- Owns: desktop RT (`CDesktopHWNDRenderTarget` or `CDesktopFullScreenRenderTarget`, via `CMILFactory::CreateDesktopRenderTarget`), `CComposeTop` content list, `CDrawingContext` (inherited), `CCaptureBitmap` for captures.
- Uses: `CDisplayManager::GetCurrentDisplaySet`, `CDisplaySet::GetDisplay`, `CLogicalSurfaceHandleMap::EnsureTextures`, `CPresentHistory::FlushPresentHistory`, `CDwmCoreWinSqm`, `CD3DDeviceLevel1::CheckDeviceState`, `CBaseMatrix::Rotate/Translate`.
- Commands: MILCMD 66 (create), 67 (update window settings), 68 (recreate display set), 69 (set root, inherited), 70 (set clear colour), 71 (invalidate), 73 (capture bits, `CompleteCaptureResponse`), see docs/dwmcore.md.

## Open questions
1. Exact object size and the owner that calls `new` for it (`CRenderTargetManager::...` around 0x7FF4E101320 or `CComposition`): read the allocation in `CRenderTargetManager` (line 416 `ProcessHeap->Alloc`, size unknown).
2. The `+0x188`/`+0x190` capture and composition members are `(guess)`; read `CompleteCaptureResponse` (0x7FF4E10C6E4) and `Render` for their names.
3. `Render` (316 lines) only summarised: the order of `CComposeTop` calls and the "full render" condition (`m_needsRecreate` vs `m_dirty`) need a line pass.
4. Confirm the meaning of `WGXERR_DISPLAYSTATEINVALID` (0x88980006) and 0x8898008D: the names are `(guess)`; cross-check the `MILERR` table in the udwm `milcore.h` if it appears there.
5. `0x88980084` and `0x8898008B` are ignored by `HandleWindowErrors` (LABEL_33); read the asm to see whether that path also invalidates.

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

Implemented in full except where the drawing context and compose top are layer 9 stubs (`src/CDrawingContext.h`,
`src/CComposeTop.h`: `CDrawingContext::Create` fails, so `Render` stops at line 89 until layer 9).

Corrected fields: +0x48 `IDesktopFullScreenInternal *m_pFullScreen`; +0xB0 `CMilRectF m_rcDirty` (the invalid union); +0xC0
`CComposeTop *`; +0xC8 `CMilRectF m_rcAccumulated`; +0xD8 `DynArray<MilRectF> m_rgInvalidRects` (8 inline at +0xF8); +0x179
`m_fNeedsFullRender` (not "clear colour set"); +0x17A `m_fWindowGone`; +0x17B `m_fFullInvalid`; +0x17C `m_fDirty`; +0x17D
`m_fHasAccumulatedRects`; +0x17E `m_fPresentNeeded`; +0x180 `m_fScreenAccessDenied`; +0x184 `GUID m_guidKey` (the composition
pointer, then zeros: the key of `CMILFactory::CreateDesktopRenderTarget`); +0x194 `MonitorRotationData` (rotation, width, height).

`HandleWindowErrors`: invalid window -> `m_fWindowGone`, release, S_OK; 0x800705B6 -> repaint, S_OK; `MILERR_SCREENACCESSDENIED` -> denied,
repaint, S_OK; `DISPLAYFORMATNOTSUPPORTED`/`GENERIC_IGNORE` -> release, S_OK; `NO_HARDWARE_DEVICE` -> release, denied, repaint, kept;
`NEED_RECREATE_AND_PRESENT` and `DISPLAYSTATEINVALID` -> release, denied, repaint, `DISPLAYSTATEINVALID`; anything else -> release, kept.
All set `m_fNeedsFullRender` and `m_fSettingsChanged`. The SQM call (`CDwmCoreWinSqm::RecordDisplayDriverName`) and the ETW events are
omitted. `EnsureRenderTargetInternal` does not yet call `CLogicalSurfaceHandleMap::EnsureTextures` and
`EnsureTexturesForFlipModelSurfaces` (STUB, layer 10).
