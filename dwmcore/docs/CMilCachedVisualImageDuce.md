# CMilCachedVisualImageDuce

**Base:** `CMilSlaveResource` (+ `CDeviceDependentResource` members at +0x28, the offscreen render target) · **Implements:** `IMILBitmapSource` (via `GetBitmapSource`) · **Size:** 0xB8 bytes (184) (factory type 0x25, `AllocClear(184)`, `CResourceFactory.md`; ctor 0x7FF4E0E6B2C, dtor 0x7FF4E0E65E8)
**Source:** export/classes/CMilCachedVisualImageDuce.c (20 functions). Command: opcode 131 (`MILCMD_CACHEDVISUALIMAGE`, 84 bytes) and opcode 103 (`MILCMD_CACHEDVISUALIMAGE_FREEZE`, 8 bytes). udwm: `CLivePreview` (live preview thumbnails), `CSecondaryWindowRepresentation`.

## Purpose
A cached image of a visual subtree. udwm asks dwmcore to render a visual (`hVisual`) into an offscreen surface, restricted to a viewbox (a part of the visual, in its own coordinates) and a render size. After **freeze** (opcode 103), the surface is kept and used as a bitmap source (`IMILBitmapSource`) by brushes and drawing instructions (`CMilImageBrushDuce` with `hImageSource` of type 37 category, `CDrawingContext::DrawImage`). Without freeze the image is re-rendered when its content changes. The thumbnail effect (live preview, Alt-Tab, secondary window representations) is built this way.

## Command layouts
Opcode 131 (`MILCMD_CACHEDVISUALIMAGE`, 84 bytes; udwm `milcore.h`):

| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (131) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `MilPointAndSizeD` (32 B) | ViewBox (`0,0,1,1` relative when no rect resource) |
| +0x28 | `MilSizeD` (16 B) | RenderSize (0 → taken from hRenderSizeAnimations) |
| +0x38 | `HMIL_RESOURCE` | hViewBoxAnimations (rect value, type 31) |
| +0x3C | `HMIL_RESOURCE` | hRenderSizeAnimations (size value, type 32) |
| +0x40 | `HMIL_RESOURCE` | hVisual (root visual, type 18) |
| +0x44 | `UINT` | ViewBoxUnits (1 = relative to the visual's bounds) |
| +0x48 | `UINT` | format (`DXGI_FORMAT` of the image; `GetPixelFormat`) |
| +0x4C | `BOOL` | fPremultiplied (`HasPremultipliedAlpha`) |
| +0x50 | `UINT` | colorSpace (`ColorSpace`; `GetColorSpace`) |

Opcode 103 (`MILCMD_CACHEDVISUALIMAGE_FREEZE`, 8 bytes): `Type`, `Handle`. Only sets the freeze flag.

OpenDWM's `0x4F4F` (`MILCMD_CACHEDVISUALIMAGE_SNAPSHOT`, 8 bytes, PORT10): `Type`, `Handle`. Renders the image now and
keeps it (`ProcessSnapshot`).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x28 | `CSlaveHWndRenderTarget*` (device-dependent) | m_pOffscreen | the offscreen render target (`CDeviceDependentResource`, created on demand) |
| +0x40 | `MilPointAndSizeD` (32 B) | m_viewBox | from `cmd+8` |
| +0x60 | `CMilSlaveResource*` | m_pViewBoxAnim | rect value (type 31), registered |
| +0x68 | `MilSizeD` (16 B) | m_renderSize | from `cmd+0x28` |
| +0x78 | `CMilSlaveResource*` | m_pRenderSizeAnim | size value (type 32), registered |
| +0x80 | `CMilVisual*` | m_pRootVisual | root visual (type 18), registered; `SetRootVisual` |
| +0x88 | `DWORD` | m_viewBoxUnits | `cmd+0x44` |
| +0x8C | `DXGI_FORMAT` | m_format | `cmd+0x48` |
| +0x90 | `BOOL` | m_fPremultiplied | `cmd+0x4C` |
| +0x94 | `ColorSpace` | m_colorSpace | `cmd+0x50` |
| +0x98 | `MilRectF` (cached bounds) | m_cachedBounds | (`this[19]`), last computed bounds; compared with `IsEquivalentTo` to detect changes |
| +0xA0 | `BYTE` | m_frozen | set to 1 by `ProcessFreeze` (opcode 103) |
| +0xA1 | `BYTE` | m_contentDirty | set when the bounds or the render size change; cleared after a render |
| +0xA3 | `bool` | m_fSnapshot | OpenDWM (PORT10): set by `ProcessSnapshot`; the image is drawn as rendered |
| +0xB4 | `MilStretch` | m_stretch | OpenDWM: a visual surface's; else `Uniform`, Windows 7's |
| +0xB8 | `bool` | m_fContentsOnly | OpenDWM: a visual surface's: the visual is drawn by `CDrawingContext::DrawVisualContents`, as the root of its own tree, without its offset, transforms and opacity |
| +0xC0 | | (end) | sizeof 0xC0 in ours, 0xB8 in the original |

## Vtable
Slot 6 `IsOfType` (0x7FF4E0E5F70; `t == 37 || t == 36`), slot 7 `UnRegisterNotifiers` (0x7FF4E0E5F90), slot 8 `OnChanged` (0x7FF4E0E5FE0; marks content dirty), `HasContent()` (0x7FF4E0E9390), `GetBitmapSource(IMILBitmapSource **)` (0x7FF4E0E93C0), `GetBounds(CContentBounder *, MilRectF *, bool *)` (0x7FF4E0E9900), `PreComputeHelper(CPreComputeContext *, CMilVisual *)` (0x7FF4E0EC820), `ScreenReadback()` (0x7FF4E15164C), `SetClearColor(D3DCOLORVALUE &)` (0x7FF4E151690), `SetWindowTargetDimensions(float, float)` (0x7FF4E1516B0), `SetRootVisual(CMilVisual *)` (0x7FF4E1516FC), `ProcessFreeze(handles, cmd)` (0x7FF4E151760), `GetColorSpace()`, `HasPremultipliedAlpha()`, `GetPixelFormat(DXGI_FORMAT *)` (0x7FF4E151780/78C/798), `ReleaseDeviceResources()` (0x7FF4E0E6660).

## Methods
### 0x7FF4E0E6C10 `ProcessUpdate(handles, cmd)` (opcode 131)
1. `UnRegisterNotifiers()` (vtable +0x38).
2. `m_viewBox = cmd+8` (32 bytes).
3. `hViewBoxAnim = cmd+0x38` → `GetResource(handles, h, 31)` (missing → `0x88980403`, error exit). Else NULL.
4. `hRenderSizeAnim = cmd+0x3C` → `GetResource(handles, h, 32)` (missing → error exit). Else NULL.
5. `m_renderSize = cmd+0x28` (16 bytes).
6. `hVisual = cmd+0x40` → `GetResource(handles, h, 18)` (root visual; missing → error exit).
7. `m_viewBoxUnits = cmd+0x44`, then the format, premultiplied flag and colour space (`cmd+0x48..+0x50`).
8. `RegisterNotifiers(handles)`; failure → error exit. (`NotifyOnChanged` is not called here; the first render is pulled by the consumer.)

### 0x7FF4E0E6D40 `RegisterNotifiers(handles)`: `RegisterNotifier` on the viewbox animation, render-size animation and root visual.
### 0x7FF4E0E5F90 `UnRegisterNotifiers()`: `UnRegisterNotifierInternal` on the three sources; NULL.
### 0x7FF4E151760 `ProcessFreeze(handles, cmd)` (opcode 103): `m_frozen = 1`; return 0.
### `ProcessSnapshot(handles, cmd)` (OpenDWM `0x4F4F`, PORT10; 10240 0x180075024 `CCachedVisualImage::Snapshot`, command 0x9A)
Sets `m_frozen`, `m_fSnapshot` and the dirty flag, and calls `GetBitmapSource` at once, so the image holds what its visual
draws as the batch is processed. From then on `GetBitmapSource` returns the rendered image as it is while it exists and is
clean: no bounds or reuse check renders it again (a device loss, which releases it, does). A failure (no render target,
as in the host tests) is traced and returns `S_OK`: the image is then only frozen and renders at its first draw. The first 20 results go to dwmcore's log (`snapshot:
rendered` or `not rendered`, with the result). udwm
sends it for the image of a transition's snapshot, whose application may empty its tree at once (udwm
`CTransitionScheduler.md`, "Snapshots"); its batch is processed in the kernel's order, before the application's later
batches (`CCrossThreadComposition.md`, "The kernel's order"). 10240 renders its snapshot with the display's device and unregisters the
notifiers; here the frozen image ignores their notifications (`OnChanged`).
### 0x7FF4E1516FC `SetRootVisual(CMilVisual *v)`: unregisters the old root (+0x80), stores `v`, `RegisterNotifier(this, v)` (failure → `DoStackCapture(hr, 0x291)`).
### 0x7FF4E0E93C0 `GetBitmapSource(IMILBitmapSource **out)`
Returns the bitmap of the rendered image: `*out = NULL`; if `viewBox`'s height/width is empty, no bitmap. Otherwise obtains the device-dependent offscreen target (`CDeviceDependentResource::GetRenderInterface`, failure → line 0x14E), computes the viewbox in the visual's space, and renders the root visual into the target (`virtual +0x60` path). When `m_frozen` the rendered surface is kept; otherwise the surface is re-rendered when `m_contentDirty` is set. Returns the `IMILBitmapSource` of the target. The `0x88982F0C` (no textures) result is tolerated (returns no bitmap). Body only partly traced.
### 0x7FF4E0E9390 `HasContent()`: true when a root visual exists and the render size is non-empty.
### 0x7FF4E0E9900 `GetBounds(CContentBounder *, MilRectF *out, bool *flag)`: bounds of the image in the parent's space (the viewbox mapped by the render size), updating `m_cachedBounds` and `m_contentDirty` when they differ.
### 0x7FF4E0EC820 `PreComputeHelper(CPreComputeContext *, CMilVisual *)`: pre-compute pass for the root visual (computes the render size from the visual's bounds when `ViewBoxUnits == 1`).
### 0x7FF4E0E5FE0 `OnChanged(flags)`: sets `m_contentDirty = 1` (and returns 0, the dependents do not need the notification).
### 0x7FF4E0E6660 `ReleaseDeviceResources()`: releases the offscreen target (`m_pOffscreen`).
### 0x7FF4E0E65E8 `~CMilCachedVisualImageDuce()`: `ReleaseDeviceResources()`, `UnRegisterNotifiers()`, `~CMilSlaveResource()`.
### Small accessors: `ScreenReadback` (0x7FF4E15164C, copies the target to the screen for readback), `SetClearColor` (0x7FF4E151690), `SetWindowTargetDimensions` (0x7FF4E1516B0), `GetColorSpace` (0x7FF4E151780), `HasPremultipliedAlpha` (0x7FF4E15178C, true), `GetPixelFormat` (0x7FF4E151798, `DXGI_FORMAT_B8G8R8A8_UNORM`-like, not verified).

## Constants
- Opcode 131: 84 bytes; opcode 103: 8 bytes. Dispatcher size check for 131: 84 (`v258 != 84`).
- Types: 18 (root visual), 31 (rect), 32 (size), 37 (cached visual image, category 36/37 for image sources).
- Errors: `0x88980403` (missing animation or root visual), `0x88982F0C` (no textures; tolerated), `DoStackCapture` lines 0x14E, 0x291.

## Relationships
- Base: `CMilSlaveResource`. Image source: `CMilImageSource` (`IMILBitmapSource`).
- Uses: `CSlaveHWndRenderTarget` (offscreen), `CDeviceDependentResource`, `CMilVisual::RenderContent` through the render path, `CContentBounder`, `CPreComputeContext`.
- Users: `CMilImageBrushDuce` (`hImageSource`), `CDrawingContext::DrawImage`, udwm `CLivePreview`, `CSecondaryWindowRepresentation`.

## Open questions
1. The exact render path inside `GetBitmapSource` (the render call and the viewbox transform) is only summarised; read the asm of 0x7FF4E0E93C0 before implementing.
2. `GetPixelFormat` and `GetColorSpace` values (`DXGI_FORMAT`, colour space) were not verified.
3. RESOLVED (layer 5): `cmd+0x48..+0x50` are the image's format, premultiplied flag and colour space, which the
   `IDWMPixelFormat` view (+0x20) returns.
