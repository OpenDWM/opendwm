# CWindowData

**Base:** none (plain record, no vtable; the first two QWORDs are an intrusive `LIST_ENTRY`) · **Implements:** none · **Size:** 0x218 bytes (536) in the original; OpenDWM's is 0x2A0 (`m_accent` at `+0x214`, `m_rcAccentBlur` at `+0x224`, the transition fields at `+0x234` to `+0x29A`, PORT10). Allocated with `WPF::g_pProcessHeap->vt[+0x10]` (AllocClear, 536) in `CWindowList::GetSyncedWindowData` (`CWindowList.c`), `CWindowList::CreateWindow`, and also as a proxy record in `CWindowIconic.c:160` and `CWindowSnapshot.c:102`. Constructed by `CWindowData::CWindowData` (0x7FF72FA6C10); freed in `CWindowList::ImmediateDestroyWindow` via the same heap's `vt[+0x20]`.
**Source:** `../shared/dll/udwm/export/classes/CWindowData.c` (32 functions, plus the constructor)

## Purpose
One `CWindowData` per window (HWND or HWND-less sprite) known to udwm. It is the per-window state record the `CWindowList` notifications keep in sync with the `IDwmWindow` (style, rects, margins, flags, title, owner, z-order links). It also owns the window's representations: the live `CTopLevelWindow` visual and its 3D companion (`+0x120`, `+0x128`), the snapshot (`CWindowSnapshot`, `+0x130`), the iconic representation (`CWindowIconic`, `+0x138`), the set of `CSecondaryWindowRepresentation`s that display it elsewhere (`+0x140`), and the thumbnails that show it or display it (`+0x168`, `+0x188`). Lifetime: created by `CWindowList`, linked into the window list (`+0x00/+0x08`), destroyed in `ImmediateDestroyWindow`. The record is also the owner node of the owner/owned tree (`+0x1A8`, `+0x1B0`).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | LIST_ENTRY.Flink | m_listNext | window-list link. Self-loop until linked by `ZOrder`/`CreateSprite` |
| +0x08 | LIST_ENTRY.Blink | m_listPrev | |
| +0x10 | WCHAR* | m_pszTitle | points at inline `+0x1E0` while the title fits in 26 WCHARs, else heap buffer (`g_pProcessHeap`) |
| +0x18 | IDwmWindow* | m_pWindow | back pointer to the dwm-side window; cleared (`IDwmWindow::SetClientData(NULL)`) in `DestroyWindow`. Also used as "is a real window" test (`+0x18 == NULL` ⇒ destroy immediately) |
| +0x20 | HSPRITE | m_hSprite | `IDwmWindow::GetSpriteHandle()` (vt+0x10): the window's win32k sprite handle, NULL when the window has no sprite (not redirected). Non-zero is required for z-order maximized tracking and for `ShouldBeIncludedInOwnerSWR` |
| +0x28 | HWND | m_hwnd | `IDwmWindow::GetWindowHandle()` (vt+0x18; NULL for HWND-less sprites). Used by PostMessage, thumbnails, lookups |
| +0x30 | RECT | m_rcVisual | DPI-scaled, offset-corrected copy of the window rect (`OnPositionChange`/`OnSizeChange` keep it). Used as the visual rectangle and for containment tests |
| +0x40 | int[4] | m_margClientScaled | scaled client-area insets, order (left, right, top, bottom). Left and right are `ceil(raw * scaleX)`, top and bottom are `ceil(raw * scaleY)` |
| +0x50 | int[4] | m_margGlassScaled | scaled glass margins, order (left, right, top, bottom); the 0x7FFFFFFF sentinel is passed through unscaled |
| +0x60 | int | m_nBorderThicknessScaled | `ceil(m_nBorderThicknessRaw (+0xEC) * scaleX)`: the DPI-scaled border thickness (`IDwmWindow::GetBorderThickness`); used in `GetCaptionButtonBounds` and the NC layout |
| +0x64 | DWORD | m_dwStyle | `IDwmWindow::GetStyle()` (vt+0x20) = GWL_STYLE. Bits used: WS_MINIMIZE 0x20000000 (bit 29), WS_VISIBLE 0x10000000, WS_MAXIMIZE 0x01000000, WS_CAPTION 0x00C00000 |
| +0x68 | DWORD | m_dwExStyle | `IDwmWindow::GetExStyle()` (vt+0x28) = GWL_EXSTYLE. WS_EX_TOOLWINDOW 0x80 (sign bit of the low byte tested), WS_EX_LAYOUTRTL 0x00400000 (bit 22) |
| +0x6C | DWORD | m_dwClsStyle | `IDwmWindow::GetClsStyle()` (vt+0x30): the window **class** style. Bit 0x200 = `CS_NOCLOSE` (used by `CTopLevelWindow` for the close button) |
| +0x70 | DWORD | m_hClientNode | dwmcore handle of the window's client node (`IDwmWindow::GetClientNode`, vt+0xF0; released with `MilResource_ReleaseOnChannel`). Population path unclear (see open questions) |
| +0x78 | QWORD | m_qwIconA | from `NOTIFYICONCHANGE` payload +12 |
| +0x80 | QWORD | m_qwIconB | from `NOTIFYICONCHANGE` payload +20 |
| +0x88 | DWORD | m_dwFlip3DPolicy | `IDwmWindow::GetFlip3DWindowPolicy()` (vt+0xB8; `DWMWA_FLIP3D_POLICY` value) |
| +0x8C | float | m_fScaleX | DPI/zoom scale X (default 1.0). Set by `EstablishPixelAlignedScale` |
| +0x90 | float | m_fScaleY | scale Y (default 1.0) |
| +0x94 | float | m_fScaleXAligned | pixel-aligned scale X (copy of +0x8C on ctor; updated in `EstablishPixelAlignedScale`) |
| +0x98 | float | m_fScaleYAligned | pixel-aligned scale Y |
| +0x9C | RECT | m_rcWindow | `IDwmWindow::GetRect()` (vt+0x40; window rect, screen coords); `OffsetRect`-updated in `MoveSize`/`OnPositionChange` |
| +0xAC | RECT | m_rcClient | `IDwmWindow::GetClientRect()` (vt+0x48) |
| +0xBC | RECT | m_rcContent | `IDwmWindow::GetContentRect()` (vt+0x50) |
| +0xCC | MARGINS | m_margClientRaw | `IDwmWindow::GetClientMargins(MARGINS*)` (vt+0x58), unscaled |
| +0xDC | MARGINS | m_margGlassRaw | `IDwmWindow::GetClientGlassMargins(MARGINS*)` (vt+0x80), unscaled (`DwmExtendFrameIntoClientArea`) |
| +0xEC | int | m_nBorderThicknessRaw | `IDwmWindow::GetBorderThickness()` (vt+0x60), unscaled; the scaled value is +0x60 |
| +0xF0 | BYTE | m_bSourceAlpha | `IDwmWindow::GetSourceConstantAlpha()` (vt+0x78; layered-window constant alpha, ctor sets 0xFF) |
| +0xF4 | DWORD | m_dwThemeAttributes | `GetWindowThemeAttributes(hwnd)` in `SyncWindowData`; set by attribute 11 (`SetThemeAttributesAttribute`) |
| +0x100 | CBaseObject* | m_pClipResource | `CResource` wrapping the clip resource handle (`ClipChange`) |
| +0x108 | DWORD | m_dwSourceModifications | `IDwmWindow::GetSourceModifications(TMILFlagsEnum<MilSourceModification>*, DWORD*)` (vt+0x118) out #1. Bit 1 = colour key in use (drives brush alpha) |
| +0x10C | COLORREF | m_crColorKey | `GetSourceModifications` out #2 (the layered-window colour key) |
| +0x110 | CBaseObject* | m_pGdiSurface | `CResource` wrapping `IDwmWindow::GetGDISurface(channel, &h)` (vt+0x110) |
| +0x120 | CTopLevelWindow* | m_pTopLevel | live visual of the window (CVisual-derived). Created in `CWindowList::ShowHide` |
| +0x128 | CTopLevelWindow3D* | m_p3D | 3D companion (CVisual-derived, 312 bytes); `m_p3D->+0x108` back-points to this record |
| +0x130 | CWindowSnapshot* | m_pSnapshot | snapshot representation (representation type 2). Its `+0x18` is the source record |
| +0x138 | CWindowIconic* | m_pIconic | iconic representation (type 3), refcounted (`AddSecondaryWindowRepresentation`) |
| +0x140 | DynArray<CSecondaryWindowRepresentation*> | m_swrs | SWRs whose source is this window (`SWR+0x38 == this`) or that are attached here; cap `+0x154`, count `+0x158` |
| +0x160 | int | m_cPrimaryRefs | count of type-1 (live) representations; `TrackOwnedWindows(true)` when it becomes 1 |
| +0x168 | DynArray<CThumbnailData*> | m_thumbsOut | thumbnails DISPLAYED in this window (this window is their destination); cap `+0x17C`, count `+0x180` |
| +0x188 | DynArray<CThumbnailData*> | m_thumbsIn | thumbnails whose SOURCE is this window; cap `+0x19C`, count `+0x1A0` |
| +0x1A8 | CWindowData* | m_pOwner | owner window record (NULL if none) |
| +0x1B0 | DynArray<CWindowData*> | m_ownedWindows | owned windows, kept in z-order, bottom to top, by `CWindowList::ZOrder`; cap `+0x1C4`, count `+0x1C8` |
| +0x1D0 | BYTE | m_flags0 | see flag table |
| +0x1D1 | BYTE | m_flags1 | see flag table |
| +0x1D2 | BYTE | m_flags2 | see flag table |
| +0x1D3 | BYTE | m_flags3 | see flag table |
| +0x1D4 | BYTE | m_flags4 | see flag table |
| +0x1D8 | double | m_dContextualizedOpacity | `IDwmWindow::GetContextualizedOpacity()` (vt+0x138) |
| +0x1E0 | WCHAR[26] | m_szTitleInline | inline title buffer (52 bytes, ends at 0x214) |
| +0x214 | `ACCENT_POLICY` | m_accent | **OpenDWM (PORT10), not in the original**: the window's accent policy (`dwmredir.h`; OpenDWM's `GetAccentPolicy`, vt+0x148), all zero on Windows 7. Read by `SyncWindowData` and `CWindowList::AccentPolicyChange`; drawn by `CTopLevelWindow::UpdateAccent` (`../../docs/accent-plan.md`). State 4 (19041's acrylic) is kept from 19041 on and becomes 0 before (`platform/Accent.h`, accent-plan §9). `HasAccent()`: state 1 to 4 |
| +0x224 | `RECT` | m_rcAccentBlur | **OpenDWM (PORT10), not in the original**: the rectangle, in window pixels, that the accent is clipped to unless flag 0x10 clips it to the window region; empty for none. Written by `CWindowList::UpdateAccentBlurRect` (OpenDWM 1.3's `0x4F00001B`, 10240's `DwmpUpdateAccentBlurRect`), emptied by `CWindowList::AccentPolicyChange` when the accent goes away. `IsAccentClipped()`: the region with 0x10, else this rectangle when not empty |
| +0x234 | DWORD | m_transitionTarget | **OpenDWM (PORT10), not in the original**: the window's transition target as win32k sends it (10240's `DWMTRANSITION_TARGET` in the low 12 bits, `0xFFF` for none, which the constructor sets; flags `TRANSITION_*` in `CWindowData.h`: 0x80000 no snapshot, 0x800000 `[3]` is the end rectangle, 0x1000000 `[1]` the begin one, 0x2000000 kept across targets, 0x4000000 snapshot taken, 0x10000000 entering, 0x20000000 leaving, 0x40000000 sticky, 0x80000000 owned). 10240 keeps it at `+568`. Written by `CTransitionScheduler::WindowTransition` (OpenDWM's kernel message `0x4F00001E`), reset to none when a storyboard plays it unless sticky (`CTransitionScheduler.md`) |
| +0x238 | `RECT[5]` | m_rgTransitionRects | **OpenDWM (PORT10)**: the target's five rectangles, in screen pixels (10240's `+572`); `[1]` and `[3]` override the begin and end rectangles under their flags |
| +0x288 | `RECT` | m_rcTransitionBegin | **OpenDWM (PORT10)**: `m_rcVisual` when a storyboard set up first saw the window change (`WDT_BEGIN_RECORDED`) |
| +0x298 | WORD | m_transitionTracking | **OpenDWM (PORT10)**: bit *i* set while the scheduler's storyboard slot *i* tracks the window; non-zero holds the window at its begin state (`CTransitionScheduler::IsHeld`) |
| +0x29A | BYTE | m_transitionFlags | **OpenDWM (PORT10)**: `WDT_*`: 0x01 shown at the begin, 0x02 the scheduler took `m_pSnapshot` for an exit target (and drops it when the transition ends), 0x04 `m_rcTransitionBegin` and 0x01 are recorded |
| +0x29C | `COLORREF` | m_crImmersiveIconic | **OpenDWM (PORT10)**: an immersive window's iconic colour, valid with `WD4_IMMERSIVE_ICONIC_COLOR` (`CIconicBitmapRegistry.md`, "Immersive windows"; 10240's `+168`). In the padding at the end of the record: the size stays `0x2A0` |

What udwm reads of the policy (`ACCENT_*` in `CWindowData.h`, PORT10): states 1 (`ACCENT_STATE_OPAQUE`), 2
(`ACCENT_STATE_TRANSLUCENT`), 3 (`ACCENT_STATE_GLASS`); flags 2 (`ACCENT_FLAG_COLOR`, the application's colour, or a
tint), 4 (`ACCENT_FLAG_ALL_MONITORS`, states 1 and 2 fill every monitor), 8 (`ACCENT_FLAG_SKIP_ORIGIN`, with 4 all
but the monitor at the origin), 0x10 (`ACCENT_FLAG_CLIP`, the window region), 0x20, 0x40, 0x80, 0x100
(`ACCENT_FLAG_SHADOW_LEFT`, `_TOP`, `_RIGHT`, `_BOTTOM`, drop shadows on those edges) and 0x800
(`ACCENT_FLAG_NO_FILL`, no fill and no tint) (decisions 5 to 8). The animation id is ignored (decision 8), and so are
0x200 and 0x400. 0x200 is not needed: 10240's `DwmpUpdateAccentBlurRect` sets its clip whatever the flags, and
`m_rcAccentBlur` keeps it (`../../docs/accent-plan.md` §3).

Flag bytes (bit names are the meaning inferred from the producer and consumer code):
- `+0x1D0`: 0x01 visible (`IsVisible`, vt+0x38); 0x02 active (`IsForeground`, vt+0x70); 0x04 pending-destroy sprite; 0x08 DPI-aware (`IsDpiAware`, vt+0x68; DPI-aware windows are not scaled, hence scale 1.0); 0x10 NC rendering on (`ShouldNcRender`, vt+0x88; ctor sets it); 0x20 transitions force-disabled (`vt+0xC8`); 0x40 animations disabled (`AnimationChange`, value==0); 0x80 ghost (`GhostChange`, sticky).
- `+0x1D1`: 0x01 RTL non-client layout (`IsNonClientRTLLayout`, vt+0x90); 0x02 force-iconic representation (`vt+0xB0`); 0x04 in Flip3D (`SetInFlip3D`); 0x08 maximized and eligible (`CheckForMaximizedChange`); 0x10 blur-behind enabled (`DWM_BB_ENABLE`); 0x20 blur-behind transition-on-maximized (`DWM_BB_TRANSITIONONMAXIMIZED`, also gets `WM_DWMWINDOWMAXIMIZEDCHANGE`); 0x40 DX content (`HasDXContent`, vt+0x98); 0x80 GDI content opaque (`IsGDIContentOpaque`, vt+0xA8; ctor sets it).
- `+0x1D2`: 0x01 this window tracks owned windows (`TrackOwnedWindows`); 0x02 this window is currently included in its owner's SWR (`UpdateOwnerLists`); 0x04 has iconic bitmap (`DWMWA_HAS_ICONIC_BITMAP`, `vt+0xC0`); 0x08 `DWM_SIT_DISPLAYFRAME` of the last iconic bitmap; 0x10 iconic bitmap request pending; 0x20 iconic bitmap request expired (these three are owned by `CIconicBitmapRegistry`); 0x40 WinSqm tracked; 0x80 excluded from peek (`DWMWA_EXCLUDED_FROM_PEEK`, `vt+0xD0`).
- `+0x1D3`: 0x01 Aero Peek: no glass clone; 0x02 Aero Peek: no fading clone (both set: left out of the peek; written by `CLivePreview::_CollectWindows`); 0x04 needs contextualised opacity init (cleared in `ShowHide`); 0x08 WinSqm eligible; 0x10 device bitmap (`IsDeviceBitmap`, vt+0xE8); 0x40 skip the restore transition (set by `CWindowList`'s live-preview activation handler for a minimized window, so the window picked from a peek appears without the restore animation; `CTopLevelWindow3D` shows it directly and clears the bit); 0x80 force active-window appearance (`vt+0xD8`).
- `+0x1D4`: 0x01 content protected (`vt+0xA0`); 0x02 disallow peek (`vt+0xE0`); 0x04 parametrized rendering valid; 0x08 render for capture (`IsRenderForCapture`, vt+0x128); 0x10 needs contextualized opacity (`GetNeedsContextualizedOpacity`, vt+0x130); 0x20 **OpenDWM (PORT10)**: cloaked (`IsCloaked`, OpenDWM's vt+0x140; `WD4_CLOAKED`, never set on Windows 7; 10240 keeps it at its own `+556` bit 0). See `CWindowList.md`, `CloakChange`. 0x40 **OpenDWM (PORT10)**: `m_crImmersiveIconic` is set (`WD4_IMMERSIVE_ICONIC_COLOR`).

Refcounts and counts: `+0x158` (count) and `+0x154` (cap) for `+0x140`; `+0x160` is a plain int refcount, not a `CBaseObject` refcount.

## Vtable
None. Calls are made on the contained objects (`CTopLevelWindow`, `CTopLevelWindow3D`, `CWindowIconic`, `CWindowSnapshot`, `CSecondaryWindowRepresentation`, `CVisual`).

## IDwmWindow (dwmredir's `CMilWindowContext`)

Names from `dwmredir.dll`'s symbols (SP1 build; the udwm↔dwmredir contract version `0x1EB79ED4` is
unchanged from RTM, and every slot used by RTM udwm matches its use here). One `CMilWindowContext`
represents both a window (HWND) and its win32k sprite (HSPRITE).

| Off | Method | Off | Method |
|---|---|---|---|
| +0x00 | `SetClientData(void*)` (udwm stores its `CWindowData*`) | +0xA0 | `HasProtectedContent()` |
| +0x08 | `void* GetClientData()` | +0xA8 | `IsGDIContentOpaque()` |
| +0x10 | `HSPRITE GetSpriteHandle()` | +0xB0 | `ShouldForceIconicRepresentation()` |
| +0x18 | `HWND GetWindowHandle()` | +0xB8 | `GetFlip3DWindowPolicy()` |
| +0x20 | `GetStyle()` | +0xC0 | `HasIconicBitmap()` |
| +0x28 | `GetExStyle()` | +0xC8 | `ShouldForceTransitionsDisabled()` |
| +0x30 | `GetClsStyle()` | +0xD0 | `IsExcludedFromLivePreview()` |
| +0x38 | `IsVisible()` | +0xD8 | `IsForceActiveWindowAppearance()` |
| +0x40 | `GetRect(RECT*)` | +0xE0 | `IsPeekDisallowed()` |
| +0x48 | `GetClientRect(RECT*)` | +0xE8 | `IsDeviceBitmap()` |
| +0x50 | `GetContentRect(RECT*)` | +0xF0 | `HRESULT GetClientNode(MIL_CHANNEL*, UINT* h)` |
| +0x58 | `GetClientMargins(MARGINS*)` | +0xF8 | `HRESULT GetClientNodeClone(MIL_CHANNEL*, UINT* h)` |
| +0x60 | `int GetBorderThickness()` | +0x100 | `GetBlurBehindGeometry(HRGN*)` |
| +0x68 | `IsDpiAware()` | +0x108 | `HRESULT GetClipGeometry(MIL_CHANNEL*, UINT* h)` |
| +0x70 | `IsForeground()` | +0x110 | `HRESULT GetGDISurface(MIL_CHANNEL*, UINT* h)` |
| +0x78 | `BYTE GetSourceConstantAlpha()` | +0x118 | `GetSourceModifications(TMILFlagsEnum<MilSourceModification>*, DWORD*)` |
| +0x80 | `GetClientGlassMargins(MARGINS*)` | +0x120 | `GetExStyle2()` (not called by RTM udwm) |
| +0x88 | `ShouldNcRender()` | +0x128 | `IsRenderForCapture()` |
| +0x90 | `IsNonClientRTLLayout()` | +0x130 | `GetNeedsContextualizedOpacity()` |
| +0x98 | `HasDXContent()` | +0x138 | `double GetContextualizedOpacity()` |
| | | +0x140 | `bool IsCloaked()`: **OpenDWM (PORT10), not in Windows 7's interface** (10240's has it, at its own `+0x108`). After Windows 7's slots; udwm calls it only off Windows 7, where nothing is cloaked (first written so that Windows 7's dwmredir, which lacks it, still worked: no longer a goal since 2026-11-14) |
| | | +0x148 | `ACCENT_POLICY GetAccentPolicy()`: **OpenDWM (PORT10), not in Windows 7's interface** (10240 dwmredir `0x18000EBB0`). The window's accent policy, all zero for none (`../../docs/accent-plan.md`); not read yet |

`CWindowData+0x70` is therefore the **client node** handle (the window's redirected client content as a
dwmcore node), not a sprite resource.

## Methods

### Construction and state

#### `CWindowData::CWindowData(void)` — 0x7FF72FA6C10
- `+0x00 = +0x08 = this` (empty `LIST_ENTRY`), `+0x10 = this+0x1E0` (inline title), four `DynArray`s initialised at `+0x140`, `+0x168`, `+0x188`, `+0x1B0`.
- `+0x1D0 |= 0x10`; `+0x88 = 0`; `+0x1D1 |= 0x80`; `+0x8C = +0x90 = 1.0f`; `+0x94..0x9B` = copy of `+0x8C..0x93` (both 1.0f); `+0xF0 = 0xFF`.
- Everything else is zero (the heap is AllocClear).

#### `CWindowData::SetTitle(WCHAR* s, int n)` — 0x7FF72FA6590
- Needs `n+1` WCHARs. If the buffer is inline and `n+1 > 26`: heap-allocate `2*(n+1)` bytes (`vt+0x08` Alloc). If the buffer is heap and `n+1 <= 26`: free it, back to inline. Else (heap, large): `vt+0x18` Realloc.
- Copies up to `n` WCHARs stopping at NUL, NUL-terminates. A non-NUL-terminated source returns ERROR_INSUFFICIENT_BUFFER (0x8007007A). Allocation failure: E_OUTOFMEMORY. `n` < 0 or too large: E_INVALIDARG.

#### `CWindowData::ForceDisconnectClientNode(void)` — 0x7FF72FA238C
- `TLW::ForceDisconnectClientArea` on `+0x120`. If `+0x70` (client node handle) is non-zero: `MilResource_ReleaseOnChannel(desk->channel, +0x70, 0)`, `+0x70 = 0`.

#### `CWindowData::EstablishPixelAlignedScale(bool* changed)` — 0x7FF72FA6F0C
- Target scale `(sx, sy)` = `(desk+0x290, desk+0x298)` doubles (desktop DPI scale), or `(1.0, 1.0)` when `+0x1D0 & 0x08` is set. Stores floats into `+0x8C/+0x90` when different beyond epsilon (≈1.19e-6 relative); sets `changed`.
- If `sx == sy == 1.0`: resets `+0x94/+0x98` to 1.0 (changed if they were not).
- Otherwise: `wAvail = max(0, +0xA4-+0x9C) - (+0xCC+ +0xD0)`, `hAvail = max(0, +0xA8-+0xA0) - (+0xD4 + +0xD8)` (raw client margins removed); if both non-zero: `ax = PixelAligningFactor(sx, wAvail, &wholeX, &fracX)`, `ay = PixelAligningFactor(sy, hAvail, &wholeY, &fracY)` (each returns `whole / n`). The aligned scales are `(ax, ay)` when `fracX <= 0.02`, `fracY <= 0.02` and the aspect ratio changes by at most 2% (`|(w/h - wholeX/wholeY) / (w/h)| <= 0.02`, constant 0x7FF72FE49A8), else the plain `(sx, sy)`. They are stored into `+0x94/+0x98` (as floats) when they differ beyond the epsilon; `changed`. Hex-Rays loses the return values and the 2% tests; read from the asm (0x7FF72FCF91E..0x7FF72FCFA58) in layer 4.
- `CLivePreview::ms_opacityGlassSheet` (a `static float const` in `.rdata`) is used as a fallback divisor when a scale is exactly 0.

#### `CWindowData::OnWindowSizeUpdated(void)` — 0x7FF72FB02E0
- `TLW::OnWindowSizeUpdated(+0x120)`; if `+0x138` (iconic) exists, `CWindowIconic::OnWindowSizeUpdated`; then `NotifySWROfMarginOrSizeChange(true, true)`; then `SetDirtyFlags(thumb->+0x48, 0x4000)` for each thumbnail in `+0x168`. Returns the first HRESULT failure.

#### `CWindowData::NotifySWROfMarginOrSizeChange(bool type1, bool type3)` — 0x7FF72FB0350
- For each SWR in `+0x140` whose source (`SWR+0x38`) is this and whose type (`SWR+0x40`) is 1 (when `type1`) or 3 (when `type3`): `CSecondaryWindowRepresentation::OnMarginsOrSizeUpdated`.

#### `CWindowData::OnWindowStyleUpdated(void)` — 0x7FF72FA1A00
- `TLW::OnWindowStyleUpdated(+0x120)` and `CWindowIconic::OnWindowStyleUpdated(+0x138, 1)`.

#### `CWindowData::OnColorizationUpdated(void)` — 0x7FF72FA3154
- `TLW::OnColorizationUpdated`; `CWindowIconic::OnColorizationUpdated(iconic, 1)`.

#### `CWindowData::OnVisibilityUpdated(void)` — 0x7FF72FA3254 (returns HRESULT)
- `CheckOwnedWindowEligibility(this)`; `NotifyRepresentationChanged(this)`; if `+0x1A8` owner: `NotifyRepresentationChanged(owner)`. Errors logged.

#### `CWindowData::SetInFlip3D(bool)` — 0x7FF72FDB228
- `+0x1D1 bit 0x04 = arg`. Then `TLW::OnWindowStyleUpdated`, `CWindowIconic::OnWindowStyleUpdated(iconic, 1)`.

#### `CWindowData::GetOffsetToOwner(POINT* out)` — 0x7FF72FC4690
- `out = (0,0)` if no owner; else `out.x = +0x30.left - owner.+0x30.left`, `out.y = +0x30.top - owner.+0x30.top`.

#### `CWindowData::GetMDIOwner(void)` — 0x7FF72FC17C0
- `GetWindowMDIOwner(+0x28)`; if non-NULL `CWindowList::FindWindowDataByHwnd(desk->list, owner)`.

#### `CWindowData::GetWindowRestoreRect(RECT* out, bool useSnapshotMonitor)` — 0x7FF72FC1800
- If not minimized (`+0x64` bit 29 clear): `out = +0x30` RECT, return 0.
- Else `GetWindowPlacement(+0x28)`. On failure the HRESULT is `0x80070000 | (LastError & 0xFFFF)` when `GetLastError()` is positive, otherwise the constant -2003304445 (see Constants); `MilInstrumentationCheckHR` lines 5602/5603/5609. If placement flag `WPF_RESTORETOMAXIMIZED` (2): `out = work area` of `MonitorFromRect(rcNormalPosition)`. Else `out = rcNormalPosition`.
- If `useSnapshotMonitor` and a snapshot exists (`+0x130`) whose source rect (`source+0x30`) is on the same monitor, `out` = that source rect.

### Sprite and representation state

#### `CWindowData::ClearSnapshot(bool bNotify, bool unusedFlag)` — 0x7FF72FA21C0
- If `+0x130` (snapshot) exists: release it, NULL it; for each owned child whose `+0x64` bit 29 is clear: `ClearSnapshot(child, bNotify, 0)`; if `bNotify`: `NotifyRepresentationChanged(this)`. The second bool is passed through but not referenced by the body.

#### `CWindowData::SnapshotWindow(void)` — 0x7FF72FB4218
- Abort (return 0) if the ghost bit (`+0x1D0 & 0x80`) is set. `ClearSnapshot(this, false, ...)`.
- `ideal = GetIdealWindowRepresentationType(this)`. If 1 (live): source = this. If 0: source = first owned child whose ideal type is 1. If a source was found: `CWindowSnapshot::Create(source->+0x120 (TLW), &this->+0x130)`.
- `NotifyRepresentationChanged(this)`; then for each owned child whose ideal type is 1: `child->SnapshotWindow()` (recursive).

#### `CWindowData::GetIdealWindowRepresentationType(void) const` — 0x7FF72FABA44
- Returns 2 if `+0x130` (snapshot) exists, else `HasNonTrivialRepresentation()` (0 or 1).

#### `CWindowData::HasNonTrivialRepresentation(void) const` — 0x7FF72FABA78
- Returns 1 if `+0x130` exists. Else if `+0x120` (TLW) is set, and (visible or has no IDwmWindow back pointer), and (`+0x110` GDI surface or `+0x1D1 & 0x40` DX content): returns 1 if not minimized, else 1 if the window width exceeds `GetSystemMetrics(SM_CXMINIMIZED=57)` or the height exceeds `GetSystemMetrics(SM_CYMINIMIZED=58)`. Otherwise 0.

#### `CWindowData::GetIdealWindowRepresentation(bool forceLive, CWindowRepresentation* out)` — 0x7FF72FAD474
- `out = {this, type}`. Type starts at 3 (iconic) if `+0x1D1 & 0x02` and `!forceLive`; otherwise the ideal type of `this`; if still 0 and `!forceLive`, the first owned child with non-zero ideal type (and `out.data = child`); still 0 → 3. If `forceLive` and type is 3 → 1.
- Enum `WindowRepresentationType`: 0 none, 1 live (primary, TLW), 2 snapshot (`+0x130`), 3 iconic (`+0x138`).

#### `CWindowData::GetRepresentationWindowData(WindowRepresentationType type)` — 0x7FF72FAD62C
- 1 → this; 2 → `(+0x130)->+0x18` (snapshot source); 3 → `(+0x138)->+0x50` (iconic's back pointer); else NULL.

#### `CWindowData::AddSecondaryWindowRepresentationToPrimary(CSecondaryWindowRepresentation* swr)` — 0x7FF72FAD9A8
- Appends `swr` to `+0x140` (overflow check and `DynArray::AddMultipleAndSet` when full).

#### `CWindowData::AddSecondaryWindowRepresentation(CSecondaryWindowRepresentation* swr, WindowRepresentationType type, bool addToList)` — 0x7FF72FADB4C
- If `addToList`: append `swr` to `+0x140` (overflow check). Then by `type`:
  - 1 (live): `++(+0x160)`. If that made it 1: `TrackOwnedWindows(this, true)`. Otherwise (already tracking), for each owned child with `+0x1D2 & 2`: `swr->OnEligibleOwnedWindowAddedOrRemoved(child, true)`.
  - 2 (snapshot): nothing further.
  - 3 (iconic): if `+0x138` is NULL, `CWindowIconic::Create(this, &+0x138, 0)`; else `AddRef`.
  - Other: E_UNEXPECTED (0x8000FFFF).

#### `CWindowData::RemoveSecondaryWindowRepresentation(CSecondaryWindowRepresentation* swr, WindowRepresentationType type, bool removeFromList)` — 0x7FF72FACF0C (3-arg)
- If `removeFromList`: remove `swr` from `+0x140` (shift-remove).
- Type 1: `--(+0x160)`; for each owned child with `+0x1D2 & 2`: `swr->OnEligibleOwnedWindowAddedOrRemoved(child, false)`; if `+0x160 == 0`: `TrackOwnedWindows(this, false)`.
- Type 3: `CBaseObject::Release(+0x138)`; if it reached zero: `CIconicBitmapRegistry::IconicRepresentationDestroyed(desk->registry, this)`; NULL it.

#### `CWindowData::RemoveSecondaryWindowRepresentation(CSecondaryWindowRepresentation* swr)` (1-arg) — 0x7FF72FACED0
- `(src, type) = (swr+0x38, swr+0x40)`. If `src != this`: remove `swr` from `this+0x140`. Then the 3-arg overload on `src` with `removeFromList = true`.

#### `CWindowData::ChangeSecondaryWindowRepresentation(swr, CWindowRepresentation* rep)` — 0x7FF72FADAC4
- Old location `rep->data` (with `rep->type`), new location `(swr->src, swr->type)`. Removes `swr` from the old one (`removeFromList` = old != new source && old != this), then adds to the new one (`addToList` = new source != this). Errors logged.

#### `CWindowData::CreateOrUpdateGDIClientAreaBrush(CResource const* ch, CResource** out)` — 0x7FF72FAF010
- Only if `+0x110` (GDI surface) exists; otherwise `*out` is released and set to NULL. Rectangle: for the shell window (when not ghost) the primary monitor from `CDesktopManager::AdjustDesktopWindowSize`, converted to virtual-screen coordinates (`-GetSystemMetrics(76/77)`). Otherwise, in surface coordinates: with `+0x1D3 & 0x10` (device bitmap) the surface includes the frame, so `left = +0xCC`, `top = +0xD4`, `right = w - +0xD0`, `bottom = h - +0xD8`; without it the surface is the client area, `(0, 0, w - +0xCC - +0xD0, h - +0xD4 - +0xD8)` (`w`, `h` from the window rect `+0x9C`). Then the scaled glass margins `+0x50` (L, R, T, B) are taken off each side (asm 0x7FF72FAF132). Viewbox (doubles from floats): x = left + 0.6f, y = top + 0.6f, w = max(0, right-left) − 1.2f, h = max(0, bottom-top) − 1.2f (each clamped ≥ 0).
- Creates the brush resource with `CResource::Create(0x34, desk->channel, &res)` if `*out` is NULL, otherwise AddRef's `*out`. Sends `MILCMD_IMAGEBRUSH` (141, 0x94 bytes): opacity 1.0, viewport `(0, 0, 1, 1)` relative to the bounding box (`ViewportUnits = 1`), the viewbox above (absolute), `hOpacityAnimations` = the handle of the first argument (a `CResource`), stretch 1 (fill), alignment centre/centre, `hImageSource` = the GDI surface. Then a 20-byte command `{26, 0, flags(+0x108), color, colorA}` where `color = +0x10C & 0xFFFFFF` and `colorA = +0x10C | 0xFF000000` when `flags & 2` (colour key), else zeros.
- Stores the result into `*out` (releases the previous one).

### Owner / owned tree

#### `CWindowData::CheckOwnedWindowEligibility(void)` — 0x7FF72FA1368
- `desired = (owner && owner.+0x1D2 & 1) && ShouldBeIncludedInOwnerSWR(this)`; `current = (+0x1D2 >> 1) & 1`. If `desired != current`: `UpdateOwnerLists(this, !current)`.

#### `CWindowData::CheckOwnedWindowEligibilityForOwner(void)` — 0x7FF72FA26BC
- `CheckOwnedWindowEligibility(this)`; then for each owned child: `CheckOwnedWindowEligibility(child)`.

#### `CWindowData::TrackOwnedWindows(bool)` — 0x7FF72FAB74C
- Sets `+0x1D2 bit 0x01` to the argument if it differs. On true: `CheckOwnedWindowEligibilityForOwner(this)`. On false: clears `+0x1D2 bit 0x02` on every owned child.

#### `CWindowData::ShouldBeIncludedInOwnerSWR(void) const` — 0x7FF72FAB7AC
- Returns 0 if not visible (`+0x1D0 & 1` clear); if `(+0x64 & WS_CAPTION) == WS_CAPTION`; if WS_EX_TOOLWINDOW (`+0x68` low byte sign bit); if `+0x20 == 0`. Else returns `ContainsRect(owner.+0x30, this.+0x30)` (the Hex-Rays output loses the return expression; the function returns that result, see open questions).

#### `CWindowData::UpdateOwnerLists(bool included)` — 0x7FF72FA23BC
- Sets `this+0x1D2 bit 0x02 = included`. For each SWR in `owner+0x140` with source == owner and type == 1: `swr->OnEligibleOwnedWindowAddedOrRemoved(this, included)`.

#### `CWindowData::NotifyRepresentationChanged(void)` — 0x7FF72FA2680
- Copies `+0x140` into a temporary DynArray (so the callee may change the list), calls `CSecondaryWindowRepresentation::OnRepresentationUpdated` for each, returns the first failing HRESULT.

### Colorization and alpha helpers

#### `CWindowData::IsImmersiveWindow(void)` — OpenDWM (PORT10)
Not on Windows 7; else the window's ExStyle2 (`IDwmWindow::GetExStyle2`) has `0x400000` (`c_dwExStyle2Immersive`), read
live. 10240's (`0x180017EE0`) caches the bit at its `+557` bit 1 in `SyncWindowData`, and also counts the bands 8 to 11.

#### `CWindowData::IsSimpleClientArea(void)` — 0x7FF72FABAE4
- Returns 0 if `+0x1D1 & 0x40` (DX content). Returns 0 if `+0x1D4 & 1` (content protected), or `+0x168` non-empty (thumbnails displayed in this window), or (`+0x100` clip set and `+0x28 != desk->windowList->+0x1D8` shell HWND), or `desk+0x28` (`MilMarshalType`) is not 2 (cross-thread). Else 1.

#### `CWindowData::CWindowData` (see above); `CWindowData::CheckOwnedWindowEligibility` (above).

## Constants, flags, strings, messages
- Window styles: WS_MINIMIZE 0x20000000 (`_bittest(+0x64, 0x1D)`), WS_VISIBLE 0x10000000, WS_MAXIMIZE 0x01000000, WS_CAPTION 0x00C00000, WS_EX_TOOLWINDOW 0x00000080, WS_EX_LAYOUTRTL 0x00400000.
- `SM_XVIRTUALSCREEN` 76, `SM_YVIRTUALSCREEN` 77, `SM_CXMINIMIZED` 57, `SM_CYMINIMIZED` 58.
- `WPF_RESTORETOMAXIMIZED` 2 (`WINDOWPLACEMENT.flags`).
- Brush: resource type 0x34 (`CResource::Create`); MIL opcodes 141 (0x8D) geometry and 26 (0x1A) colour.
- Scale epsilon ~1.1920929e-6 (2^-23, float ulp at 1.0). Float constants: 0.6 (brush origin rounding), 1.2 (brush inset).
- Title buffer: 26 WCHARs inline (0x34 bytes), SetTitle error 0x8007007A (ERROR_INSUFFICIENT_BUFFER).
- HRESULTs: E_OUTOFMEMORY 0x8007000E; E_INVALIDARG 0x80070057; E_UNEXPECTED 0x8000FFFF; ERROR_ARITHMETIC_OVERFLOW 0x80070216 (count overflow checks).
- Error constant `-2003304445` (0x88980003) returned by `GetWindowRestoreRect` when the placement call fails (not an HRESULT the caller decodes further here).

## Relationships
- Created by / linked by `CWindowList` (see `CWindowList.md`: `GetSyncedWindowData`, `CreateWindow`, `CreateSprite`, `ZOrder`, `ShowHide`, `ImmediateDestroyWindow`). Also created as a proxy by `CWindowIconic` and `CWindowSnapshot`.
- Owns: `CTopLevelWindow` (+0x120), `CTopLevelWindow3D` (+0x128), `CWindowSnapshot` (+0x130), `CWindowIconic` (+0x138), `CBaseObject`-derived clip/GDI resources (+0x100, +0x110), `CResource` brush (through `CreateOrUpdateGDIClientAreaBrush`), DynArrays of SWRs (+0x140), thumbnails (+0x168, +0x188), owned windows (+0x1B0).
- Referenced by: `CSecondaryWindowRepresentation` (+0x38 source, +0x40 type), `CThumbnailData` (+0x08 destination, +0x10 source), `CWindowSnapshot` (+0x18 source), `CWindowIconic` (+0x48 record, +0x50 back pointer), `CFlip3D`, `CLivePreview`, `CIconicBitmapRegistry`, `CMagnifierControl`, `CDwmWinSqm`.
- Calls into: `CTopLevelWindow::OnWindowStyleUpdated/OnColorizationUpdated/OnWindowSizeUpdated/ForceDisconnectClientArea/...`, `CWindowIconic::On*`, `CSecondaryWindowRepresentation::OnRepresentationUpdated/OnMarginsOrSizeUpdated/OnEligibleOwnedWindowAddedOrRemoved`, `CWindowSnapshot::Create`, `CWindowIconic::Create`, `CResource::Create/Send`, `CDesktopManager::AdjustDesktopWindowSize`, `CIconicBitmapRegistry::IconicRepresentationDestroyed`, `CWindowList::FindWindowDataByHwnd`, `MilResource_ReleaseOnChannel`, `PixelAligningFactor`, `ContainsRect`, `GetSystemMetrics`, `GetWindowPlacement`, `MonitorFromRect`, `GetMonitorInfoW`, `GetWindowMDIOwner`, `SetLastError/GetLastError`.

## Layer 6 additions
- `+0x118` `m_pIconicBitmap`: the app's iconic thumbnail bitmap, owned by `CIconicBitmapRegistry`.
- `+0x1D2` bits 0x08 / 0x10 / 0x20: iconic display frame, request pending, request expired (see
  `CIconicBitmapRegistry.md`). `+0x1D3` bit 0x40: set when Aero Peek is about to restore a minimized window; the
  restore is then not animated (`CTopLevelWindow3D::OnWindowStyleUpdated`).
- `CWindowRepresentation::GetRepresentationWindowData` (0x7FF72FAD61C) forwards to
  `GetRepresentationWindowData(type)`.

## Re-implementation notes
- Byte offsets above are authoritative; `CWindowList` and `CThumbnailData` depend on `+0x00/+0x08` (list), `+0x18` (back pointer), `+0x20`, `+0x28`, `+0x30`, `+0x120`, `+0x128`, `+0x168`, `+0x188`, `+0x1A8`, `+0x1B0` directly.
- The four DynArrays must use the `DynArrayImpl<0>` layout (data pointer at +0, cap at +0x14, count at +0x18). `CWindowData` never resizes them except through `DynArrayImpl<0>::AddMultipleAndSet`.
- `NotifyRepresentationChanged` copies the SWR list before iterating; keep the copy (callbacks may remove SWRs).
- Keep the flag bit positions exactly; several other classes test them directly.
- Title buffer: store as a heap or inline WCHAR buffer; `ImmediateDestroyWindow` frees only when `+0x10 != this+0x1E0`.
- `EstablishPixelAlignedScale` needs the two DPI doubles from `CDesktopManager` (`desk+0x290`, `desk+0x298`).
- `CWindowData` does not own its `IDwmWindow`; the back pointer must be cleared (vt+0) before destruction.

## Open questions
None open.

Resolved:
1. ~~`ShouldBeIncludedInOwnerSWR` return value~~ resolved (asm 0x7FF72FAB7AC): returns `ContainsRect(owner->+0x30, this->+0x30)` when all the early checks pass, else 0. Exactly: `visible && (style & WS_CAPTION) != WS_CAPTION && !(exstyle & WS_EX_TOOLWINDOW) && +0x20 != NULL && owner (+0x1A8) != NULL && ContainsRect(...)`.
2. ~~`GetIdealWindowRepresentation` fallback~~ resolved (asm 0x7FF72FAD474): `out = {this, 0}`; if `(+0x1D1 & 2) && !forceLive` → type 3; if still 0 → `this->GetIdealWindowRepresentationType()`; if still 0 and `!forceLive` → the first owned child (`+0x1B0[0..+0x1C8)`) with a non-zero ideal type sets type and `out.data = child`; if still 0 → 3 (this applies with `forceLive` too); finally, if `forceLive && type == 3` → 1. So the default-3 case keeps `out.data = this`, and with `forceLive` the result is always type 1 or 2 on `this`.
3. ~~`+0x70` population~~ resolved: `IDwmWindow::GetClientNode(channel, &wd->+0x70)` (vt+0xF0) in `CWindowList::CreateSprite`. It is the window's client node, not a sprite resource.
4. ~~NULL owner in `UpdateOwnerLists`~~ resolved: can't happen. The owner pointer `+0x1A8` is written only by `CWindowList::SetOwner` (and zeroed by the ctor). `SetOwner` calls `UpdateOwnerLists(this, false)`, which clears `+0x1D2 bit1`, *before* replacing a non-NULL owner, so `bit1` is never set while the owner is NULL. Destroying an owner first calls `SetOwner(child, NULL)` for each owned window (`ImmediateDestroyWindow`, 0x7FF72FBFE7B), so no child keeps a dangling owner pointer. Keep that ordering.
5. ~~Getter-derived field meanings~~ resolved from dwmredir's symbols (see "IDwmWindow"). `+0x60` is the DPI-scaled border thickness; the remaining unknowns are `+0x94/+0x98` (pixel-aligned scales).
6. ~~`GetWindowRestoreRect`'s `-2003304445`~~ resolved: `0x88980003`, udwm's generic "Win32/GDI call failed but `GetLastError()` gave no failure code" HRESULT. It's the same value used as the fallback in `CDesktopManager::RegisterHotkeys` and returned by `CheckGUIHandleQuota` (see `Globals.md`). The symbolic MIL name is not in the binary.
7. ~~`ClearSnapshot` second bool~~ resolved (asm 0x7FF72FA21C0): it is read, but only in a redundant test (`if (b2 && snapshot == NULL) skip release`) on a path where the snapshot is already known to be non-NULL. So it has no effect, and the snapshot is always released. Keep the parameter for signature compatibility.
