# CHwDisplayRenderTarget

**Base:** `CHwSurfaceRenderTarget` (-> `CBaseSurfaceRenderTarget<CHwRenderTargetLayerData>` -> `CBaseRenderTarget`) · **Implements:** `IMILRenderTarget` (primary, vptr +0x00), `IRenderTargetCreator` (+0x08), `IRenderTargetHWNDInternal` (sub-object at +0x570, vtable 0x7FF4E1781F0) · **Size:** 1528 bytes (0x5F8), allocated by `CHwDisplayRenderTarget::Create`; it is the base of `CHwHWNDRenderTarget` and `CHwFullScreenRenderTarget` (both 1528 bytes, see those docs) · **Source:** export/classes/CHwDisplayRenderTarget.c (32 functions)

## Purpose
The **per-display render target** of the desktop: one object per output that owns a DXGI swap chain on that output's device and presents the desktop's content for that display. The desktop (`CDesktopRenderTarget`) holds one of these per display and forwards every presentation and synchronisation call to it through the `IRenderTargetHWNDInternal` sub-object (+0x570). The class adds to the HW surface:
- the swap chain pointer (+0x580) and the DXGI desc copy (+0x588..+0x5CF),
- `Present`/`PresentInternal` (the device-level present with the dirty rectangle),
- invalidation of the display's rectangles (`InvalidateRect`, `ClearInvalidatedRects`, using the base `CBaseRenderTarget` invalid list),
- vblank waiting (`WaitForVBlank`) and frame advance (`AdvanceFrame`), both forwarded to the device,
- the per-display bitmap sharing (`GetBitmapSharedHandleInternal`) that gives a bitmap a DXGI shared handle for this device,
- video-memory release on display change (`ReleaseResourcesForDisplayChange`, `TryReleaseNonResidentVideoMemoryResources`, `DestroyReleasedVideoMemoryResources`).

`Create` (0x7FF4E0FC18C) selects `CHwFullScreenRenderTarget` (flag 0x10) or `CHwHWNDRenderTarget`, picks the device for the display's adapter LUID (`CD3DDeviceManager::GetD3DDeviceCreationParams`), derives the swap chain parameters from the display (`CDisplay::CalcSwapChainParameters`), checks the render-target format (`CD3DDeviceLevel1::CheckRenderTargetFormat`), and classifies the precision (`v16`: 2 for float formats, 1 for 8/10-bit, else error `0x88982F48`).

## Field layout (offsets from the object start; sub-object view in parentheses)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x000..+0x56F | `CHwSurfaceRenderTarget` | | see CHwSurfaceRenderTarget (device +0x560, surface +0x568) |
| +0x570 | vptr `IRenderTargetHWNDInternal` | | sub-object; all `(this-1392)` in this class's bodies is the object |
| +0x578 | `DWORD` | m_valid | sub-object +0x08. Set to 1 in the ctor; `Present` clears it on error. |
| +0x580 | `CSwapChainBase *` | m_pSwapChain | sub-object +0x10. Created by `CreateSwapChain`; `IsValid` tests it. Released by `ReleaseResourcesForDisplayChange`. |
| +0x588 | `DXGI_SWAP_CHAIN_DESC` (0x48 bytes) | m_desc | memcpy'd from the create argument in the ctor |
| +0x5D0 | `BYTE` | m_premultipliedAlpha | ctor argument 3 (`HasPremultipliedAlpha`) |
| +0x5D4 | `ColorSpace` (DWORD) | m_colorSpace | ctor argument 4 (`GetColorSpace`) |
| +0x5D8 | `DWORD` | (zero) | `m_flagsTop`? (`(guess)`) |
| +0x5DC | `DWORD` | m_lastError | sub-object +0x6C: DEVICE_LOST-class error from `Present` (`0x88980006`, `0x8898008D`) |
| +0x5E0 | `HWND` | m_hwnd | `Init` (argument 2) |
| +0x5E8 | `DWORD` | m_initFlags | `Init` (argument 4, MilRTInitialization flags) |
| +0x5F0 | `BYTE` | m_isPrimary/m_layerFlag | `CHwFullScreenRenderTarget` sets it; the display class clears it in the ctor |
| +0x5F8 | (end) | | 1528 bytes |

The ctor (`0x7FF4E0FC5AC`) calls `CHwSurfaceRenderTarget(device, format, displayId)`, installs the vtables (primary `CHwDisplayRenderTarget{IMILRenderTarget}` at 0x7FF4E17A0C0, creator `CHwTextureRenderTarget{IRenderTargetCreator}`, sub-object `CHwDisplayRenderTarget{IRenderTargetHWNDInternal}` at 0x7FF4E1781F0), copies the desc, and sets `m_valid = 1`, `m_premultipliedAlpha`, `m_colorSpace`, `m_driverFlags` (`+0x5D8 = 1`? see open question), and the media-control counter (`_InterlockedAdd(data+80, 1)`).

## Vtable
- Primary `CHwDisplayRenderTarget::vftable{for IMILRenderTarget}` at 0x7FF4E17A0C0: QI (`CHwTextureRenderTarget::QueryInterface`, 0x7FF4E0ED5E4), AddRef (0x7FF4E0EF5E8), Release (0x7FF4E0EF960), GetPixelFormat (0x7FF4E0B5C58, `*out = m_pixelFormat (+0x598)`), HasPremultipliedAlpha (0x7FF4E0BBFBC, byte +0x5D0), `SendGeometryModifiers` stub, GetColorSpace (0x7FF4E0BA9D0, +0x5D4), `CFlipChain::ProcessSection` stub, GetBounds (`CBaseRenderTarget`), Clear (0x7FF4E0C10D4), Begin3D (0x7FF4E0EBC9C), End3D (0x7FF4E0EBDE0), GetDeviceTransform, DrawBitmap (0x7FF4E17421C), DrawMesh3D (0x7FF4E0EA520), DrawPath (0x7FF4E0BC2E0), DrawInfinitePath (0x7FF4E174254), BlurShapes (0x7FF4E0CB210), DrawMesh2D (`CHwSurfaceRenderTarget`), DrawGlyphs (0x7FF4E0D65F8), DrawVideo (0x7FF4E17428C), ColorKey (`CHwSurfaceRenderTarget`), BeginLayer/EndLayer/EndAndIgnoreAllLayers (base surface), GetBits (`CHwSurfaceRenderTarget`), GetType (1024), GetRealizationCacheIndex (`CHwSurfaceRenderTarget`), GetNumQueuedPresents (`CHwSurfaceRenderTarget`), `SendGeometryModifiers` stub, GetDisplayId (`CHwSurfaceRenderTarget`), ReadTexture (`CHwTextureRenderTarget`), deleting destructor (0x7FF4E0FDD98), BeginLayerInternal/EndLayerInternal (`CHwSurfaceRenderTarget`), IsValid (0x7FF4E0BBFA8: `swapChain->IsValid()`, vtable +0x18 of the swap chain), `_purecall` (+0x120 is `Init` in the full-screen and HWND subclasses).
- `CHwDisplayRenderTarget::vftable{for IRenderTargetHWNDInternal}` at 0x7FF4E1781F0 (sub-object +0x570): +00 and +08 `_purecall`, +10 `Present(tagRECT const *, tagPOINT const *, bool)` (0x7FF4E0C2BF4), +18 `_purecall`, +20 `InvalidateRect(MilRect<int, CMILSurfaceRect> const *)` (0x7FF4E0C2F40), +28 `ClearInvalidatedRects()` (0x7FF4E0C3420), +30 `CheckPresentationState()` (0x7FF4E0B3C94), +38 `_purecall`, +40 `GetBitmapSharedHandleInternal(CBitmap *, UINT, DisplayId, MilRectU const &, bool, DXGI_FORMAT *, void **)` (0x7FF4E10F308), +48 `AdvanceFrame(UINT)` (0x7FF4E0C35FC), +50 `WaitForVBlank()` (0x7FF4E0C1A90), +58/+60 `CDesktopFullScreenRenderTarget::GetInvalidRegions` stubs, +68 `_purecall`, +70 `[thunk] ReadTexture` (adjustor 1392).
- Full-screen and HWND subclasses override the sub-object slots (see their docs).

## Methods

### Presentation
- **`Present(RECT const *dirty, POINT const *offset, bool vsync)`** (0x7FF4E0C2BF4, 80 lines; sub-object +0x10): under `Enter`: if `m_valid == 0` and `m_lastError >= 0` the function returns the last error (`DoStackCapture(hr, 372)` path). Otherwise: `ShouldPresent(offset, dirty, ...)` (the base decision; false returns S_OK, see CBaseRenderTarget); if there is no swap chain, `E_FAIL`-class `0x80070005` (line 393). The dirty rectangle is copied and the single-rectangle fast path is used when the object has exactly one invalid rectangle (`PresentInternal` with the rectangle and the RGNDATA). On a DEVICE_LOST-class error `m_lastError` gets the code and `m_valid = 0`. Finally `ClearInvalidatedRects()` (sub-object +0x28).
- **`PresentInternal(rect, rect, RGNDATA const *, UINT flags)`** (0x7FF4E0C2D00, 45 lines): calls `CD3DDeviceLevel1::Present(device, swapChain, dirtyRects, regionData, hwnd, syncInterval, flags, desc.Flags/sync)` with the HWND at +0x5E0 and the sync interval from +0x5D8 `(guess)`. When the object has exactly one dirty region (`+0x5D4 == 1`... see code) the rectangle path is used with count 1; otherwise the full surface is presented (`0LL` rects). Errors -> `DoStackCapture(hr, 569)` or 583.
- **`InvalidateRect(MilRect<int> const *)`** (0x7FF4E0C2F40): `CBaseRenderTarget::InvalidateRect` (adds to the invalid list).
- **`ClearInvalidatedRects()`** (0x7FF4E0C3420): `CBaseRenderTarget::ClearInvalidatedRects`.
- **`CheckPresentationState()`** (0x7FF4E0B3C94): under `Enter`, `CD3DDeviceLevel1::CheckDeviceState(device, swapChain)` (line 0x263 = 611 on error).
- **`AdvanceFrame(UINT frame)`** (0x7FF4E0C35FC): `CD3DDeviceLevel1::AdvanceFrame(device, frame)` under `Enter`.
- **`WaitForVBlank()`** (0x7FF4E0C1A90): under `Enter`, `CD3DDeviceLevel1::WaitForVBlank(device)` (the device waits on the adapter's vblank for the display's output). OpenDWM: the swap chain's own `WaitForVBlank` first; only its `S_FALSE` goes on to the device (a remote display's chain waits on rdsdwmdr's tick). `Present` also hands the chain the invalid rectangles (`SetDirtyRects`) before presenting (`docs/CDWMOffScreenSwapChain.md`).

### Bitmap sharing
- **`GetBitmapSharedHandleInternal(CBitmap *bitmap, UINT surfaceId, DisplayId, MilRectU const &rect, bool, DXGI_FORMAT *fmt, void **shared)`** (0x7FF4E10F308, 177 lines): gives a bitmap a DXGI shared handle that can be opened on this display's device. Under `Enter`: if the object has a swap chain (`m_valid`), `IsValid` is checked (error `0x88980006` at line 1459); `CHwBitmapCache::GetCache(device, bitmap)` finds or creates the device's cache entry for the bitmap (`CHwBitmapCache::CreateSharedColorSource`), `CHwBitmapCache::GetSharedHandle`, and `CD3DDeviceLevel1::GetSupportedTextureFormat(fmt)` gives a format the device can sample. The result is registered as a device-bitmap colour source with `CBitmapOfDeviceBitmaps::SetDeviceBitmapColorSource(surfaceId, displayId, handle, source)` (see CBitmapOfDeviceBitmaps). Errors use lines 1450, 1459 and the cache calls.
- **`KeepOnlyFullValidRealizations(CBitmap *)`** (0x7FF4E116524): under `Enter` and `CD3DUseContextGuard`, `CHwBitmapCache::KeepOnlyFullValidRealizations(cache)` drops partially valid realizations of the bitmap for this device.

### Video memory and display change
- **`ReleaseResourcesForDisplayChange()`** (0x7FF4E0FDCB0, 23 lines; sub-object +0x20 `ReleaseResourcesForDisplayChange` callers): releases the swap chain and the front-buffer surface (+0x580, +0x568), then `CD3DDeviceLevel1::DestroyReleasedVideoMemoryResources` (twice in the listing). The display target keeps its device; the next present recreates the chain.
- **`TryReleaseNonResidentVideoMemoryResources()`** (0x7FF4E1171B4): `CD3DDeviceLevel1::TryReleaseNonResidentVideoMemoryResources` (drop textures that are not in use).
- **`DestroyReleasedVideoMemoryResources()`** (0x7FF4E0F724C): `CD3DDeviceLevel1::DestroyReleasedVideoMemoryResources`.

### Drawing forwards
- `DrawPath`, `DrawInfinitePath`, `DrawMesh3D`, `DrawGlyphs`, `BlurShapes`, `DrawBitmap`: each calls the `CHwSurfaceRenderTarget` method on the same object (the wrapper only exists to present the display's vtable). `DrawVideo(CContextState *, IAVSurfaceRenderer *, IMILBitmapSource *, IMILEffectList *)` (0x7FF4E17428C) is the video path: it forwards to `CFlipChain::ProcessSection` (stub) in this build (the video is drawn by the flip chain, see CFlipChain).
- `Begin3D` / `End3D`: forward to `CHwSurfaceRenderTarget`.

### Creation
- **`Create(GUID const &, HWND, MilWindowLayerType, CDisplay const *, flags, CHwDisplayRenderTarget **out)`** (0x7FF4E0FC18C, 158 lines): see the Purpose section. Ordered steps: `CD3DDeviceManager::Get()`; `GetD3DDeviceCreationParams(manager, GUID, display->LUID (+0x2BC), &device)` (error line 59); `CDisplay::CalcSwapChainParameters(display, flags, hwnd, &desc, &vsync)`; `CheckRenderTargetFormat(device, desc.format)` (line 68); precision class (line 74, `0x88982F48`); allocation of 1528 bytes and construction (`CHwFullScreenRenderTarget` vtables for flag 0x10, else `CHwHWNDRenderTarget`); `Init` via vtable +0x120 (line 115 on failure); `AddRef` / `Release` around the object; `CD3DDeviceManager::Release`.
- **`Init(GUID const &, HWND, CDisplay const *, flags)`** (0x7FF4E0FC590, 9 lines): stores the HWND (+0x5E0) and flags (+0x5E8). Subclasses extend it.

## Constants
| Value | Meaning |
|---|---|
| 1528 (0x5F8) | object size |
| 0x88980006 / 0x8898008D | DEVICE_LOST-class; `m_lastError` |
| 0x88982F48 | unsupported desktop format (precision classification, line 74) |
| 0x80070005 | `E_ACCESSDENIED`-class when the swap chain is missing (line 393) |
| 0x087A0001 | `DXGI_STATUS_OCCLUDED` (propagated by `Present`) |
| 0x80004001 | E_NOTIMPL (ProcessSection stub used for DrawVideo) |
| 372, 393, 446, 569, 583, 611, 1450, 1459 | stack-capture lines |
| 1 | value of `+0x5D8`? (see open question 2) |

## Relationships
- Base: `CHwSurfaceRenderTarget`. Subclasses: `CHwHWNDRenderTarget` (windowed), `CHwFullScreenRenderTarget` (exclusive).
- Owned by: `CDesktopRenderTarget` (per display entry, entries at +0x28 of the desktop object; see that doc).
- Uses: `CD3DDeviceManager` (device per adapter LUID), `CD3DDeviceLevel1` (Present, CheckDeviceState, CreateSwapChain, WaitForVBlank, AdvanceFrame, memory release), `CSwapChainBase` (`IsValid`, `GetFrontBuffer`, present status), `CDisplay` (`CalcSwapChainParameters`, LUID), `CHwBitmapCache` (sharing), `CBitmapOfDeviceBitmaps`.
- Used by the window/desktop path in `CDesktopRenderTarget::Present`, `CDesktopRenderTarget::WaitForVBlank`, `GetBitmapSharedHandle`.

## Open questions
1. `Present` (0x7FF4E0C2BF4): the single-rectangle path condition (`+0x5D4`/`+0x5DC`-based) and the meaning of `*(this+2)`-based `m_valid` flag: confirm in the asm.
2. The field `+0x5D8` (set to 1 in the ctor, read by `PresentInternal` as the sync interval/flags source `(guess)`): name not confirmed.
3. `GetBitmapSharedHandleInternal`'s return codes and the `GetSupportedTextureFormat` fallback: read lines 673-850 in the listing (177 lines).
4. `Create` builds the object before `Init`; the `AddRef`/`Release` pair around `Init` leaves the reference count at 1 for the caller (verified against `CMILCOMBase`'s refcount start of 0). Desktop-side use of the second reference (`CDesktopRenderTarget::Init`) is an open question in CDesktopRenderTarget.

## OpenDWM: Desktop Duplication (`../../docs/win10-plan.md` §6, 2026-11-25)

Not in the original. `DesktopDuplication *m_pDuplication` at +0x5F0 (`src/platform/Duplication.h`): the duplication of a full-screen target's output, made by `CHwFullScreenRenderTarget::Init` on 10240 and nullptr otherwise (a window, Windows 7). Ours is 0x600 bytes; the subclasses' own fields move from +0x5F0 to +0x5F8.

`Present`, once `ShouldPresent` says the display presents and before `PresentInternal`, hands the duplication the back buffer and the invalid rectangles (`m_pInvalid`, the display's coordinates). The back buffer then holds the whole frame whatever the swap effect, since the display is about to show it. The duplication sends those rectangles to the kernel's Desktop Duplication while a client duplicates the output (the whole frame to a new client). The destructor and `ReleaseResourcesForDisplayChange` delete it with the swap chain: its chain is on the same device.
