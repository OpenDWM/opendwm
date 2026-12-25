# CDesktopRenderTarget

**Base:** `CMetaRenderTarget` (sub-object at +0x10; the object itself carries the `CMILCOMBase` sub-object at +0) · **Implements:** `IMILRenderTarget` (sub-object +0x10), `IMILRenderTargetHWND` (sub-object +0x40), `IRenderTargetCreator`, `IRenderTargetCreator`-style `CreateRenderTargetBitmap` · **Size:** not allocated directly (the subclasses allocate: `CDesktopFullScreenRenderTarget` 136 bytes, `CDesktopHWNDRenderTarget` 160 bytes; the base part is the `CMetaRenderTarget` layout plus the fields below)
**Source:** export/classes/CDesktopRenderTarget.c (21 functions)

## Purpose
The **desktop render target**: the top-level target that composes the whole desktop. It is a *meta* target (see `CMetaRenderTarget`) whose content is the set of **per-display `CHwDisplayRenderTarget`s**, one per output that is attached to the desktop. The desktop target fans every operation out to the displays: `Present` (with each display's rectangle clipped to the desktop bounds), `WaitForVBlank`, `AdvanceFrame`, `GetPresentStatistics`, `GetLastPresentCount`, invalidation, and `GetBitmapSharedHandle` (the shared handle for a bitmap on the display that a window is on). This is how multi-monitor works in dwmcore: the desktop RT is one IMILRenderTarget to udwm, and internally it owns one swap-chain-backed RT per monitor.

Two subclasses fix the presentation mode:
- `CDesktopHWNDRenderTarget` (160 bytes): windowed desktop: the displays are presented into a window (`SetPosition` moves it), see that doc.
- `CDesktopFullScreenRenderTarget` (136 bytes): exclusive full screen; tracks occlusion per display, see that doc.

`CDesktopRenderTarget::Create(GUID, HWND, CDisplaySet *, MilWindowLayerType, flags, IMILRenderTargetHWND **out)` (0x7FF4E0FBC1C) picks the subclass: `flags & 0x10` (full screen) -> `CDesktopFullScreenRenderTarget`, else `CDesktopHWNDRenderTarget`; then `Init(guid, hwnd, layer, flags)` (0x7FF4E0FBFEC) creates the display targets. It is created by udwm through `MILCMD` 66 ("create HWND render target") and by `CComposition` on display changes (`CRenderTargetManager::ReleaseTargetsForDisplayChange` / `NotifyInvalidDisplaySet`).

## Field layout (desktop object; offsets from the start of the object)
Sub-objects: CMetaRenderTarget at +0x10, IMILRenderTargetHWND at +0x40 (`this` for the methods below is the +0x40 sub-object, so their `this-32` is object +0x20). The pseudocode's `this-8` (DWORD index) = object +0x20 = display count; `this-3` (QWORD index) = object +0x28 = display array.

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `CMILCOMBase` sub-object (vptr) | | `CDesktopRenderTarget{for CMILCOMBase}` (0x7FF4E177F28) etc. `HrFindInterface` at +0x20 |
| +0x10 | `CMetaRenderTarget` (IMILRenderTarget sub-object) | | base; see CMetaRenderTarget |
| +0x20 | `DWORD` | m_displayCount | number of entries in the display array (`Init` loop bound, `*(a1+32)`) |
| +0x24 | `DWORD` | m_state | 4 = "display lost / recreate" state set by `Present` on DEVICE_LOST-class errors; `0x80000003` after a fatal error (HWND subclass) |
| +0x28 | `DisplayEntry *` | m_displays | array of 104-byte entries (see below) |
| +0x40 | `IMILRenderTargetHWND` sub-object (vptr) | | adjustor-64 thunks (table below) |
| +0x50 .. | `RECT`-like | m_bounds | desktop bounds (union of displays) read by `Present` as `(this+16)` of the +0x40 sub-object `(guess offset +0x50)` |
| +0x60 | `DWORD` | m_flags | `MilRTInitialization` flags (`Init` writes the flags word at `this+0x60`); bit 3 (0x8) selects the dirty-rect present path in `Present` |
| +0x68 | `CMetaRenderTarget`-level data | | |

Display entry (104 = 0x68 bytes, array at +0x28, index i at `+0x28 + 104*i`) as observed in `Init`, `Present`, `WaitForVBlank`, `GetPresentStatistics`, `FullScreen::CheckPresentationStateInternal`:
| Offset | Type | Notes |
|---|---|---|
| +0x00 | `CHwDisplayRenderTarget *` | the per-display target (AddRef'd by `Init`; the IUnknown of the object at +0) |
| +0x08 | `BYTE` | active flag: 1 when the display is part of the desktop (only active entries are presented, waited for, queried) |
| +0x09 | `BYTE` | occluded/was-occluded flag (set by `CDesktopFullScreenRenderTarget::CheckPresentationStateInternal`) |
| +0x0C, +0x10 | `int` | display offset (x, y) subtracted from the desktop rectangle in `Present` (`OffsetRect` by `-x`, `-y`) |
| +0x24 | `RECT` (16 bytes, unaligned) | the display rectangle used by `Present`, `FullScreen::InvalidateOccludedRTs` and the occlusion invalidation `(guess name: m_rect)` |
| +0x38 | `IRenderTargetHWNDInternal *` | the display's interface: `child + 0x570` (set by `Init`) |
| +0x40 | `CHwDisplayRenderTarget *` | output of `CHwDisplayRenderTarget::Create` (transient, moved to +0x00) |
| +0x48 | `RECT` | clip rectangle copied by `Init`: the display rect, or `sc_rcInfinite` for the single-display, flagged case (see Init) |

## Vtables
- `CDesktopRenderTarget{for IMILRenderTarget}` at 0x7FF4E178640 (sub-object +0x10, thunks `adjustor{16}`): QI (`CSourceBitmap::QueryInterface` adjust 16, 0x7FF4E0BB370), AddRef (`CSourceBitmap::AddRef`), Release (`CDesktopRenderTarget::Release`), GetPixelFormat (CMetaBitmapRenderTarget), HasPremultipliedAlpha (`CDesktopRenderTarget::HasPremultipliedAlpha`, 0x7FF4E160064), SendGeometryModifiers slot (stub), GetColorSpace (CMetaBitmapRenderTarget), `CFlipChain::ProcessSection` stub (+0x38), GetBounds (`CDesktopRenderTarget::GetBounds`, 0x7FF4E0B67BC), Clear (CMetaBitmapRenderTarget), Begin3D (`CDesktopRenderTarget::Begin3D`, 0x7FF4E0EADB8), End3D (CMetaBitmapRenderTarget), GetDeviceTransform (CMetaRenderTarget), DrawBitmap ... (CMetaRenderTarget entries), ColorKey, BeginLayer, EndLayer, EndAndIgnoreAllLayers, GetBits, GetType (1024), GetRealizationCacheIndex, `GetNumQueuedPresents` (`CDesktopRenderTarget::GetNumQueuedPresents`, 0x7FF4E16017C), +0xE8 `TMemBlock` junk, +0xF0 GetDisplayId (CDummyRenderTarget stub), ReadTexture (CMetaRenderTarget), deleting dtor (adjust 16, 0x7FF4E160BB4), `CFlipChain::ProcessSection` (+0x108 stub).
- `CDesktopRenderTarget{for IMILRenderTargetHWND}` at 0x7FF4E178270 (sub-object +0x40, thunks `adjustor{64}`; variants for FS 0x7FF4E178360 and HWND 0x7FF4E178450):

| Slot | Method | Note |
|---|---|---|
| +00 | QI (thunk, adjust 64, 0x7FF4E0B58D4) | |
| +08 / +10 | AddRef / Release (`CDesktopRenderTarget`, 0x7FF4E0F6360 / 0x7FF4E0F6370) | |
| +18 | GetPixelFormat (adjust 48) | |
| +20 | HasPremultipliedAlpha (`CMetaBitmapRenderTarget`, adjust 48) | |
| +28 | `CUnknownNoRefWrapper<CSourceBitmap>::AddRef` | |
| +30 / +38 | GetColorSpace / GetCustomColorSpaceInfo (adjust 48) | |
| +40 | GetBounds (adjust 48) | |
| +48 | Clear (adjust 48) | |
| +50 / +58 | Begin3D / End3D (CMetaBitmapRenderTarget / CDesktopRenderTarget, adjust 48) | |
| +60 | `SetPosition(MilRectF const *)` (HWND: 0x7FF4E160F48; FS: `GetInvalidRegions` stub) | |
| +68 | `GetInvalidRegions(MilRectF const * *, UINT *)` (HWND: 0x7FF4E16124C) | |
| +70 | `UpdatePresentProperties(TMILFlags<Transparency>, float, D3DCOLORVALUE const &)` (HWND: 0x7FF4E161628) | |
| +78 | `Present(RECT const *)` (`CDesktopRenderTarget::Present`, 0x7FF4E0C25D0; HWND override 0x7FF4E161778) | |
| +80 | `TryReleaseNonResidentVideoMemoryResources` (0x7FF4E11715C) | |
| +88 | `DestroyReleasedVideoMemoryResources` (0x7FF4E0F71F4) | |
| +90 | `GetInvalidRegions` (FS: 0x7FF4E1742F4) / `CopyFrontToBackBuffer` (FS: 0x7FF4E0C7160) | |
| +98 | `Invalidate(MilRectF const *)` (0x7FF4E0C2750) | |
| +A0 | `CheckPresentationState()` (FS: 0x7FF4E160BC4; HWND: 0x7FF4E1617F0) | |
| +A8 | `GetBitmapSharedHandle(IMILBitmap *, LUID, UINT, HMONITOR, HMONITOR **, MilRectU const &, bool, DXGI_FORMAT *, void **)` (0x7FF4E10F5CC) | |
| +B0 | `GetIntersectionWithDisplay(UINT, RECT *)` (FS: 0x7FF4E160B8C; HWND: 0x7FF4E161574) | |
| +B8 | `WaitForVBlank()` (0x7FF4E0C1A38) | |
| +C0 | `AdvanceFrame(UINT)` (0x7FF4E0C3318) | |
| +C8 | `GetNumQueuedPresents(UINT *)` (thunk) | |
| +D0 | `GetLastPresentCount(UINT *, UINT *)` (0x7FF4E0C3380) | |
| +D8 | `GetPresentStatistics(UINT *, DXGI_FRAME_STATISTICS *)` (0x7FF4E0B3F04) | |
| +E0 | `GetNumberOfDisplays(UINT *)` (0x7FF4E16007C) | |
| +E8 | `KeepOnlyFullValidRealizations(CBitmap *)` (0x7FF4E116500) | |

- `CDesktopRenderTarget{for CMILCOMBase}` (0x7FF4E177F28, object +0): QI (`CMILCOMBase::InternalQueryInterface`), AddRef, Release (folded), deleting dtor (FS variant 0x7FF4E0FDE48), `HrFindInterface` (+0x20: 0x7FF4E0B5928: returns `this+0x40` for IID `IMILRenderTargetHWND`, else `CMetaRenderTarget::HrFindInterface(this+0x10)`), purecall at +0x28.
- `CDesktopFullScreenRenderTarget` sub-object at +0x80 (vtable 0x7FF4E1781C0, thunks `adjustor{128}`): QI, AddRef, Release, `CheckPresentationState(CSlaveHWndRenderTarget *)` (0x7FF4E0B3BC8), `ReleaseResourcesForDisplayChange()` (0x7FF4E0FDC58), `InvalidateOccludedRTs(CSlaveHWndRenderTarget *)` (0x7FF4E0F7068). This interface is what the composition's slave window target calls on the full-screen desktop.

## Methods

### 0x7FF4E0FBC1C `static Create(GUID const &, HWND, CDisplaySet *, MilWindowLayerType::Enum, flags, IMILRenderTargetHWND **out)`
1. `*out = NULL`. Full-screen (`flags & 0x10`) with a non-null HWND is rejected with `E_NOTIMPL` (0x80004001, line 88); full screen with a non-zero layer type is rejected with `E_INVALIDARG` (line 94). The display count (`displaySet+0x40`) must be non-zero (`0x88980006`, line 103).
2. Requires the DXGI enumeration (`qword_7FF4E189098`); without it, `0x8898008D` (line 117 for full screen, line 125 otherwise).
3. Allocates `CDesktopFullScreenRenderTarget` (136) or `CDesktopHWNDRenderTarget` (160) and constructs it (`CDesktopRenderTarget(MetaData*, displayCount, displaySet)`), then `Init(guid, hwnd, layer, flags)`.
4. `QueryInterface(IID = GUID_a375e713 = IMILRenderTargetHWND)` for the out pointer (line 154).

### 0x7FF4E0FBFEC `Init(GUID const &, HWND, MilWindowLayerType::Enum layer, flags)`
(Read in full in the previous pass; summary:) stores the HWND (+0x48 of the +0x40 sub-object, i.e. `object+0x88`) and flags (`+0x60`); for flag `0x800` reads the current orientation (`EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS)`), and for 90/270 degrees sets `0x10000000` (rotated); allocates the display array from `CDisplaySet::Display(i)` for each display (`i = 0..count-1`), copying each display's rectangle (`0x800` case) or `sc_rcInfinite` (see the `flags & 0x1000` rule), creates `CHwDisplayRenderTarget::Create(guid, hwnd, layer, display, flags, &entry.out)` (error 392), stores the child at +0x00 and its IRenderTargetHWNDInternal at +0x38 (`child+0x570`), `AddRef`s it, calls `child->GetRealizationCacheIndex()` (vtable +0xD8) and records whether all children share one device index (`object+0x78` = 1 when identical, 0 otherwise), releases the transient reference. Finally the subclass `Init` (vtable +0x120 on the IMILRenderTarget sub-object) (error 424).

### 0x7FF4E0C25D0 `Present(RECT const *dirty)`
1. `rcSrc` = desktop bounds (`this+16` in the +0x40 sub-object). If the flag `this+0x60 & 8` is 0 and a dirty rect is given, the dirty rect is intersected with `rcSrc` (or `E_INVALIDARG` line 690 when they do not overlap).
2. Loop over the displays: skip inactive entries. For each active display `d`: `v8 = dword_7FF4E189488 && d.rt.IsPrimary()`; `rcDst = d.rect ∩ rcSrc` (or the flag `v8` forces the display in); `OffsetRect(rcDst, -d.x, -d.y)`; `d.hwndIf->Present(&rcDst, &pt, v8)` (IRenderTargetHWNDInternal slot +0x10, pt = rcDst's origin). Errors: `0x88980006` / `0x8898008D` -> `m_state = 4`, stop; `0x087A0001` (occluded) is kept as the result if nothing worse happened.
3. If `m_state != 4`: for each active display call `CheckPresentationState` path (see the subclass) and then `CMediaControl::UpdatePerFrameCounters(g_pMediaControl)` when set (line 0x2B2 = 690 for the dirty-rect error).

### 0x7FF4E0C3318 `AdvanceFrame(UINT frame)`
Calls `child->AdvanceFrame(frame)` (IRenderTargetHWNDInternal slot +0x48) on every display.

### 0x7FF4E0C1A38 `WaitForVBlank()`
Finds the first active display; calls its `WaitForVBlank` (slot +0x50 of the IRenderTargetHWNDInternal). If none is active returns `0x8898008D`.

### 0x7FF4E0C3380 `GetLastPresentCount(UINT *count, UINT *out)`
For each active display (up to `*count` entries): `child->GetLastPresentCount(&out[i])` (slot +0x58 of the IRenderTargetHWNDInternal; the DXGI call underneath is `IDXGISwapChain::GetLastPresentCount`). Writes the number of values in `*count`. Errors reported through `MilInstrumentationCheckHR(4, ..., 0x62C)` (line 1580).

### 0x7FF4E0B3F04 `GetPresentStatistics(UINT *count, DXGI_FRAME_STATISTICS *stats)`
Same iteration with slot +0x60 (`GetPresentStatistics`, `IDXGISwapChain::GetFrameStatistics` underneath) into `stats[i]` (stride `sizeof(DXGI_FRAME_STATISTICS)`); error line 0x604 (1540).

### 0x7FF4E0B5928 `HrFindInterface(GUID const &, void **)`
Returns the +0x40 sub-object for `GUID_a375e713` (IMILRenderTargetHWND); otherwise forwards to `CMetaRenderTarget::HrFindInterface(this+0x10)`. Returns `E_NOINTERFACE` (0x80004002) for a null out pointer (in the pseudocode `result = 2147942487` = 0x80070057 `E_INVALIDARG` for a null out pointer).

### 0x7FF4E0B67BC `GetBounds(MilRectF *)` and 0x7FF4E0C2750 `Invalidate(MilRectF const *)`
`GetBounds` returns the desktop bounds as floats. `Invalidate` forwards the rectangle to every display (`child->InvalidateRect`, slot +0x20 of IRenderTargetHWNDInternal, after conversion).

### 0x7FF4E0F71F4 `DestroyReleasedVideoMemoryResources()` and 0x7FF4E11715C `TryReleaseNonResidentVideoMemoryResources()`
Fan-out to every display's `CHwDisplayRenderTarget` (`CHwDisplayRenderTarget::DestroyReleasedVideoMemoryResources`, `TryReleaseNonResidentVideoMemoryResources`), i.e. `CD3DDeviceLevel1` resource trimming on each device.

### 0x7FF4E10F5CC `GetBitmapSharedHandle(IMILBitmap *bitmap, LUID adapter, UINT displayId, HMONITOR, HMONITOR **outMonitor, MilRectU const &rect, bool, DXGI_FORMAT *fmt, void **shared)`
Finds the display index for the LUID or monitor (`CDisplaySet::GetDisplayIndexFromAdapterLUID` / `GetDisplayIndexFromMonitor`) and calls `child->GetBitmapSharedHandleInternal(...)` (IRenderTargetHWNDInternal slot +0x40) for that display only (`CHwDisplayRenderTarget::GetBitmapSharedHandleInternal`, which creates a shared-handle colour source in the per-device bitmap cache). Used by the flip chain and window surfaces to share a bitmap with the display's device.

### 0x7FF4E0FDE90 `~CDesktopRenderTarget()` and 0x7FF4E0FD4D0 `CDesktopRenderTarget(MetaData*, UINT count, CDisplaySet *)`
Constructor: `CMILCOMBase`, `CMetaRenderTarget(MetaData*, count, set)`, sets the display count (+0x20) and the initial state. Destructor releases every display entry's child and frees the array (`ProcessHeap->Free`), then `CMetaRenderTarget::~`.

### 0x7FF4E0FD4D0 `KeepOnlyFullValidRealizations(CBitmap *)` (0x7FF4E116500)
Forwards to each display's `CHwDisplayRenderTarget::KeepOnlyFullValidRealizations` (bitmap realization cache cleanup).

### 0x7FF4E160064 `HasPremultipliedAlpha()` and 0x7FF4E16007C `GetNumberOfDisplays(UINT *)`
`HasPremultipliedAlpha` returns `CMetaRenderTarget::HasPremultipliedAlpha` (0). `GetNumberOfDisplays` returns the count (`*(this-32)`).

## Constants
| Value | Meaning |
|---|---|
| 136 / 160 | `CDesktopFullScreenRenderTarget` / `CDesktopHWNDRenderTarget` allocation sizes |
| 104 (0x68) | display entry size |
| 0x10 | `MilRTInitialization`: full screen |
| 0x800 | flag: use the current display orientation (`EnumDisplaySettingsW`) |
| 0x1000 | flag: single display with no clip (`sc_rcInfinite` clip) |
| 0x10000000 | flag set internally: display rotated 90/270 (swap width and height) |
| 0x8 (in +0x60) | dirty-rect present path |
| `dword_7FF4E189488` | global switch (present primary with vsync flag) `(guess name)` |
| 0x88980006 / 0x8898008D | "device lost / recreate" codes (state 4) |
| 0x087A0001 | `DXGI_STATUS_OCCLUDED` (kept as result) |
| 0x80004002 / 0x80070057 | `E_NOINTERFACE` / `E_INVALIDARG` |
| `GUID_a375e713_3dbe_4a03_872b_755006214561` | `IID_IMILRenderTargetHWND` (name `(guess)`) |
| `GUID_4d36818f...`, `GUID_18a0a88e...` | IIDs accepted by `CBaseRenderTarget::HrFindInterface` (see CBaseRenderTarget) |
| Stack-capture lines | 88, 94, 103, 117, 154, 392, 424 (Create/Init), 0x2B2 (690), 1540 (0x604), 1580 (0x62C), 0x3B8 etc. |

## Relationships
- Base: `CMetaRenderTarget` (see that doc), CMILCOMBase.
- Owns: `CHwDisplayRenderTarget` per display (`CHwDisplayRenderTarget` doc), `CDisplaySet` reference (via `CDisplay`).
- Subclasses: `CDesktopHWNDRenderTarget`, `CDesktopFullScreenRenderTarget`.
- Used by: `CComposition` (display change: `CRenderTargetManager`), udwm via MILCMD 66 (create) and 71 (invalidate) and 74 (capture bits, meta), `CSlaveHWndRenderTarget` (window presents on the desktop target).
- Uses: `CDisplaySet` (display list), `CHwDisplayRenderTarget::Create`, `CMediaControl`.

## Open questions
1. Offsets of the bounds rectangle (`this+16` in the +0x40 sub-object = object +0x50) and of the flags (`+0x60`): confirm with `CMetaRenderTarget`'s layout (its own fields may occupy these offsets).
2. Display entry: the rectangle used by `Present` (+0x24) and the clip copied by `Init` (+0x48) differ; both are read in the binary. Determine whether +0x24 is the desktop-relative rect that `Init` computes (`CDisplay+0x20`) and +0x48 is the clip, by checking `CDesktopRenderTarget::Init` 0x7FF4E0FBFEC lines around `xmm0 = [rax+0x20]` (the display rect) and `[rsi+rbp+0x48]`.
3. `dword_7FF4E189488` (global, read in `Present`): name and writer not identified.
4. The `Init` details are summarised (the full pass is in the asm at 0x7FF4E0FBFEC; the `sub_7FF4E160050` call is the orientation-swap helper for rect +0x50 of the entry, unnamed).
5. Entry `+0x09` (occluded flag) is written by the FS subclass; confirm `+0x08` writers (not found in `Init`).

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

Each display child holds two references (`Create`, and the AddRef for +0x00), released by this destructor (+0x40) and `~CMetaRenderTarget` (+0x00): §16.5 is not a leak.
