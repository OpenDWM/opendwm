# CMilGdiSpriteBitmap

**Base:** `CMilSlaveBitmap` (slave bitmap base) · **Implements:** `CMilSlaveResource` (primary), `IDWMPixelFormat` (sub-object at +0x20 of the vtable chain), `CDeviceDependentResource` (release hook `ReleaseDeviceResources` at vtable +0), `IMilRedirectedGDISurface` consumer · **Size:** 0x..(not recovered; the device-bitmap pointer is at +0xB0, the window-node link at +0xA8; the destructor is at 0x7FF4E0F09E0)
**Source:** export/classes/CMilGdiSpriteBitmap.c (31 functions). Summary depth: the redirection protocol and the sharing path are described; per-branch detail of `UpdateSurface` (169 lines), `EnsureTextures` (142 lines) and `ProcessPresentHistoryToken` (186 lines) is listed as open questions.

## Purpose
A **GDI sprite**: the content of a redirected top-level window that dwmredir draws with GDI into a shared GDI section (the window's "redirection bitmap"). The sprite is a slave bitmap in the composition. It takes the redirected GDI surface (an `IMilRedirectedGDISurface` supplied through the logical surface handle map of the window node) and makes it available to D3D devices: it creates a `CBitmapOfDeviceBitmaps` for the surface size and opens a DXGI shared handle to the GDI surface on each device that draws the window (`EnsureTextures`, one texture per display/adapter), and it tracks which rectangles of the GDI surface changed since the last composition (dirty region accumulation, `UpdateDirtyAccum`, `NotifyDirty`). When the window is composed the sprite is drawn as an ordinary bitmap source (`GetBitmapSource`, `Draw`) from the device copy on the target's device.

Lifetime: created when udwm/dwmredir creates the sprite (`MILCMD_GDISPRITEBITMAP`, opcode 101 range, see docs/dwmcore.md), owned by a `CWindowNode` (`AddWindowNode`), destroyed with it. Composition thread.

## Field layout (selected; offsets from the object start)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x2F | `CMilSlaveBitmap` base | | see its doc |
| +0x28 | `DWORD` | m_width | `CreateDeviceBitmap` sets (`this[10]`) |
| +0x2C | `DWORD` | m_height | `this[11]` |
| +0x38 | `DWORD` | m_format | DXGI_FORMAT (`this[14]`) |
| +0x3C | `BYTE` | m_hasAlpha | from the ctor / `HasAlphaChannel` |
| +0x40 | `DWORD` | m_formatClass | `this[16]` (as in CFlipChain: 2 float, 1 8/10-bit) |
| +0x48 | `QWORD` | m_surfaceHandle | the logical surface handle from `MILCMD_GDISPRITEBITMAP` (`cmd+16`); key into `CLogicalSurfaceHandleMap` |
| +0x58 | `QWORD` | m_pOwner / m_pWindowNode (`this[11]` in `CreateDeviceBitmap`) | pointer used as the device copy's owner `(guess)` |
| +0x60 | `CLogicalSurfaceHandleMap` / owner link | | the window node's surface manager is `this[21]` (+0xA8) with its handle map at `+56` and `+184` |
| +0xA8 | `CWindowNode *` | m_pWindowNode | `this[21]`; its `+184` is the surface manager (`CSurfaceManager`), its `+56` the logical surface map |
| +0xB0 | `CBitmapOfDeviceBitmaps *` | m_pDeviceBitmaps | created by `CreateDeviceBitmap` (`CBitmapOfDeviceBitmaps::Create(w, h, format, alpha, class, this+176)`) `(176 = 0xB0)` |
| +0xB8 | `QWORD` | m_pDeviceTextures | `this[22]` (the texture list or device-bitmap pointer used by `CreateDeviceBitmap` for `this+16`) `(guess)` |
| +0x298 | `object *` | m_pSurfaceHelper | `this[83]`: the redirected-surface helper; `ProcessUpdate` calls its vtable +32 with `(5, 0)` `(guess: register for dirty notifications)` |
| +0x1C4 | `BYTE` | m_flags | bit 0x01: a present-history token was seen (`ProcessPresentHistoryToken`); bit 0x08: no DX shared entry (skip `CreateDxSharedEntry`); bit 0x40: no section mapped (set when `cmd+8 == 0`, `ProcessUpdate`) |
| +0x2A0.. | `RECT` list | m_dirtyAccum | accumulated dirty rectangles (`UpdateDirtyAccum` uses `GetRgnBox`/`SetRectRgn`) `(guess offset)` |

## Vtable
Primary `CMilGdiSpriteBitmap::vftable{for CMilSlaveResource}` at 0x7FF4E1777F0: QI, AddRef, Release (folded), deleting dtor (0x7FF4E0F09A0), `CMilImageSource::HrFindInterface` (+0x20), `SendGeometryModifiers` stub (+0x28), `IsOfType` (+0x30, 0x7FF4E0B55D0: types 0x24/0x36/0x37? see the function), `UpdatePresentProperties` stub, `OnChanged` (CMilSlaveResource), `HasContent` (0x7FF4E0EF500), `IsAlphaScalable` (0x7FF4E0BA48C, returns true for the sprite's path), `Draw(CDrawingContext *, MilBitmapWrapMode)` (0x7FF4E14F198, CMilSlaveBitmap::Draw), `GetBounds` (0x7FF4E0BAF7C), `GetResolution` (CMilSlaveBitmap), `GetBitmapSource(IMILBitmapSource **)` (0x7FF4E0BAE84), `ShouldComputeClipPlanes` (false), `ProcessSection` (CMilSlaveBitmap::ProcessSection), `ProcessUpdate(CMilSlaveHandleTable *, MILCMD_GDISPRITEBITMAP const *)` (0x7FF4E0E2B2C), `ProcessUpdateMargins(..., MILCMD_GDISPRITEBITMAP_UPDATEMARGINS const *)` (0x7FF4E0E1E8C), `ProcessUpdateSurface(..., MILCMD_GDISPRITEBITMAP_UPDATESURFACE const *)` (0x7FF4E0E2C58), `ProcessUnmapSection(..., MILCMD_GDISPRITEBITMAP_UNMAPSECTION const *)` (0x7FF4E116780), `ProcessNotifyDirty(..., MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY const *)` (0x7FF4E11C1BC).

Secondary: `CMilGdiSpriteBitmap::vftable{for IDWMPixelFormat}` at 0x7FF4E17A810 (sub-object, thunk adjustor 32): `GetPixelFormat` (CMilSlaveBitmap), `HasPremultipliedAlpha` (CMilSlaveBitmap), `GetFigureCount` (`CShape::GetFigureCount` folded), `ProcessSection` (E_NOTIMPL stub). Another at 0x7FF4E17E858: `ReleaseDeviceResources` (0x7FF4E0DC740) and a vector deleting destructor thunk (adjustor 96). The `CDeviceDependentResource` hook is `ReleaseDeviceResources`.

## Command handlers (MILCMD_GDISPRITEBITMAP family)
| Command | Handler | Summary |
|---|---|---|
| `MILCMD_GDISPRITEBITMAP` | `ProcessUpdate` (0x7FF4E0E2B2C, 95 lines) | `m_flags.0x40 = (cmd+8 == 0)`; stores the surface handle `cmd+16` in +0x48; looks up the logical surface entry in the window node's surface manager (`GetLogicalSurface`-like, vtable +56 at `this+664` as output) and creates a logical surface entry (`CLogicalSurfaceHandleMap::CreateLogicalSurfaceEntry`); registers the sprite with the surface helper (vtable +32, arguments 5, 0). Errors reported with `MilInstrumentationCheckHR(4, ..., 117 / 119 / 123)` and translated with `TranslateDXGIorD3DErrorInContext(hr, 14, &x)`. |
| `MILCMD_GDISPRITEBITMAP_UPDATEMARGINS` | `ProcessUpdateMargins` (0x7FF4E0E1E8C) | updates the margins and calls `RecreateBitmap` when the size changed. |
| `MILCMD_GDISPRITEBITMAP_UPDATESURFACE` | `ProcessUpdateSurface` (0x7FF4E0E2C58) -> `UpdateSurface(DXGI_FORMAT)` (0x7FF4E0E24CC, 169 lines) | (re)binds the GDI section: `CLogicalSurfaceHandleMap::RemoveDxSharedEntry`, `CreateDeviceBitmap`, `HandleSectionChange` when the section changed. |
| `MILCMD_GDISPRITEBITMAP_UNMAPSECTION` | `ProcessUnmapSection` (0x7FF4E116780) | `CMilSlaveBitmap::UnmapSection`, then `CSlaveHWndRenderTarget::KeepOnlyFullValidRealizations` on the desktop target (`CComposition::GetDesktopTargetNoAddRef`). |
| `MILCMD_GDISPRITEBITMAP_NOTIFYDIRTY` | `ProcessNotifyDirty` (0x7FF4E11C1BC) -> `NotifyDirty(CMilSlaveHandleTable *, ULONG, ULONGLONG)` (0x7FF4E0B4F50, 247 lines) | records the dirty rectangle (`AddDirtyRect`, `HrgnToRgnData`), marks the sprite dirty (`Dirty`) and tells the window node (`CWindowNode::NotifyDirtySurface` / `NotifyDirtyClip`). |

Other entry points used by the composition (not commands): `CreateDeviceBitmap(IMilRedirectedGDISurface *, width, height)` (0x7FF4E14B8A8), `EnsureTextures(surface, DXGIFunctionContext)` (0x7FF4E14B9A8), `RecreateTextures` (0x7FF4E14BC30), `RecreateBitmap` (0x7FF4E0E2C68), `HandleSectionChange` (0x7FF4E0E26A0), `ProcessPresentHistoryToken(D3DKMT_PRESENTHISTORYTOKEN *)` (0x7FF4E14BC6C), `Dirty` (0x7FF4E14BF98), `ForceDirty(DXGIFunctionContext)` (0x7FF4E14C1F0), `EnsureColorKeyIntermediate` (0x7FF4E14C234), `EnsureFullSurfaceColorKey` (0x7FF4E14C38C), `UpdateDirtyAccum(RECT *, UINT, bool *)` (0x7FF4E14C424), `HasValidDeviceBitmapObject(IMilRedirectedGDISurface **)` (0x7FF4E14C7A0), `ExternallyDeviceResourceReleased` (0x7FF4E14C960), `ClipWithDeviceBitmapAccumRgn(HRGN)` (0x7FF4E0F6198), `AddWindowNode(CWindowNode *)` (0x7FF4E0E2090), `RegisterForSignaling` (0x7FF4E0E1110), `DiagnosticsReportSpriteCreation(ULONGLONG)` (0x7FF4E0E27E0).

## The sharing path (GDI surface -> D3D)
1. dwmredir draws the window with GDI into a shared GDI section and sends `MILCMD_GDISPRITEBITMAP` with the surface handle. dwmcore maps the handle to an `IMilRedirectedGDISurface` through the window node's surface manager and records it in the `CLogicalSurfaceHandleMap` (`CreateLogicalSurfaceEntry`).
2. `CreateDeviceBitmap` sizes the device copies: `CBitmapOfDeviceBitmaps::Create(width, height, format, alpha, colour class)` (system-memory bitmap + an array of `DeviceBitmapInfo`), then `EnsureTextures` opens the surface on each device that needs it: `CDeviceDependentResource::GetRenderInterface`, `CDisplaySet::GetDisplayIndexFromAdapterLUID` (the display's adapter), creating an `IDXGIResource`/shared texture from the section handle. `CLogicalSurfaceHandleMap::CreateDxSharedEntry` records the DXGI shared handle (skipped when flag 0x08 is set).
3. Each `GDISPRITE` notification with dirty rectangles (`NotifyDirty`, `ProcessPresentHistoryToken`) calls `CBitmapOfDeviceBitmaps::AddUpdateRect(handle, rect)`: the device copy for the writer becomes valid for the rectangle, the other copies are invalidated there (see CBitmapOfDeviceBitmaps). The present history token (`_D3DKMT_PRESENTHISTORYTOKEN`) tells dwmcore which GDI present produced the dirty region; `UpdateDirtyAccum` accumulates it in an HRGN for the next composition.
4. `GetBitmapSource` (0x7FF4E0BAE84, 153 lines) returns the sprite as an `IMILBitmapSource` for drawing: it picks the single device copy that contains the area (`GetSingleContributorToRealizationAreaNoRef`); `EnsureColorKeyIntermediate` and `EnsureFullSurfaceColorKey` create the colour-keyed intermediate when the sprite is composed with a colour key (layered windows).
5. `Draw` (inherited `CMilSlaveBitmap::Draw`) draws through the draw context.
6. `ReleaseDeviceResources` (0x7FF4E0DC740) releases the device copies when a device is lost; `RecreateTextures` re-opens them.

## Constants
| Value | Meaning |
|---|---|
| 0x40 (in +0x1C4) | no section mapped (`ProcessUpdate` with `cmd+8 == 0`) |
| 0x08 (in +0x1C4) | skip `CreateDxSharedEntry` |
| 0x01 (in +0x1C4) | present-history token seen |
| 14 | `TranslateDXGIorD3DErrorInContext` context id (in `ProcessUpdate`) |
| 117, 119, 123 | `ProcessUpdate` stack-capture lines |
| 786, 795 | `CreateDeviceBitmap` stack-capture lines |
| `EVTDESC_PROCESS_GDISPRITE_LOGICALSURFACE_ASSOCIATION` | ETW event at surface association |
| DXGIFunctionContext::Enum values 5, 11 | contexts used by `UpdateSurface` (5) and `CreateDeviceBitmap`/`EnsureTextures` (11) |

## Relationships
- Base: `CMilSlaveBitmap`. Owned by `CWindowNode` (`AddWindowNode`); its device copies are `CBitmapOfDeviceBitmaps` (see that doc).
- Uses: `CLogicalSurfaceHandleMap` (CreateLogicalSurfaceEntry, CreateDxSharedEntry, RemoveDxSharedEntry, RemoveLogicalSurfaceEntry), `CSurfaceManager` (AddDx), `CDisplaySet`, `CDeviceDependentResource`, `CComposition::GetDesktopTargetNoAddRef`, `CSlaveHWndRenderTarget::KeepOnlyFullValidRealizations`, `CMilVisual::GetParent`.
- Used by: the window node draw path (`CWindowNode::...`), udwm/dwmredir through MILCMD_GDISPRITEBITMAP* (see docs/dwmcore.md, redirected-window section).

## Open questions
1. Field offsets for the dirty accumulator and the surface helper object (+0x298 / +0x2A0) are `(guess)`; read `UpdateDirtyAccum` (0x7FF4E14C424, 181 lines) and `EnsureTextures` (0x7FF4E14B9A8, 142 lines) for the exact layout.
2. `ProcessPresentHistoryToken` (186 lines) is not analysed here: the mapping of the D3DKMT token to the dirty region and the `CSurfaceManager::AddDx` call need a full read.
3. `DXGIFunctionContext::Enum` values and the meaning of `(5, 0)` in `ProcessUpdate`: check the `DXGIFunctionContext` enum (other group).
4. `IsAlphaScalable` (0x7FF4E0BA48C) returns the constant used by the composition for scalable alpha; confirm.

## Re-implementation (layer 10)

`src/CMilGdiSpriteBitmap.{h,cpp}`: 0x2A8 bytes, complete. `0x7FF4E0E2784` (no symbol) is `LockSectionPages`.

- In format type 1 the stride is `data.width * 4`, not `data.stride`. Using `data.stride` overruns the section in `UpdateSubresource`.
- `ProcessUpdate` calls the surface manager with no null check, as the original does. Host tests therefore skip the opcodes from `MilCmdGdiSpriteBitmap` to `MilCmdDxFlipModelSurface`.
- `GetBitmapSource` keeps the colour-key intermediate. Layered colour-key windows matched the original on the VM.
