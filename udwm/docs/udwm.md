# uDWM.dll architecture (Windows 7, x64)

Cross-class reference. Per-class detail lives in `docs/<Class>.md`; free functions and globals in
`docs/Globals.md`. Addresses use the IDA image base (`0x7FF72FA0000`). Pseudocode and disassembly are in
`../shared/dll/udwm/export/classes/` and `../shared/dll/udwm/export/disasm/`. "(guess)" marks inference without a confirming name.

Original source tree (from assert strings): `d:\w7rtm\windows\dwm\dwm\udwm\` (`windowlist.cpp`, `magnifier.cpp`, …).
The `line` argument of every `MilInstrumentationCheckHR(flags, list, n, hr, line)` call is the original source line,
so it doubles as a stable error ID.

---

## 1. Where udwm sits

```
dwm.exe ──(ordinals 101/102/103)──► uDWM.dll ──MIL channel commands──► dwmcore.dll (composition engine)
   ▲                                   │  ▲
   │                                   │  └── IDwmWindow / IDwmRedirectionClient callbacks
   └── StartupInfo / CompositionInfo   └────► dwmredir.dll (redirection manager: windows, sprites, surfaces)
```

- **dwm.exe** loads udwm and calls three ordinal-only exports (`src/udwm.def`):
  - 101 `HRESULT DwmClientStartup(const StartupInfo*, CompositionInfo*)`
  - 102 `HRESULT DwmClientNotifyRedirectionShutdown()`
  - 103 `HRESULT DwmClientShutdown()`
  All three hold `CDesktopManager::s_csDwmInstance`. Startup creates the singleton `CDesktopManager` into `g_pdmInstance`.
- **dwmredir.dll** owns the window/sprite objects (`IDwmWindow`) and the redirection manager (`IDwmRedirectionManager`).
  It calls *into* udwm through the `CWindowList` object, which implements both the window-notification sink and
  `IDwmRedirectionClient`.
- **dwmcore.dll** is the MIL composition engine. udwm never calls it with objects, only with **resource handles and
  command packets** on a `MIL_CHANNEL` (section 5).

## 2. Startup, shutdown, DLL lifetime

**DLL attach** (`_DllMainStartup`, custom entry point): `AvCreateProcessHeap` (creates `WPF::g_pProcessHeap`) →
CRT init (`_xi_` initialisers: `s_csDwmInstance` InitializeCriticalSection + atexit, `CWindowIconic::s_rgpBitmapPendingImages`,
`CTopLevelWindow::s_rgpwfWindowFrames`, `g_DwmWinSqmInstance`) → `DllMain` (`g_hInstance`, `DisableThreadLibraryCalls`,
ETW register). Detach is skipped on process termination; otherwise it reverses the steps (atexit drain, ETW unregister,
`AvDestroyProcessHeap`).

**`DwmClientStartup`**:
1. Enter `s_csDwmInstance`.
2. `IsFeatureEnabled(3)` (SL policy `…-Core-CompositionAllowed`), else return `HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)`.
3. `DwmVersionCheck(0x1EB79ED4)`.
4. `CDesktopManager::Create`. It isn't re-entrancy guarded: a second call would leak the first instance (`/src`
   refuses a second start, §16.10).

**`CDesktopManager::Create`** allocates 0x380 bytes. The ctor sets colorization defaults, the animation tuning floats
(`+0x354..+0x378`), `s_pDesktopManagerInstance = this`, and calls `UpdateWindowShadows()`. Then **`Initialize`** runs, in order:
1. Copy the startup fields (flags → +0x318/+0x31C, max texture size → +0x48/+0x4C, +0x350, connection → +0x30).
2. `CWindowList` (0x1E0) → +0x2A0.
3. `SetPriorityClass(HIGH_PRIORITY_CLASS)`.
4. `SPI_GETANIMATION` → `+0x1A m_bMinAnimateEnabled`.
5. `DwmRedirectionManagerInitialize(ci, windowList, si->callback, &+0x38)`.
6. `MilConnection_CreateChannel(&+0x20)`, `GetMarshalType(&+0x28)`, `DwmRedirectionManagerSetClientChannel`.
7. `CGlyphCache` (0xA8) → +0x68.
8. `CIconicBitmapRegistry` (0x70) → +0x70.
9. DPI scale → +0x290/+0x298.
10. `WICCreateImagingFactory_Proxy(0x236, &+0x80)`.
11. `CFlip3D` (0x300) → +0x2A8.
12. `UpdateSettings(…)` (metrics, theme, colorization).
13. `CLivePreview` (0x1A0) → +0x2C8.
14. `CreateRenderTargetAndRootVisual` (roots +0x50 / +0x60, magnifier +0x58).
15. Event thread (`DwmEventThreadProc`) → +0x338, waiting until it signals ready.

**Shutdown**: `DwmClientNotifyRedirectionShutdown` → `NotifyRedirectionShutdown`. It sets `+0x15 = 1` (no NULL check on
`g_pdmInstance`), disables the render target, destroys the desktop replacement, posts `WM_QUIT` to the event thread,
then drops the lock while it waits for the thread. Then `DwmClientShutdown` → `Release(g_pdmInstance)`.

## 3. Threads and locking

- Two threads touch udwm: dwm.exe's thread (exports + every `IDwmWindow`/redirection callback into `CWindowList`) and
  udwm's own **event thread**. Every entry point takes `CDesktopManager::s_csDwmInstance`, a plain `CRITICAL_SECTION`.
  It's recursive, and nested acquisition is relied on.
- Reference counts are **not atomic** (`CBaseObject`), so everything relies on that lock.
- Event thread: creates a waitable timer, registers the hotkeys (Win+Tab = id 0, Win+Shift+Tab = 1, Win+Ctrl+Tab = 2
  sticky) and the hook-window classes `Flip3D` / `LivePreview`, then loops on `MsgWaitForMultipleObjectsEx`.
  - While anything animates (`CheckForActiveAnimations() || desk+0x1B` iconic requests pending) a **10 ms periodic timer**
    drives `ProcessAnimationTick`. When that stops, the loop cancels the timer, goes round once without waiting, and
    then waits for messages only (no handles). A tick that advanced the clock (`*pfDirty`) runs `UpdateSceneImpl`.
  - `CheckForActiveAnimations` is "visuals registered and no round trip pending". `UpdateSceneImpl` sends a round
    trip (`MILCMD` 3 with a counter) when visuals are registered but the animations are idle; the reply
    (`ProcessBackChannelMessage` type 8) calls `PostStartAnimations`, which clears the pending flag and wakes the
    thread with `WM_USER`.
  - A failure in the thread raises exception `0x8898009F` with the HRESULT as its argument.
  - Thread messages: `WM_USER` wake, `+1` toggle Flip3D, `+2` (un)register hotkeys, `+3` `SwitchToThisWindow`,
    `+5` activate live preview. `WM_HOTKEY` → `StartFlip3D(sticky = id == 2)`.

## 4. Object model and runtime conventions

- **`CBaseObject`** (0x10): vptr, `DWORD m_cRef` (starts at 1). `Release` calls `vtbl[0](this, 1)` (deleting destructor) at
  zero. All factories follow the same pattern: `p = g_pProcessHeap->AllocClear(size)` → ctor → `Initialize(…)`; on success
  `*out = p` (the +1 is handed out), on failure `Release(p)`. Zeroed allocation is relied on: several ctors leave
  pointers uninitialized.
- **Heap**: `WPF::g_pProcessHeap` (`ProcessHeapImpl` over `GetProcessHeap()`): `+0x08 Alloc`, `+0x10 AllocClear`,
  `+0x18 Realloc(void**, cb)`, `+0x20 Free`. Never mix with CRT `free`. Hex-Rays prints these as decimal `+8/+16/+24/+32`.
- **`DynArrayImpl<0>`** (0x20): `data, inlineBuf, inlineCap, capacity, count`. The element size is a per-call argument; the
  inline buffer is NULL everywhere. Used for every object list (8-byte elements, AddRef'd by the owner).
- **Render instructions** derive from an abstract `CRenderDataInstruction : CBaseObject` (the name comes from the mangled
  `CVisual::AddInstruction(CRenderDataInstruction *)`). Its vtable is {deleting dtor, `GetInstructionSize(int*)`,
  `WriteInstruction(void*, const CVisual*)`}; the abstract class has no vtable of its own in the binary (no constructor
  writes one), so each instruction's vtable looks as if it derived from `CBaseObject` directly.
- **Linker/optimizer artifacts** (also in CLAUDE.md):
  - **Merged duplicates**: one vtable `0x7FF72FE3188` (named `CTimeline<unsigned int>::vftable`) serves
    `CBaseObject`, `CTimelineBase` and all `CTimeline<T>`. Many PDB names point at merged code (e.g. `CVisual` slot 4).
  - **Values surviving calls in registers**: values live across calls in registers the standard calling convention
    treats as clobbered. Hex-Rays then shows "uninitialized" variables, which is the single biggest source of
    decompiler errors in this binary.
  - **Caller specialization**: a parameter can be ignored because the only caller passes a constant:
    `SetSolidFill` colour, `CBitmapSource::Create` margins/source, `D3DXVec3TransformCoordArray` counts,
    `HrMalloc` element size, `PostStartOrStopFlip3D` bool.
  - **Pooled constant**: `CLivePreview::ms_opacityGlassSheet` (`0x7FF72FE2888`) is the shared pooled `1.0f`.
- **Error codes**: `0x88980003` (decimal `-2003304445`) is the "Win32/GDI call failed but `GetLastError()` gave no
  failure code" HRESULT. `CheckGUIHandleQuota` turns it into `E_OUTOFMEMORY` when the process is near
  `GDIProcessHandleQuota`. `0x88980403` (decimal `-2003303421`) is a separate code used by the magnifier for bad
  sizes and replies. HRESULTs used: `E_HANDLE`, `E_INVALIDARG`, `E_OUTOFMEMORY`, `ERROR_ARITHMETIC_OVERFLOW`, `E_ABORT`,
  `E_NOTIMPL`.

## 5. The MIL channel and resources

**`CResource`** (0x20): `CBaseObject` + `MIL_CHANNEL* +0x10` + `UINT handle +0x18`.
- `Create(type, ch, &out)` → `MilResource_CreateOrAddRefOnChannel(ch, type, &handle)`.
- `WrapExistingResource` uses type 0 + an existing handle (adds a reference).
- The dtor calls `MilResource_ReleaseOnChannel(ch, handle, NULL)` unconditionally, even for handle 0.

**Command format**: `DWORD opcode, DWORD targetHandle, payload…`. `CResource::Send` stamps word 1 with the handle (so
the `v[1] = 0` in pseudocode is a placeholder) and calls `MilResource_SendCommand(cmd, cb, ch)`. Large commands use
`MilChannel_BeginCommand(ch, hdr, cbHdr, cbPayload)` → `AppendCommandData…` → `EndCommand`. Synchronous calls
(magnifier capture) use `MilChannel_SendSyncCommand` / `FreeSyncCommandReplay`. `MilChannel_CommitChannel` ends a frame.

**Opcodes**: the meanings come from dwmcore's dispatcher, `CComposition::ProcessCommandBatch` (dwmcore 0x7FF4E0DAA88, SP1
build), which maps each opcode to a named handler. Every opcode RTM udwm sends lines up with it, so the numbering is
unchanged since RTM. udwm's payload layouts are in the class docs.

| Op | dwmcore handler / command | Sent by udwm as |
|---|---|---|
| 1–4 | transport: sync flush, destroy resources on channel, **round-trip request** (3), async flush | 3 `{3, id}` from `CDesktopManager::SendRoundTripRequest` |
| 5–8 | partition: register for notifications, set MM task, set memory priority, **set tuning scheme** (8) | 8 `{8, scheme=1, enable}` from `CTopLevelWindow3D::SetHighSchedulerPriority` |
| 9 | channel: request tier (capability query; dwm.exe uses it) | |
| 10 / 11 / 12 | channel: create resource / delete resource / duplicate handle | sent by `MilResource_CreateOrAddRefOnChannel` / `ReleaseOnChannel` |
| 13–16 | bitmap: source / pixels / compressed pixels / compressed source | `CBitmapSource` (14, 15, 16) |
| 17, 18 | double resource update | 18 (opacity and other scalars) |
| 19, 20, 22 | point resource update | 19 (glass colours) |
| 21 | rect resource update | viewport rect |
| 23 | 3×2 matrix resource update | |
| 24 | colour transform resource update (5×5 float) | `CVisual::SetColorTransform` |
| 25 | render data update (instruction stream) | `CVisual::UpdateRenderData` |
| 26 | tile brush: set source modifications | |
| 27 | render target: set flags | |
| 28 / 29 / 30 / 31 / 32 | visual: set offset / transform / clip / **alpha** / render options | `CVisual` |
| 33 | visual: `SETCONTENT` (bind render data) | `CVisual::UpdateRenderData` |
| 34 / 35 / 36 | visual: `REMOVEALLCHILDREN` / `REMOVECHILD` / `INSERTCHILDAT(child, index)` | `VisualCollection` (35 is remove only) |
| 37 | visual: set colour transform | |
| 38 / 39 | visual: add / remove render parameter | 38 contextualized opacity parameter |
| 40 / 41 / 42 | visual: set contextualized opacity / colour-transform root / render for capture | |
| 43–64 | window node (redirected window content): create, detach, flush DX, **set bounds** (46), add dirty region, update sprite handle, notify DX update, **set sprite image** (50), set DX image, set logical surface image, set sprite clip, set DX clip, set source modifications, set alpha margins, compose once, copy compositor-owned resources, **set maximized clip margins** (59), notify vis-rgn, set DX alpha, set DX flip-model surface, protect content, notify DX immediate update | 46, 50 (`CTopLevelWindow`), 59 (`CClientArea`) |
| 65 | visual group update | magnifier filter list |
| 66 | create HWND render target | desktop render target |
| 67 / 68 | target: update window settings / recreate display set | |
| 69 | target: **set root** (visual) | binds the colour-root visual to the desktop RT |
| 70 | target: **set clear colour** (`MilColorF`) | `{70, h, 0, 0, 0, 1.0f}` = opaque black, sent by the full-screen magnifier |
| 71 / 73 | target: invalidate / capture bits | |
| 74 / 75 | meta-bitmap render target: capture bits / create | magnifier |
| 76 / 77 / 78 / 80 | off-screen target: set transform / colour transform / update / filter list | magnifier |
| 79 | partition: variable payload | |
| 82 / 83 | glyph cache: add / remove bitmaps | `CGlyphCache` |
| 84 / 85 / 86 | glyph run: create / add realization / remove realization | `CText` |
| 87–100 | flip chain and DX flip-model surface (DX redirection) | |
| 101 | sprite: notify dirty | |
| 102 | mesh geometry 2D: set constant opacity | `CMeshImage` |
| 103 | cached visual image: freeze | |
| 104–121 | not top-level commands: record types inside the render-data stream of opcode 25 (105 glass, 106 mesh 2D, 107 occlusion rect, 108 visual tree, 109 rectangle, 111 geometry, 112 image, 114 text, 115 scene 3D, 119 push transform, 120 pop) | instruction classes |
| 122–127 | Scene3D, matrix camera, Model3D group, ambient light, geometry model 3D, mesh geometry 3D updates | Flip3D, `CTopLevelWindow3D`, SWR |
| 128 / 129 | mesh geometry 2D update / geometry 2D group update | `CMeshImage` / mesh list |
| 130 / 131 | matrix transform 3D / **cached visual image** update | SWR |
| 132–135 | transform group / translate / scale / **matrix transform** (2×3) update | 135 from `CVisual`, `CText` |
| 136 / 137 / 138 | rectangle / combined / path geometry update | `ResourceHelper`, `UpdateGeometryFromRegionData` |
| 139 / 140 / 141 | solid colour / linear gradient / image brush update | brushes |

OpenDWM's own opcodes (`0x4F00`–`0x4FFF`; dwmcore `docs/dwmcore.md` §5) that udwm sends: `0x4F26`/`0x4F27` a visual
into or out of an application's DirectComposition tree (`CThumbnailData`, `CVirtualDesktopThumbnail`), `0x4F43` the
magnifier's slicer (`CMagnifier`), `0x4F4F` a transition's snapshot (`CSecondaryWindowRepresentation.md`), and, off
Windows 7, `0x4F79` `COMPOSITION_SETBACKDROPGLASS` (no resource): the glass DirectComposition's acrylic draws, as an
accent's state 3 without its environment map (`CDesktopManager::UpdateBackdropGlass`, `../../docs/accent-plan.md` §9).

`MILCMD_LINEARGRADIENTBRUSH` (140, 0x54-byte header, then `GradientStopsSize` bytes of 24-byte stops
`{double offset; MilColorF color}`):

| Off | Field |
|---|---|
| +0x08 | double opacity |
| +0x10 / +0x20 | start / end point (`MilPoint2D`) |
| +0x30..+0x38 | three resource handles (opacity animation, transform, relative transform) |
| +0x3C | colour interpolation mode |
| +0x40 | mapping mode |
| +0x44 | spread method |
| +0x48 | `GradientStopsSize` |
| +0x4C / +0x50 | start / end point animation handles |

Field names follow WPF's identical milcore layout; dwmcore 0x7FF4E14ED6C confirms the offsets.

`MILCMD_IMAGEBRUSH` (141, 0x94 bytes) and `MILCMD_SOLIDCOLORBRUSH` (139, 0x30 bytes) also match WPF's milcore layouts
field for field; every udwm writer (`CBitmapSource::CreateOrUpdateImageBrush`, `CDrawNineGridInstruction::Initialize`,
`CCachedVisualImageBrushResource`, `CRectangleInstruction::SetSolidFill`) fills the offsets consistently with these names
(names from WPF, guess; offsets from the code):

| Off | `MILCMD_IMAGEBRUSH` (141) | udwm values |
|---|---|---|
| +0x08 | double Opacity | 1.0 |
| +0x10 | `MilPointAndSizeD` Viewport | (0, 0, 1, 1) relative, or 0 with a viewport resource |
| +0x30 | `MilPointAndSizeD` Viewbox | source rect in pixels (absolute), or (0, 0, 1, 1) relative |
| +0x50 / +0x58 | double CacheInvalidationThresholdMinimum / Maximum | 0 |
| +0x60 | hOpacityAnimations | optional double resource |
| +0x64 / +0x68 | hTransform / hRelativeTransform | 0 |
| +0x6C | ViewportUnits (0 absolute, 1 relative to the bounding box) | 1 unless a viewport resource is given |
| +0x70 | ViewboxUnits | 0 with a source clip, else 1 |
| +0x74 / +0x78 | hViewportAnimations / hViewboxAnimations | optional rect resource / 0 |
| +0x7C | Stretch | 1 (Fill) |
| +0x80 | TileMode | 0 |
| +0x84 / +0x88 | AlignmentX / AlignmentY | 1 (center) |
| +0x8C | CachingHint | 0 |
| +0x90 | hImageSource | the bitmap source |

`MILCMD_SOLIDCOLORBRUSH` (139): `+0x08` double Opacity, `+0x10` `MilColorF` Color, `+0x20` hOpacityAnimations, `+0x24`
hTransform, `+0x28` hRelativeTransform, `+0x2C` hColorAnimations. The resource `CRectangleInstruction` stores at `+0x10`
and sends at `+0x20` is therefore the brush's opacity animation (CFlip3D passes the double resource it animates).

Command structs are 4-byte packed: `MILCMD_RECTANGLEGEOMETRY` (136) is 0x2C bytes, `{op, h, MilPointAndSizeD, DWORD 0}`.
`MilChannel_GetMarshalType` (`desk+0x28`) is compared with 2 only; with WPF's names (guess) that is `CrossThread`, the
in-process render thread, where pointers such as an `IWICStream` can be passed in a command (`CBitmapSource`).

**Resource types** (`MIL_RESOURCE_TYPE` passed to `CResource::Create`). Names come from dwmcore's `*::IsOfType`
overrides; types udwm uses are marked with ●:

| Type | dwmcore class | Type | dwmcore class |
|---|---|---|---|
| 1 ● | Scene3D | 0x1D ● | colour value (`D3DCOLORVALUE`) |
| 3 ● | MatrixCamera | 0x1E | point value |
| 5 ● | Model3DGroup (Flip3D/SWR model list) | 0x1F ● | rect value (`MilPointAndSizeD`, viewports) |
| 7 ● | AmbientLight | 0x20 ● | size value (`MilSizeD`, viewbox) |
| 8 ● | GeometryModel3D (one window quad) | 0x21 | 3×2 matrix value |
| 0x0A ● | MeshGeometry3D | 0x22 ● | colour transform value |
| 0x0C ● | MeshGeometry2D | 0x23 ● | off-screen render target (magnifier) |
| 0x0D ● | Geometry2DGroup (mesh list) | 0x24 | image source |
| 0x10 ● | MatrixTransform3D | 0x25 ● | CachedVisualImage |
| 0x11 ● | glyph cache | 0x27 / 0x28 / 0x29 | transform group / translate / scale |
| 0x12 ● | Visual | 0x2A ● | MatrixTransform (2×3) |
| 0x13 ● | WindowNode (redirected window content) | 0x2C / 0x2D / 0x2E ● | rectangle / combined / path geometry |
| 0x14 ● | glyph run | 0x30 ● | SolidColorBrush |
| 0x15 ● | render data | 0x32 ● | LinearGradientBrush |
| 0x17 / 0x18 | render target / HWND render target | 0x33 | TileBrush |
| 0x19 ● | desktop render target (created by udwm; no `IsOfType` match found) | 0x34 ● | ImageBrush |
| 0x1A | window render target | 0x35 ● | VisualGroup (magnifier filter list) |
| 0x1C ● | double value | 0x36 ● | bitmap |

Path geometry (opcode 138) is WPF's `MilPathGeometry` serialization. Each region rect is one closed figure
`(L,T) → (R,T) → (R,B) → (L,B)` (start point in the figure header, then a 3-point PolyLine).

## 6. The visual tree

**`CVisual`** (0xE0) is the udwm-side mirror of a dwmcore visual: resource at `+0x10`, parent `+0x18`, children
`VisualCollection` `+0x20`, dirty word `+0x50`, flags `+0x54`, offset `+0x68`, size `+0x70`, insets `+0x78` (MARGINS,
`0x7FFFFFFF` = unset), opacity `+0xA0` (double), hit tag `+0xA8`, render options `+0xAC..+0xBF`, instruction list `+0xC0`.

Inheritance (full tree in `CVisual.md`):

```
CVisual ─┬─ CCanvas ── CMesh2DVisual (0x108) ─┬─ CTopLevelMesh2DVisual (0x110)
         │                                     ├─ CAnimatedGlassSheet
         │                                     └─ CButton (0x180)
         ├─ CTopLevelWindow (0x2E0)    ├─ CClientArea    ├─ CText (0x190)    ├─ CImage
         ├─ CLivePreview (0x1A0)       ├─ CFlip3D (0x300) ├─ CRippleEffect   
         ├─ CThumbnailVisual  (+ ISecondaryWindowRepresentationChangedListener at +0xE0)
         └─ CTopLevelWindow3D (+ same listener)
CMeshImage ── CMeshButton   (mesh parts owned by CMesh2DVisual, not visuals)
```

**Dirty/validate model**: `SetDirtyFlags(bits)` ORs into `+0x50` and marks ancestors with bit 0x01 (descendant dirty).
`RenderRecursive` does three things per visual:
1. vslot 3 `ValidateVisual` if any own bit is set. The base processes 0x02 layout, 0x04 render data, 0x08 offset,
   0x10 transform, 0x20 opacity and 0x40 render options, in that order.
2. Children, if 0x01 is set.
3. vslot 4 `ValidateVisualPostSubgraph` (PDB-named `OnGlobalTimeUpdated`).

Bits ≥ 0x80 are class-specific. `CTopLevelWindow`'s map is in its doc: each `IDwmWindow` change → one bit.

**Render data**: each instruction implements `GetInstructionSize(&pcb)` (slot 1) and `WriteInstruction(buf, visual)`
(slot 2). `CVisual::UpdateRenderData`:
1. Sums `pcb + 4` over the instructions.
2. `Alloc`s the stream (not zeroed, so unwritten pads go out as uninitialized heap bytes; zero them in `/src`).
3. Writes `[size][cmd][payload]` records.
4. Sends opcode 25 to the render-data resource (type 0x15), bound once with opcode 33.

**Roots**: `CDesktopManager+0x50` colour-root visual (z-buffer off, colour-transform root; the full-screen magnifier scales
it). `+0x60` scene root: the only visual `UpdateSceneImpl` renders. Window visuals, Flip3D, live preview and the desktop
replacement are children of it. Child index 0 is the bottom; `InsertChildAfter(ref)` places the new child above `ref`.

## 7. Windows: CWindowList, IDwmWindow, CWindowData

**`CWindowList`** (0x1E0, `desk+0x2A0`) is the object dwmredir talks to.
- Its 36-slot vtable is the window-notification sink: CreateWindow, DestroyWindow, CreateSprite, DestroySprite,
  ShowHide, MoveSize, ZOrder, StyleChange, …, ParametrizedRenderingChange.
- It also carries the `IDwmRedirectionClient` entry points: `ProcessAsyncDwmMessage`, `ProcessSyncDwmMessage`,
  `ProcessBackChannelMessage`. These dispatch the `0x4000xxxx` DWMCMD codes for thumbnails, colorization, Flip3D,
  live preview, iconic bitmaps and the magnifier. The table is in `CWindowList.md`.

**`IDwmWindow`** is dwmredir's `CMilWindowContext`; one object stands for a window (HWND) and its win32k sprite
(HSPRITE). The full 40-slot vtable, with names from dwmredir's symbols, is in `CWindowData.md` ("IDwmWindow"). Key ones:
- `SetClientData`/`GetClientData` (udwm's `CWindowData*`).
- `GetSpriteHandle`, `GetWindowHandle`.
- `GetStyle`/`GetExStyle`/`GetClsStyle`.
- `IsVisible`, `IsForeground`.
- `GetClientNode(channel, &wd->+0x70)`.
- `GetClipGeometry`/`GetGDISurface`/`GetSourceModifications`.

The redirection manager (`desk+0x38`) is dwmredir's `CMilWindowManager`: `vt[0] LookupSprite(HSPRITE)`,
`vt[+8] LookupWindow(HWND)`.

**`CWindowData`** (0x218) is the per-window record:
- `+0x18` `IDwmWindow*`, `+0x28` HWND, `+0x30` window rect.
- `+0x40` client insets, `+0x50` glass margins (MARGINS order L, R, T, B).
- `+0x64/+0x68/+0x6C` style / exstyle / class style, `+0x70` client node handle.
- `+0x120` `CTopLevelWindow`, `+0x128` `CTopLevelWindow3D`, `+0x130` snapshot, `+0x138` iconic.
- `+0x140` SWR list, `+0x168/+0x188` thumbnail lists, `+0x1A8/+0x1B0` owner tree.
- `+0x1D0..+0x1D4` flag bytes.

**Window list invariant** (resolved from the disassembly):
- The circular list at `CWindowList+0x08` holds **sprite records** in z-order, **bottom to top**: `head.Flink` is
  the bottom-most window, and `CreateSprite` appends a new sprite at the tail (the top). `ZOrder(w, after)` puts `w`
  right above `after` (at the bottom for NULL), and each window visual is inserted right above the nearest visible
  window visual below it, so the scene root's child order (index 0 = bottom) matches the list. (Found in layer 4:
  the earlier "front = topmost" reading contradicts `VisualCollection::InsertRelative`, which puts a visual with
  no reference at index 0.) `ImmediateDestroySprite` is the only place that unlinks.
- `DestroySprite` is deferred: it sets `+0x1D0 |= 4` and adds the record to the table at `+0xC8`.
- `DestroyWindow` frees the record only when no sprite destroy is pending; otherwise the deferred sprite destroy frees it.
- This assumes `DestroySprite` arrives before `DestroyWindow` for a window whose sprite is live. dwmredir forwards
  the two independently (`CMilWindowManager::DestroySprite` / `NotifyChildDestroy`), so the order comes from win32k.
  `/src` unlinks defensively (self-loop after unlink, §16.15).

**Notification flow**:
1. A dwmredir call enters `CWindowList` under the lock.
2. `GetSyncedWindowData(w, lookupOnly, &wd)` finds the record, creating it unless `lookupOnly` is set.
3. `SyncWindowData` refreshes the record.
4. The change is pushed to the window's representations: `CTopLevelWindow::On*Updated`, `CTopLevelWindow3D`,
   `CWindowIconic`/`CIconicBitmapRegistry`, `CFlip3D::OnWindow*`, `CLivePreview::OnWindow*`, and SWRs via
   `CWindowData::NotifyRepresentationChanged`.
5. The next `UpdateSceneImpl` validates and renders the tree.

Maximized tracking: `CheckForMaximizedChange` keeps a table of maximized windows. `desk+0x18 = any maximized`; when it
flips, windows get `OnColorizationUpdated` plus a posted `WM_DWMWINDOWMAXIMIZEDCHANGE`.

## 8. Window frames (CTopLevelWindow)

`CTopLevelWindow` (0x2E0) builds the non-client area of one window: frame meshes (27 parts), caption text (`CText`),
icon, caption buttons (`CButton`), glass (`CDrawGlassInstruction`), client area (`CClientArea`) and clip regions.
- **Theme**: the `DWMWindow` theme class (`desk+0x328`). One process-wide atlas `s_pbsNonClientAtlas` is made with
  `CBitmapSource::CreateCompressedBitmap(theme stream 213)`, and every part is cut from it as a sub-rect bitmap.
  Eight `WindowFrame`s (0x4F0 each; normal/maximized × active/inactive, plus Flip3D variants) each hold a 27×2 part table.
- **Margins**: `m_marInflation +0x26C`, `m_marGlass +0x27C`, `m_marOutside +0x28C`, `m_marClip +0x29C` (all MARGINS).
- **Shadows**: with drop shadows off (`desk+0x12`), the alternate part set is used and shadow parts 23..26 are skipped.
- **Clones**: `CloneVisualTree` makes a "deferred" TLW (`Initialize(channel, true)`). `CloneVisualTreeForLivePreview`
  marks parts with `CVisual+0x54 & 8` to exclude them and sets `CTopLevelMesh2DVisual+0x108` during the clone.
  Both flags are cleared only on success.
- Undocumented USER32 used: `SetWindowRgnEx(HWND, HRGN, BOOL)` (runtime binding 7600–15062; build 15063+ answers the hit tests of dwmcore's Master Input Thread in `src/platform/MitHitTest.cpp`, §20), `UpdateWindowTransform(HWND, const D2DMatrix*, BOOL)` (runtime binding 7600–10240).

## 9. Representations of a window elsewhere

`WindowRepresentationType`: 0 none, 1 live (the TLW), 2 snapshot (`CWindowSnapshot`, a frozen `CloneVisualTree`),
3 iconic (`CWindowIconic`: app-supplied bitmap, icon or spinner).
`CWindowData::GetIdealWindowRepresentation(forceLive)` picks one (see `CWindowData.md` for the exact rules).

- **`CSecondaryWindowRepresentation`** (SWR) draws a window somewhere else (thumbnails, Flip3D, peek) **by reference**.
  Its root gets a `CDrawVisualTreeInstruction` of the source window's content visual. In 3D mode it uses five nine-grid
  parts with image brushes of the source visual: edges from the outside margins (outer) and the glass margins (inner,
  only when the client area comes from a GDI surface).
- Dirty changes are reported to an `ISecondaryWindowRepresentationChangedListener`, implemented by `CThumbnailVisual`,
  `CTopLevelWindow3D` and `Flip3DWindow`.
- **Thumbnails** (`DwmRegisterThumbnail`): `CThumbnailData` (0x50 generic-table element: id, dest/source `CWindowData*`,
  packed `DWM_THUMBNAIL_PROPERTIES`) → `CThumbnailVisual` (0x128) → SWR. Sizes are clamped to the max texture size
  `desk+0x48/+0x4C`.
- **Iconic bitmaps**: `CIconicBitmapRegistry` asks apps for bitmaps with `WM_DWMSENDICONICTHUMBNAIL` (0x323) /
  `WM_DWMSENDICONICLIVEPREVIEWBITMAP` (0x326).
  - Requests time out after 10 s; pending requests keep the event-thread timer running via `desk+0x1B`.
  - The budget is 8 bitmaps + RAM-dependent extra. The RAM product is 32-bit and wraps at ≥ 4 GiB, a bug in the original.
  - Received pixels are copied through WIC into a `CBitmapSource`.

## 10. Time and animation

- **Global clock** `desk+0x2F0`, a double in seconds. Each tick, `ProcessAnimationTick` adds the QPC delta, divided by 20
  when Shift is held and startup flag 0x4 is set (slow motion). Visuals registered with
  `RegisterForGlobalTimeChangeNotification` get vslot 12 `OnGlobalTimeUpdated`, which usually just sets a dirty bit.
- When idle, `UpdateSceneImpl` sends a round-trip `{3, id}` instead of animating. Replies come back through
  `OnNotifyRoundTripReply`.
- **Timelines**: `CTimelineBase` (duration +0x10, start +0x18, zero-duration flag +0x20). `CTimeline<float/uint>` is
  0x38 (start, delta, easing); `CTimeline<double>` is 0x40. Easing: 0 linear, 1 sqrt, 2 quadratic, 3 1−sqrt(1−t).
  Epsilon `1.1920929e-6`. `IsFinished` is also true before the start time.
- **Gates**:
  - `desk+0x1A` (`SPI_GETANIMATION` minimize/maximize animation setting) turns every transition into ~0.000001–0.001 s.
  - `desk+0x378` (= 10) caps concurrent window transitions.
- **Constants**:

  | Animation | Duration |
  |---|---|
  | Window show / minimize / restore (`CTopLevelWindow3D`) | 0.25 s |
  | Flip3D enter / exit | 0.25 s |
  | Flip3D rotation | 0.175 s per step, 0.75 s total |
  | Peek fade | 0.2 s (0.15 s inspector) |
  | Aero Snap sheet | 0.2 s rect, 0.1 / 0.2 s alpha |
  | Caption-button crossfade | 0.16 s |
  | Iconic spinner | 18 frames / 0.54 s |
  | 10240's transition storyboards (PORT10, §19) | the theme's (`Animations` class) |

## 11. Features

- **Aero Peek** (`CLivePreview`):
  1. Collect up to 30 windows (10 clones).
  2. For each window, clone A (glass) and clone B (normal), placed into two containers.
  3. Cross-fade: opcode 18 sends `opacity` to A and `1 − opacity` to B.

  States: `m_state` 3 = to glass, 4 = to normal; re-entering mid-fade reverses through the timeline's carry base.
  Windows of class `#32768` (menus), `SysShadow` and `tooltips_class32` are excluded. Gated by SL `LivePreviewAllowed`
  and the `EnableAeroPeek` registry value.
- **Flip3D** (`CFlip3D`, Win+Tab):
  - **Layout**: each window sits on a quadratic Bézier `A(1−t)² + 2Bt(1−t) + Ct²` (A, B, C at +0x2B4/+0x2C0/+0x2CC).
    Window sizes are normalized to the work area and then scaled by a second Bézier `D = (1, 0.85, 0.75)`.
  - **Camera**: yaw 25°, pitch 5°, roll 3.5°.
  - **Scene**: opcodes 122–125.
  - **Accessibility**: `CFlip3DAccessible` (IAccessible, list/listitem roles).
  - Gated by SL `Flip3dAllowed` and startup flag `0x8`.
- **Aero Snap transition** (`CWindowArrangementTransition`, owned by `CWindowList+0x1D0`): a `CAnimatedGlassSheet`
  (12-part glass frame cut from frame parts 15..26) under the window, plus a `CRippleEffect` (12-frame flip-book).
- **Magnifier** (`CMagnifierControl` `desk+0x58`, `CMagnifier`, `CFullScreenMagnifier`): driven by DWMCMD
  `0x40000047..0x4000004F`. Full-screen magnification transforms the colour-root visual.

## 12. Glass colorization

- **Parameters**: `CGlassColorizationParameters` (28 B at `desk+0x2D0`). Values come from
  `HKCU\Software\Microsoft\Windows\DWM` (`ColorizationColor`, `…Afterglow`, `…ColorBalance`, `…AfterglowBalance`,
  `…BlurBalance`, `…GlassReflectionIntensity`, `…OpaqueBlend`; plus `ColorizationMaxPowerOpaqueBlend` and the policy
  values `DefaultColorizationColor{Alpha,Red,Green,Blue}`).
- **Defaults**: `0xFF409EFE`, 27 / 0 / 73 / 50.
- **Per-window effective colour**: `GetEffectiveGlassColorizationParameters` picks a colour slot. Maximized windows use
  `+0x2C0`, and opaque mode is selected when the SKU lacks `TransparencyAllowed`. Then `AdjustWindowColorization`
  blends toward ColorizationColor with weight `ColorBalance/100 × frameFactor`.
- **GPU side**: five resources (2 scRGB colours, 3 balances) in `CGlassColorizationResources`, consumed by
  `CDrawGlassInstruction` (opcode 105).
- **API colour**: `DwmpCalculateColorizationColor` (Rec.709 luma) feeds the broadcast of `WM_DWMCOLORIZATIONCOLORCHANGED`.

## 13. Text and bitmaps

- **Text**:
  - `CGlyphGen` renders with GDI at 6× horizontal supersampling into a 1-bpp DIB.
  - Bits are reversed per byte, then sent to the dwmcore glyph cache (opcodes 82–85).
  - Fast-path face names: `Meiryo`, `Segoe UI`.
  - `CText` emits `[PushTransform] Text [Pop]`. The caption glow is a `CMeshImage` clipped against the TLW's outside
    margins (`CText+0x188`).
- **Bitmaps**: `CBitmapSource` (0x60; size +0x18, nine-grid margins +0x20, outsets +0x30, source clip +0x50 with
  `0x80000000` = unset).
  - Every source goes through WIC (`IWICImagingFactory` at `desk+0x80`), is forced to 96 DPI, and is pushed with
    `MilResource_SendCommandBitmapSource`.
  - Atlas sub-images are clipped views of `s_pbsNonClientAtlas`.

## 14. CDesktopManager map (most-used fields)

Full table in `CDesktopManager.md`.

| Off | Field |
|---|---|
| +0x12 | `bool m_fDropShadow` |
| +0x13 / +0x14 / +0x15 | animations active / round trip pending / redirection shutting down |
| +0x18 | any window maximized |
| +0x1A | min-animate enabled |
| +0x1B | iconic requests pending |
| +0x1C | running window animations |
| +0x20 | `MIL_CHANNEL*` |
| +0x28 | marshal type / scheduler mode |
| +0x30 | MIL connection |
| +0x38 | `IDwmRedirectionManager*` |
| +0x40 | desktop render target |
| +0x48 / +0x4C | max texture size |
| +0x50 / +0x58 / +0x60 | colour root / magnifier control / scene root |
| +0x68 | `CGlyphCache` |
| +0x70 | `CIconicBitmapRegistry` |
| +0x80 | `IWICImagingFactory` |
| +0x88 | `NONCLIENTMETRICSW` |
| +0x280 | virtual screen |
| +0x290 / +0x298 | DPI scale |
| +0x2A0 | `CWindowList` |
| +0x2A8 | `CFlip3D` |
| +0x2B0 | `CFlip3DAccessible` |
| +0x2C8 | `CLivePreview` |
| +0x2D0 | colorization params |
| +0x2F0 | global time |
| +0x2F8 | time subscribers |
| +0x318 / +0x31C | startup flags |
| +0x328 | `HTHEME` |
| +0x338 | event thread |
| +0x340 / +0x348 | Flip3D / live-preview hook HWNDs |
| +0x354..+0x378 | minimize animation tuning |

Feature gates (`IsFeatureEnabled(n)`, SL policies `Microsoft-Windows-DesktopWindowManager-Core-*`):

| n | Policy | Gates |
|---|---|---|
| 0 | TransparencyAllowed | |
| 1 | ThumbnailsAllowed | |
| 2 | AnimatedTransitionsAllowed | |
| 3 | CompositionAllowed | startup |
| 4 | LivePreviewAllowed | |
| 6 | Flip3dAllowed | |

## 15. Imports with recovered signatures

dwmcore and dwmredir export these undecorated (`extern "C"` in `src/milcore.h` and `src/dwmredir.h`), although udwm's PDB names its import thunks with C++ decorations. The dwmredir interfaces (`IDwmWindow`, `IDwmRedirectionManager`, `IDwmRedirectionClient`) are in `src/dwmredir.h`, the DWM message layouts in `src/DwmMessages.h`.

dwmcore:
- `MilChannel_BeginCommand(MIL_CHANNEL*, void* hdr, UINT cbHdr, UINT cbPayload)`
- `MilChannel_AppendCommandData(MIL_CHANNEL*, const void*, UINT)`, `MilChannel_EndCommand(MIL_CHANNEL*)`
- `MilChannel_CommitChannel(MIL_CHANNEL*)`, `MilChannel_GetMarshalType(MIL_CHANNEL*, MilMarshalType*)`
- `MilChannel_SendSyncCommand(const void*, UINT, MIL_CHANNEL*, MIL_MESSAGE* reply, UINT timeout)`
- `MilChannel_FreeSyncCommandReplay(MIL_CHANNEL*, MIL_MESSAGE*, UINT)`
- `MilConnection_CreateChannel(HMIL_CONNECTION, MIL_CHANNEL* parent, MIL_CHANNEL** out)`, `MilConnection_DestroyChannel(MIL_CHANNEL*)`
- `MilResource_CreateOrAddRefOnChannel(MIL_CHANNEL*, MIL_RESOURCE_TYPE, UINT* handle)`
- `MilResource_ReleaseOnChannel(MIL_CHANNEL*, UINT, INT* /*NULL*/)`
- `MilResource_SendCommand(const void*, UINT, MIL_CHANNEL*)`
- `MilResource_SendCommandBitmapSource(UINT handle, IMILBitmapSource*, INT, INT, MIL_CHANNEL*)` (passed 1, 1)

dwmredir:
- `DwmVersionCheck(UINT)`
- `DwmRedirectionManagerInitialize(CompositionInfo*, IDwmRedirectionClient*, int (*)(const MIL_MESSAGE*), IDwmRedirectionManager**)`
- `DwmRedirectionManagerSetClientChannel(MIL_CHANNEL*)`
- `DwmRedirectionManagerSetClientRenderTarget(MIL_CHANNEL*, UINT)`
- `DwmRedirectionManagerShutdown()`

Other: `slc!SLGetWindowsInformationDWORD`, `ntdll!WinSqmAddToStream(NULL, id, cEntries, SQM_STREAM_ENTRY*)`,
`ntdll!Rtl*GenericTable`, `WindowsCodecs!WICCreateImagingFactory_Proxy(UINT sdkVersion, IWICImagingFactory**)`,
OLEACC/OLEAUT32 for Flip3D accessibility, and the private `USER32!PaintMonitor(HMONITOR, HDC, const RECT*)` (paints
one monitor's desktop for the desktop replacement; import library from `src/import/user32private.def`). The original
delay-loads ole32, oleaut32, oleacc and comctl32.

## 16. Bugs in the original

Fix these deliberately in `/src`, and note it in the code:
1. **Drop-shadow clobber**: `SPI_GETDROPSHADOW` writes a 4-byte BOOL into the 1-byte `desk+0x12`, zeroing
   `+0x13..+0x15` on every drop-shadow settings change.
2. **Iconic budget overflow**: the `CIconicBitmapRegistry::Init` RAM product is 32-bit, so the bitmap budget is wrong
   at ≥ 4 GiB. (Fixed in layer 6.)
3. **Live-preview clone flags**: they stay set if `CloneVisualTreeForLivePreview` fails.
4. **ResourceHelper references**: `CreateRectangleGeometry` / `CreateOrUpdateDouble` release a reference they didn't take
   on a failed send.
5. ~~**Caption-button crossfade**~~ not a bug (layer 3): when the hover state flips during a live fade, mesh B is
   redrawn with the state that was fading in, so it must start from the incoming value and mesh A from the outgoing
   one. The "swap" in `CButton::RedrawVisual` is that hand-over; `/src` keeps it. (The rest of an interrupted fade then
   snaps after one frame, because the timeline is restarted with a zero duration; also kept, see `CButton.md`.)
6. **Magnifier textures**: in `CMagnifier::OnSetRenderTargetTextures`, the growth path resets the texture count to 0. (Fixed in
   layer 7: the recreated target takes the create path.)
7. **Atlas leak**: `CBitmapSource::CreateCompressedBitmap` overwrites the atlas without releasing the old one.
8. **Duplicate thumbnails**: `RegisterThumbnail` accepts duplicate ids. (Fixed in layer 6: a repeated id is E_INVALIDARG.)
   A registration that fails after the insertion leaves the record and its id behind. (Fixed 2026-12-24: it is taken back.)
9. **Telemetry timing**: `CDwmWinSqm::GetTickCountDifference` is off by one on tick wrap. (Fixed in layer 7.)
10. **Unguarded exports**: `DwmClientStartup` re-entrancy and `NotifyRedirectionShutdown` without an instance are both
    unguarded.

Found while re-implementing layer 4 (also fixed in `/src`, marked `BUG FIX (udwm.md §16.n)`):

11. **Live preview request leaks**: `CDesktopManager::PostActivateLivePreview` keeps the heap request when
    `PostThreadMessageW` fails, and `ActivateLivePreview` frees it only when `CLivePreview::Activate` succeeds.
12. **Render target pointer**: `CDesktopManager::CreateDesktopRenderTarget` releases the render target on failure but
    leaves `+0x40` set, so the next `EnableRenderTargetImpl(true)` thinks it exists.
13. **Window visual leak**: `CWindowList::ShowHide` leaks the new `CTopLevelWindow` when creating the
    `CTopLevelWindow3D` fails.
14. **Clock tick iteration**: `CDesktopManager::UpdateGlobalTime` loops over the visual count taken before the
    callbacks; a callback that unregisters would make it read a removed entry.
15. **Window list linkage**: see §7. `/src` resets unlinked entries to a self-loop, unlinks in
    `ImmediateDestroyWindow`, and unlinks before `CreateSprite` appends.

Found while re-implementing layer 6 (fixed in `/src`):

16. **SWR without a representation**: an SWR whose `Initialize` fails before its first `OnRepresentationUpdated`
    is destroyed with `m_rep = {NULL, 0}`; `CWindowData::RemoveSecondaryWindowRepresentation` dereferences it.
17. **Iconic idle list**: `CIconicBitmapRegistry` puts a window whose bitmap is gone on the idle list, never removes
    it, and uses it after the window is freed (see `CIconicBitmapRegistry.md`, Layer 6 findings).

Found while re-implementing layer 7 (fixed in `/src`):

18. **Peek region leaks**: `CLivePreview::_UpdateResourcesForMonitor(Helper)` leaks the round-rect, monitor and
    accumulated regions on its GDI failure paths.
19. **Peek iconic double release**: `CLivePreview::_SetupWindowPreview` releases the iconic representation when the
    owned windows fail, although the new entry owns it (released again by `_ClearAnimationOpaqueVisuals`); a failed
    append leaves the visual in the scene untracked.
20. **Ripple without a timeline**: `CRippleEffect::UpdateTransition` dereferences the timeline even after `Stop`
    (from `CWindowArrangementTransition::OnWindowDestroyed`) between the clock tick and the validation.
21. **Magnifier root leak**: `~CMagnifierControl` never releases its root visual (`+0x28`).

Found in the window transitions (fixed in `/src`):

22. **Transition copy 1% small**: `CTopLevelWindow3D::UpdateCameraResource` puts the projection's near plane at distance
    1, where the window rests (z = 0, eye at z = 1), and pushes the window 0.01 behind it (the view translation's z,
    `-0.0099999998`). The 3D copy is drawn at 1/1.01 of the window's size, centred, so it jumps by 1% where it hands over
    to the window's own visual: at the end of a show and the start of a close (minimize and restore too, under their
    0.85 opacity jump), most visible with `AnimationsShiftKey`. `/src` puts the near plane at 0.5 with the same field of
    view (`PerspectiveRH(0.5, 0.5, 0.5, 1000000)`) and drops the 0.01: the window at rest has its exact size, 0.5
    behind the near plane. Every transition only moves the window away from the camera. The 3D copy is still drawn
    without the window's shadow (`SWRUsage::WithoutShadow`), as in the original.
23. **Closing DX window takes the Flip3D frame**: `CWindowList::DestroySprite` snapshots a closing window with DX
    content for its close animation, then marks the record as closing (`WD0_SPRITE_DESTROY_PENDING`). The animation's
    SWR shows the snapshot, which outranks the live window. `CWindowSnapshot::Initialize` renders every snapshot as
    Flip3D shows the window: inactive, with the Flip3D frame (glass strips from theme parts 39/37/38/36 instead of
    56/33/41/1). So the frame switched where the 3D copy took over from the window, to the frame the minimize animation
    shows (it draws the snapshot taken at the minimizing notification). `/src` marks the record first, as 10240's
    `DestroySprite` (0x18002ED30) does, and `Initialize` leaves a closing window's flags alone, as 10240's (0x180006A30)
    does: the snapshot has the window's own frame. Other snapshots (minimizing windows, for Flip3D and thumbnails) keep
    the Flip3D look. GDI windows close without a snapshot and were never affected.
24. **Z-order next to a window that is out of the scene**: `CWindowList::ZOrder` takes the visual of the nearest window below
    that has one, also when that visual is not in the scene (a hidden window's). `VisualCollection::InsertRelative` then fails
    with `E_HANDLE`, and the window stays drawn at its old place although the list has it at the new one. Seen in a log of the 19041
    VM (8 times in one session; which windows is unknown). `/src` passes over visuals without a parent, and refuses a neighbour that
    is not in the list, from which the scan would not end. `CWindowList_ZOrderAboveHiddenNewSprite`.

## 17. Questions answered from dwm.exe / dwmredir.dll / dwmcore.dll

The binaries are in `../shared/dll/`. Versions: `dwm.exe` RTM; `dwmredir.dll` SP1 (contract version `0x1EB79ED4`,
same as RTM); `dwmcore.dll` SP1 GDR.
- **dwm.exe**: the `StartupInfo` (0x40 bytes) and `CompositionInfo` layouts, and the preference/policy bit names
  (`CDesktopManager.md`, "StartupInfo and CompositionInfo"; `src/udwm.h`).
- **dwmredir.dll**:
  - The full `IDwmWindow` vtable (`CWindowData.md`, "IDwmWindow") and the redirection manager's `LookupSprite` /
    `LookupWindow`.
  - The sprite/window destroy ordering isn't enforced by dwmredir; it comes from win32k. **Answered by dwmredir's layer 9** (`../dwmredir/docs/dwmredir.md` §5, rule 7): win32k's `xxxFreeWindow` (`win32k 0xFFFFF97FFF0D21B4`) tears down the layered and redirected state first (`UnsetLayeredWindow`, which calls `GreDeleteSprite` and so sends `DestroySprite`, then `UnsetRedirectedWindow`), then `GreDeleteWnd`, and sends `DwmAsyncChildDestroy` as one of its last steps, after `GreSfmWindowDestroy`. So a window's sprite is destroyed before the window, on the same thread; 36 of 36 on the tapes. At composition stop the windows get `ChildDestroy` (`DwmNotifyChildrenCreateDestroy`) with their sprites still alive, and dwmredir's `DeInitDwm` destroys those.
- **dwmcore.dll**:
  - The opcode and resource-type tables above.
  - `CreateOrAddRefOnChannel` in/out handle semantics.
  - `ReleaseOnChannel` rejects handle 0, and its third argument is an optional "deleted" flag (`CResource.md`).
  - Opcode 36 index semantics (`VisualCollection.md`) and the opcode 140 layout.

**Answered since** (by `../dwmredir`, which had `win32k.sys` and `dwmapi.dll`): the senders of the `0x4000xxxx` and `0x8000xxxx`
messages. Those dwmredir handles itself are named by their win32k and dwmapi senders (`DwmAsync*`, `DwmSync*`) in
`../dwmredir/docs/dwmredir.md` §4, with payload sizes; for the rest, which dwmredir passes to udwm, `tools/msgids.py` there finds the
sending function in `win32k`, `dwmapi` and `user32` by id. Nothing is left open here.

## 18. Theme source (PORT10, the Windows 10 port)

Not part of the original. `src/platform/ThemeSource.{h,cpp}` decides where `CDesktopManager::LoadTheme` gets the
`DWMWindow` theme (`../docs/win10-plan.md`, Phase 1). dwm.exe has its own copy (`../dwm/src/platform/ThemeSource`).

- **System backend:** `OpenThemeData(NULL, L"DWMWindow")` and `GetCurrentThemeName`, as in the original. Always used
  on Windows 7, whose uxtheme has no file loader (its ordinal 92 is `GetBufferedPaintTargetDC`).
- **File backend:** the default on audited Windows 10 builds (10240; the 19041 family). uxtheme
  ordinals 7 `GetThemeDefaults`, 92 `LoaderLoadTheme` (16 parameters) and 16 `OpenThemeDataFromFile(file, NULL,
  class, fClient = TRUE)` are bound with `GetProcAddress`, never imported. It keeps the `UXTHEMEFILE` ("thmfile", the
  two mapped sections, "end") and frees it after the last theme opened from it is closed, which in `UnloadTheme` is
  after the theme statics are gone. `m_hThemeModule` is a datafile load of the same file, so stream 213 comes from it.
- **Settings:** `ThemeBackend` (DWORD: 0/absent by OS build, 1 System, 2 File) and `ThemeFile` (REG_SZ) in
  `Software\Microsoft\Windows\DWM`, the user's handed-over key and then HKLM's. Each `LoadTheme` reads them again; an open
  theme keeps its backend until `UnloadTheme`. When winlogon hands over or takes back the user's keys, dwm.exe checks the
  theme as after a `WM_THEMECHANGED` and sends the settings change `0x4` if it is another. Default file: `<directory of the process image>\theme\aero.msstyles`, which the superbuild
  stages.
- **Ported theme:** Windows 10's loader requires an `AMAP` resource (and a matching `BCMAP` entry) that Windows 7
  themes lack. `../tools/win10/port_msstyles.py` adds them to a copy; uxtheme is never patched.
- **Imports:** the uxtheme ordinals are bound at runtime, on the audited builds only. `MapViewOfFile` and
  `UnmapViewOfFile` are static imports (since 2026-11-15; before, every function the original lacked was bound).
- **Checked:** `tools/themeprobe` dumps every `DWMWindow` value the stack reads (ints 2430/2431/2432,
  `TMT_ATLASRECT`, `TMT_SIZINGMARGINS`, `TMT_CONTENTMARGINS`, `TMT_TEXTCOLOR` over parts 0–99 and states 0–19, plus
  stream 213). The File backend on 10240 and on 19045 gives output identical to the System backend on the Windows 7
  VM: 4,669 values, and a stream of 345,499 bytes with the same hash. Host tests: `TopLevelWindowTests` `ThemeSource_*`.

## 19. Transitions (PORT10, the Windows 10 port)

Not part of the original: 10240's transition storyboards, which its shell uses for its own windows (the Action Center,
flyouts, light-dismiss overlays, the taskbar's show and hide, the virtual desktop switch, Start's search pane,
twinui's launches and arrangements). Windows 7 has none: its uxtheme has no `Animations` class, so a storyboard never
begins there. The design and every difference from 10240 are in `CTransitionScheduler.md`.

- **Messages:** win32k tags a window with a target (10240's `0x4000002B`, OpenDWM's kernel message `0x4F00001E`);
  a process begins a storyboard (OpenDWM 1.4's `0x4F00001C`, sync) and ends it (`0x4F00001D`, async), and gives the
  gutter bitmap that windows tagged with a gutter flag draw beside themselves (1.5's `0x4F000020`, #144)
  (`../../docs/protocol.md` §5, `CWindowList.md`).
- **State:** `CDesktopManager::m_pTransitions` (`CTransitionScheduler`, ten storyboard slots); per window,
  `CWindowData`'s target, rectangles, begin state and tracking bits (`+0x234` to `+0x29A`).
- **Drawing:** `CTopLevelWindow3D`'s animation type 5 draws a tracked window at its begin state while the storyboard is
  set up, then plays the theme's transforms (`platform/TransitionTheme`: 10240's uxtheme `GetThemeAnimationProperty`,
  `GetThemeAnimationTransform`, `GetThemeTimingFunction`, bound at runtime). A leaving window's snapshot is rendered
  once, when taken, through OpenDWM's command `0x4F4F` (`CSecondaryWindowRepresentation.md`, "Transition snapshots").
  The gutter is a child image of the window's `CTopLevelWindow3D` (`CTopLevelWindow3D.md`).
- **Immersive iconics** (OpenDWM 1.5, 10240's #160 and #161): an immersive window's iconic representation is the logo
  the shell draws on the app's colour, asked through the shell's notify window (`CIconicBitmapRegistry.md` and
  `CWindowIconic.md`, "Immersive windows").
- Host tests: `tests/TransitionTests.cpp`.

## 20. The MIT thread (PORT10, build 15063 and later)

Not part of the original. Windows 7 shapes a window's input to its extended frame with `SetWindowRgnEx`; from build
15063 win32k asks the DWM's Master Input Thread instead. That thread is dwmcore's (`../../dwmcore/src/platform/MitInput.h`;
on 19041-19045 in the session DWM it also hosts the system input service, `../../docs/win10-19041-plan.md` §8.5).
`src/platform/MitHitTest.{h,cpp}` keeps the frames: `CWindowList` feeds it each window's frame and caption buttons,
and its hit test answers for the ring outside a window's own rectangle (else win32k hit-tests the window itself).

- `MitHitTest::Start` (each desktop manager, not `--hosted`) attaches the hit test with dwmcore's `MilInput_Start`, and the
  front-most top-level window at a point, which dwmcore asks for where the pointer hovers (it passes a function that says
  whether a window shows something at the point; windows that do not are passed over);
  `OnInputActive`, called back once the thread takes win32k's input, builds the table.
- `MitHitTest::Stop` detaches with `MilInput_Stop`: once it returns no hit test runs, so the entries are freed safely.
- Full-screen magnifier: `CFullScreenMagnifier::UpdateSettings` gives its factor and offset to
  `MitHitTest::SetMagnification`. While they are not the identity, `GetDesktopPoint` converts win32k's magnified point to
  the desktop pixels of the table, and `SetWin32Result` answers with the magnification as the transform
  (`../../docs/magnifier-plan.md` §9). dwmcore gets the point as win32k gave it.
- The ring's input: win32k looks for the window under a mouse message again when a thread reads it, by window rectangles
  alone, and so finds the window behind the ring; a dialog's owner, on the dialog's thread, would hear it. So the input goes
  to dwm.exe's own hidden window (`StartupInfo::hwndNotify`), with one sink for all frames: the window win32k then finds is of
  another input queue, so it sets the arrow and drops the message. A left press on the caption strip or a caption button goes to the frame's window itself, after the message that
  starts win32k's loop for it (`StartFrameLoop`, which first brings the window to the front): the loop has the capture
  before the press is read, and a captured queue looks for no window (`../../docs/win10-19041-plan.md` §6, 2026-12-25).
- Holes: a window whose region, colour key or alpha leaves the point out is passed over (`FindHoles`, at most 16 windows).
  `IsWindowAt` asks win32k with `ChildWindowFromPointEx`, which sends the window nothing, and outside the client area with
  `GetWindowRgnEx`; both without `s_lock`. user32 converts no coordinate for the DWM's threads, so the point is first taken
  from the screen's pixels into the window's own rectangle.
- `CWindowList` calls `MitHitTest::MarkDirty` when a window's styles change: it may be click-through from then on.
- `EditionUpdateCursorAsync` (`DWMCMD_OPENDWM_UPDATECURSORASYNC`) calls `MilInput_RequestCursorUpdate`.
- The mouse over DirectComposition content (19041-19045): the hit test first asks dwmcore's `MilInput_HitTestMouse` about the top-level window of the front-most entry at the point (each entry keeps
  `hwndRoot`: itself, or a child window's top-level window, such as a CoreWindow's frame). An interaction there that takes the
  input answers win32k with that top-level window, a duplicate of the interaction's input sink and its visual's transform to
  the screen (routing mode 0), as 19041's own DWM does. A drag region (`DCompositionAttachMouseDragToHwnd`) takes a button
  going down only: Settings' title bar goes to `ApplicationFrameInputSinkWindow`, which moves the frame. Search's page takes
  the moves too (`../../docs/win10-19041-plan.md` §6, 2026-12-19 and 2026-12-23). Elsewhere the hit test goes on as before.
- Interactions (19041-19045): for the wheel, touch and pen it asks `MilInput_HitTestInteraction`, which names the
  interaction that takes the input (an id of dwmcore's; 0 when the input just goes to a sink's window, like the mouse). For touch and pen it always names a window: win32k starts its touch
  targeting from it, and without one no touch reaches any window (build 156 and before).
