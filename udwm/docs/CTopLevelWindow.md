# CTopLevelWindow

**Base:** `CVisual` (→ `CBaseObject`) · **Implements:** none (IDwmWindow changes arrive as `On*Updated` calls from `CWindowData`/`CWindowList`) · **Size:** 0x2E0 bytes (736) (from `CTopLevelWindow::Create` 0x7FF72FB1254, `CloneVisualTree` 0x7FF72FBEAB0: `ProcessHeap->Alloc(736)`); OpenDWM's is 0x328 (the accent's members at +0x2E0, PORT10)
**Source:** `../shared/dll/udwm/export/classes/CTopLevelWindow.c` (103 functions), `CTopLevelWindow__WindowFrame.c` (WindowFrame ctor/dtor, DPIImages ctor), `CTopLevelWindow__WindowFrame__DPIImages.c` (DPIImages ctor), `_dynamic_initializer_for__CTopLevelWindow.c` / `_dynamic_atexit_destructor_for__CTopLevelWindow.c` (static `s_rgpwfWindowFrames`).

## Purpose
`CTopLevelWindow` is the composition visual for one top-level window (or one window clone). It owns the window's non-client (NC) rendering: the glass/blur regions, the caption text, icon, the four caption buttons and the 27 NC part meshes, the environment-map image, the client-area node, and the window region. It is created by `CTopLevelWindow::Create` and stored in `CWindowData::m_pTopLevel` (`cwd+0x120`); `CWindowList::ShowHide` creates it. Clones (`CloneVisualTree`, `CloneVisualTreeForLivePreview`) back Flip3D, Aero Peek and live-preview thumbnails.

All state comes from the owning `CWindowData` (`+0x2C8`, not owned here). IDwmWindow-driven changes never touch the visual directly: each `On*Updated` method sets a bit in the CVisual dirty word (`+0x50`) through `CVisual::SetDirtyFlags`, and the next `ValidateVisual` (vtable +0x18) runs the matching `Update*` steps in a fixed order. Every `Update*` is idempotent and driven by "is this dirty?" tests, so the order in `ValidateVisual` (see Methods) is part of the contract.

The visual tree built by `Initialize`:
```
self (CTopLevelWindow, CVisual)
 └ content canvas  +0xF0           (this[30])
    ├ accent canvas +0x2E0 -- OpenDWM (PORT10): only with an accent, always the bottom child; holds the drop-shadow mesh +0x300 (bottom) and, in state 3, an env-map image +0x2E8
    ├ root mesh   +0xF8 (CTopLevelMesh2DVisual)  -- 27 part meshes, icon/title/buttons are its children
    ├ blur canvas +0x100 (inserted after content) -- glass instructions
    ├ client-blur canvas +0x108 -- client-area glass; holds env-map image +0x110
    ├ icon image  +0x220 (child of content, after the root mesh)
    └ NC root     +0x230 (canvas)
       └ NC parent +0x228 (canvas) -- client-area node (+0x1F0) and thumbnails go here
```

## Field layout
Offsets are bytes. CVisual part per `docs/CVisual.md` (sizeof 0xE0). Own fields start at +0xE0. The `this[N]` column gives the pseudocode index (`*((QWORD*)this + N)`).

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | `CTopLevelWindow::vftable` @ 0x7FF72FE2B40 (see Vtable) |
| +0x08 | DWORD | m_cRef | CBaseObject |
| +0x10 | CResource* | m_pVisualRes | CVisual: dwmcore visual resource; `Send(+0x10, ...)` for this window's commands |
| +0x18 | CVisual* | m_pParent | CVisual (non-owning) |
| +0x20 | VisualCollection | m_children | CVisual, 0x30 bytes |
| +0x50 | DWORD | m_dirtyFlags | CVisual dirty word: bits listed in Constants. Written by `SetDirtyFlags`, consumed by `ValidateVisual` |
| +0x54 | BYTE | m_stateFlags | CVisual; bit 0x08 = "excluded from clone" (used by CloneVisualTree / CloneVisualTreeForLivePreview) |
| +0x68 | POINT | m_offset | CVisual; set to the window's top-left by `OnOffsetUpdated` |
| +0x70 | SIZE | m_size | CVisual: `cx` at +0x70 = window width, `cy` at +0x74 = height. Used as `w`/`h` by all layout code |
| +0x78 | MARGINS | m_insetFromParent | CVisual; read as `this[70]+0x78` when a child copies the NC root's inset |
| +0x90 | double | m_scaleX | CVisual; set by `UpdateWindowScale` on the NC root / blur canvas |
| +0x98 | double | m_scaleY | CVisual |
| +0xA0 | double | m_opacity | CVisual; read by LivePreviewAnimation_Animated |
| +0xA8 | DWORD | m_hitTestTag | CVisual. Used on buttons/icon as their hit-test code (HTCLOSE, HTMAXBUTTON, ... or HTCAPTION/HTSYSMENU for the icon) |
| +0xD8 (of an instruction container) | DWORD | (instruction count) | CVisual `m_instructions.count`. 0 = "canvas empty": tested on blur/client-blur canvases and on the icon image |
| +0xE0 | BYTE | m_flags | own flag byte, see table below |
| +0xE4 | DWORD | m_cLivePreviewAnimations | dword[57]: active live-preview/iconic animation counter. `StartLivePreviewAnimation` ++, `StopLivePreviewAnimation` sets 0; OnGlobalTimeUpdated tests it |
| +0xE8 | DWORD | m_livePreviewAnimation | dword[58]: `LivePreviewAnimation::Enum` (1 FlippedHide, 2 FlippedShow, 3 NormalToGlass, 4 GlassToNormal) |
| +0xF0 | CCanvas* | m_pContentVisual | this[30]. Parent of the root mesh, blur canvases, icon image, NC root. Instructions `ClearInstructions`'d here by OcclusionHints |
| +0xF8 | CTopLevelMesh2DVisual* | m_pRootMesh | this[31]. Parent of the 27 part meshes, buttons, title text (`CMesh2DVisual::InsertAfterMeshImage`). Also `+0x108` = live-preview clone marker |
| +0x100 | CCanvas* | m_pBlurCanvas | this[32]. Glass canvas (`UpdateBlurBehind`), child of content |
| +0x108 | CCanvas* | m_pClientBlurCanvas | this[33]. Client-area blur canvas (`UpdateClientBlur`), inserted after blur canvas |
| +0x110 | CImage* | m_pEnvMapImage | this[34]. Environment-map image; child of client-blur canvas |
| +0x118 | CMeshImage* | m_rgpParts[27] | this[35..61]. The 27 NC part meshes, indexed by part number (see table below) |
| +0x1F0 | CClientArea* | m_pClientArea | this[62]. Client-area node; child of NC parent |
| +0x1F8 | CButton* | m_rgpButtons[4] | this[63..66]: `[0]` Help, `[1]` Minimize, `[2]` Maximize, `[3]` Close. Each 0x180-byte CButton |
| +0x218 | CText* | m_pTitleText | this[67]. 0x190-byte CText, child of root mesh |
| +0x220 | CImage* | m_pIconImage | this[68]. Icon bitmap, child of content |
| +0x228 | CCanvas* | m_pNCParent | this[69]. Parent of client-area node and thumbnails |
| +0x230 | CCanvas* | m_pNCRoot | this[70]. NC root; its inset = NC insets (see UpdateNCAreaPositionsAndSizes). `+0xA8` = -1 |
| +0x238 | CResource* | m_rgpGlassGeom[4] | this[71..74]: `[0]` top band, `[1]` left band (+0x240), `[2]` right band (+0x248), `[3]` bottom band (+0x250). Inputs of CDrawGlassInstruction |
| +0x258 | CResource* | m_pClientBlurGeom | this[75]. Client-blur rectangle geometry |
| +0x260 | CGlassColorizationResources* | m_pGlassColorRes | this[76] |
| +0x268 | DWORD | m_dwStyle | dword[154]: cached visual-style mask (`GetCurrentStyle`, see Constants) |
| +0x26C | MARGINS | m_marClient | dword[155..158]. Copy of `cwd+0x40` (the client area's insets, order L,R,T,B) |
| +0x27C | MARGINS | m_marGlass | dword[159..162]. Effective glass margins in window coords (`UpdateMargins`) |
| +0x28C | MARGINS | m_marOutside | dword[163..166]. Outside glass inflation, each side <= 0 (`CalculateOutsideMargins`) |
| +0x29C | MARGINS | m_marClip | dword[167..170]. Maximized clip margins (used when `byte[+0xE0]&4`) |
| +0x2AC | int[4] | m_partSizes | dword[171..174] = {P58, P59, P60, P61}: sizes of part meshes 23..26 (see UpdatePinnedParts) |
| +0x2C0 | CLivePreviewTimeline* | m_pLivePreviewTimeline | this[88], 80-byte object |
| +0x2C8 | CWindowData* | m_pWindowData | this[89]. Not owned; set by `SetWindowData`. All state is read from here |
| +0x2D0 | CVisual* | m_pMouseOverVisual | this[90]. Strong ref; `ChangeMouseOver` |
| +0x2D8 | CButton* | m_pCapturedButton | this[91]. Strong ref; `UpdateCapturedButton` |
| +0x2E0 | CCanvas* | m_pAccentCanvas | **OpenDWM (PORT10), not in the original** (as are the next three): the accent canvas, the bottom child of the content visual while the window has an accent (`UpdateAccent`) |
| +0x2E8 | CImage* | m_pAccentEnvMapImage | State 3 (not 4): the glass's environment map, a child of the accent canvas |
| +0x2F0 | CResource* | m_pAccentBrush | States 1 and 2: the fill's `TYPE_SOLIDCOLORBRUSH` |
| +0x2F8 | CGlassColorizationResources* | m_pAccentColorRes | State 3 with a tint: the accent's own glass colour |
| +0x300 | CMesh2DVisual* | m_pAccentShadowMesh | The accent's drop shadows (`UpdateAccentShadows`), the bottom child of the accent canvas, or NULL |
| +0x308 | CMeshImage*[4] | m_rgpAccentShadows | Left, top, right, bottom shadow images in that mesh, NULL for an edge without one |
| +0x328 | | (end) | sizeof = 0x328 (0x2E0 in the original) |

Unused / unknown: +0xE1..+0xE3, +0x2BC..+0x2BF.

### Own flag byte `m_flags` at +0xE0
| Bit | Meaning |
|-----|---------|
| 0x01 | Input transform is applied (identity or already pushed). `UpdateInputTransform` clears it on a non-identity update; set in ctor |
| 0x02 | No window region set (it would equal the window rect; `UpdateWindowRegion` stores the `EqualRect` result). Set in the ctor; the dtor clears the region unless this, 0x08 or 0x20 is set |
| 0x04 | Maximized clip active: `m_marClip` used instead of `m_marOutside` (`UpdateMarginsDependentOnStyle`) |
| 0x08 | Clone: `Initialize(channel, true)` (only from `CloneVisualTree`) sets it; `ValidateVisual` then only runs the base validation |
| 0x10 | Live-preview clone in progress (`CloneVisualTreeForLivePreview`); skips releasing the glass resources in CloneVisualTree |
| 0x20 | Iconic: set by `CWindowIconic` on the visual it owns (CWindowIconic.c:187). No window region; `NotifySWROfMarginOrSizeChange(!iconic, iconic)` |
| 0x40 | Registered for global time notifications (iconic animation, `StartIconicAnimation`) |

### Dirty word at `this+0x50` (bits set by `On*Updated`)
| Bit | Set by | Consumed by |
|-----|--------|-------------|
| 0x1000 | `UpdateIcon` (icon empty state changed), `UpdateWindowVisuals` (icon removed), `OnSettingsUpdated` (0x1000 part) | `UpdateNCAreaPositionsAndSizes` |
| 0x2000 | `OnClientMarginsUpdated` | `UpdateMarginsAndStyle` (mask 0x40E000) |
| 0x4000 | `OnClientGlassUpdated`; `CloneVisualTree` on the source | `UpdateMarginsAndStyle`; blur path |
| 0x8000 | `OnWindowStyleUpdated` | `UpdateMarginsAndStyle` |
| 0x10000 | `OnTitleUpdated`; `UpdateWindowVisuals` (title created) | `UpdateTitle` (also byte +0x52 bit 0) |
| 0x20000 | `OnIconUpdated`; `UpdateWindowVisuals` (icon created) | `UpdateIcon` |
| 0x40000 | `OnWindowScaleUpdated` | `UpdateWindowScale` (sets input-transform dirty) |
| 0x80000 | `OnBlurBehindUpdated`; `OnClipUpdated` | `UpdateClientBlur` |
| 0x100000 | `OnColorizationUpdated`; `OnSettingsUpdated` (bit 0x10) | `UpdateColorizationColor` |
| 0x200000 | `OnSettingsUpdated` (0x200000 part) | `UpdateMarginsAndStyle` (swr path) |
| 0x400000 | `OnClientAreaUpdated` | `UpdateMarginsAndStyle` |
| 0x800000 | `OnGlobalTimeUpdated` (while animating) | `UpdateLivePreviewAnimation` |
| 0x1000000 | `OnSettingsUpdated` (HIBYTE bit 0) | `UpdateMarginsAndStyle` |
| 0x2000000 | `OnGDISurfaceChange` | `UpdateGDISurface` |
| 0x4000000 | `OnContentBoundsUpdated` | `UpdateClientAreaBounds` |
| 0x8000000 | **OpenDWM (PORT10)**: `OnAccentPolicyUpdated` (from `CWindowList::AccentPolicyChange`, `ShowHide`); `OnClipUpdated` with flag 0x10; `CloneVisualTree` on the source of a window with an accent | `UpdateAccent`; also `UpdateOcclusionHints` and the env-map viewport |
| 0x2, 0x8 | CVisual's layout (size) and offset bits | `ValidateVisual` snapshot tests |

### Style mask `m_dwStyleMask` at +0x268 (from `GetCurrentStyle`)
Only the bits this class consumes are listed; the mask is computed from the CWindowData (`docs/CWindowData.md` flags).
| Bit | Meaning (from usage) |
|-----|---------|
| 0x001 | base (set whenever the cwd flag 0x10 of `+0x1D0` is set) |
| 0x002 / 0x004 | frame kind: 0x002 = tool-window frame (caption + sysmenu + WS_EX_TOOLWINDOW), 0x004 = normal frame. Neither when the window has no client or glass margins (and `fForce` is clear) |
| 0x008 | with 0x001: title text enabled (caption present, `WTNCA_NODRAWCAPTION` clear, client top margin >= the caption height) |
| 0x020 | maximized (WS_MAXIMIZE): NC overflow clip, monitor clip, frame index 2/3 |
| 0x040 | window is active (cwd flags0 bit 0x02, `vt+0x70`) |
| 0x080 | system menu: `WTNCA_NOSYSMENU` (attribute 4) clear and the caption tall enough; the icon's hit code is HTSYSMENU (3) when set, HTCAPTION (2) otherwise |
| 0x10000 | icon: `WTNCA_NODRAWICON` (attribute 2) clear and the caption tall enough (hIcon also needed at draw time) |
| 0x20000 | RTL / mirrored layout (WS_EX_LAYOUTRTL 0x400000 or cwd flags1 bit 0x01): `SetRTLMirror` on NC visuals |
| 0x40000 | minimized (WS_MINIMIZE): reverse the icon-side button and glyph selection |
| 0x80000 | RTL flag differs from exstyle bit 13 (`rtl != ((ex>>13)&1)`) |
| 0x100000 | WS_EX_RIGHT (exstyle 0x1000): reverse alignment of the title text |
| 0x200000 | in Flip3D (cwd flags1 bit 0x04): frame indices 6/7 |
| 0x100 / 0x1000 | Minimize button exists / is enabled (table `dword_7FF72FE3260`, verified by peek) |
| 0x200 / 0x2000 | Maximize button exists / is enabled |
| 0x400 / 0x4000 | Close button exists / is enabled |
| 0x800 / 0x8000 | Help button exists / is enabled |
| 0x1300, 0x2300, 0x8800 (set by GetCurrentStyle) | combinations of the above caption-button bits (caption text / button layout) |

### NC part meshes `m_rgpParts[X]` at +0x118 + 8X (this[35+X])
| X | Name (guess from use) | Source of bitmap / layout |
|---|------|---------|
| 0 | environment-map mesh | `part[0][0]` of each frame = env-map bitmap (part 40 of the atlas) |
| 1, 2 | highlight A, B (`this[36]`, `this[37]`) | frame strip a2[1]; opacities `f[310]`, `f[311]` |
| 3, 4 | side highlight A, B (`this[38]`, `this[39]`) | frame strip a2[3]; opacity `f[312]` |
| 5, 6, 7 | top row left / centre / right | `HorizStrip` over a2[6] |
| 8, 9 | left edge / right edge | strips a2[8], a2[9] |
| 10, 11, 12 | bottom row left / centre / right | `HorizStrip` over a2[11] |
| 13, 14 | highlight geometry meshes (`this[48]`, `this[49]`) | strip a2[13] |
| 15, 16, 17 | second top row L/C/R | `HorizStrip` over a2[16] |
| 18, 19 | second left/right edge | strips a2[18], a2[19] |
| 20, 21, 22 | second bottom row L/C/R | `HorizStrip` over a2[21] |
| 23, 24, 25, 26 | corner / shadow parts (`this[58..61]`); sizes give `m_partSizes`; parts 23..26 exist only when drop shadow is enabled (`desk+0x12`) | strips a2[23..26] |

### `WindowFrame` (sizeof 0x4F0 = 1264, allocated per frame; 8 frames in `s_rgpwfWindowFrames`)
Constructed by `WindowFrame::WindowFrame` (0x7FF72FB9B08), destroyed by `~WindowFrame` (0x7FF72FB5F2C).
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | CBitmapSourceArray (DynArray, 0x20) | m_rgCaptionStrip[0] | caption-button 4-state strip; part 3 (frame A) / 4 (frame B) via CreateNCButtons; passed as Close/Max arg1 |
| +0x20 | CBitmapSourceArray | m_rgCaptionStrip[1] | part 5 / 6; Help arg1; Minimize arg1 (when no 0x800) |
| +0x40 | CBitmapSourceArray | m_rgCaptionStrip[2] | part 7 / 8; Close arg1 (when 0xB00 set) |
| +0x60 | CBitmapSourceArray | m_rgCaptionStrip[3] | part 9 / 10 (45 / 46 for frame 4); Close arg1 (default), Minimize arg2 (0x40000 clear) |
| +0x80 | CBaseObject* | m_pGlowB | glow bitmap from CreateButtonGlowsFromAtlas (partB); Close arg3 |
| +0x88 | CBaseObject* | m_pGlowA | glow bitmap (partA); Min/Max/Help arg3 |
| +0x90 | DPIImages[0] (0xA0) | m_dpi[0] | DPI image set 0 (see DPIImages) |
| +0x130 | DPIImages[1] | m_dpi[1] | |
| +0x1D0 | DPIImages[2] | m_dpi[2] | |
| +0x270 | DPIImages[3] | m_dpi[3] | |
| +0x310 + 16X + 8v | CBaseObject* | m_parts[X][v] | 27 x 2 table (X = part index 0..26, v = primary (0) / alternate (1)). `GetWindowFramePart(frame, X)` returns `[X][0]`, or `[X][1]` when `desk+0x12` (drop shadow) is clear and `[X][1]` is non-null |
| +0x4C0 | COLORREF | m_crCaptionText | `GetSysColor(COLOR_CAPTIONTEXT=9)` (frames 0,1,4,5 in ReadSystemColors) and `GetThemeColor(56, 3|4, 3803)` (frames 2,3 in EnsureImages); CText::SetColor |
| +0x4C8 | CBaseObject* | m_pGlowBitmap | 1-state bitmap from atlas part 55 (EnsureImages); CText::SetGlowImage |
| +0x4D0 | float | m_glowOpacity | `f[308]` = theme int prop 2430 / 100 (`GetNCAreaHelper`); CText::SetGlowOpacity |
| +0x4D4 | float | m_envMapOpacity | `f[309]` = theme int 2430 / 100 (state a3[0]/a3[1]); `GetAdjustedEnvironmentMapOpacity(desk, f)` |
| +0x4D8 | float | m_hlOpacityA | `f[310]`; opacity of highlight A and part 13 |
| +0x4DC | float | m_hlOpacityB | `f[311]` = copy of `f[310]` in GetNCAreaHelper (set from strip a2[1]); opacity of highlight B and part 14 |
| +0x4E0 | float | m_sideHlOpacity | `f[312]` (theme int 2430 with state 1 for A, state 2 for B) |
| +0x4E4 | float | m_colorizationAlpha | `f[313]` = theme int 2432 / 100; colorization alpha passed to `SetGlassColorizationColorResource` and `GetEffectiveGlassColorizationParameters` |
| +0x4E8 | int | m_cornerHalf | `f[314]`: 6 for frames other than 4/5, 0 for frames 4 and 5 (EnsureImages). Corner ellipse = 2 * value; `GetCornerRadius` returns it |
| +0x4EC | | | unused in the pseudocode (sizeof 0x4F0) |

### `DPIImages` (160 bytes, 0xA0; 4 per WindowFrame at +0x90 + 0xA0*k)
Constructed by `DPIImages::DPIImages` (0x7FF72FB9BA8): five empty DynArrays.
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | CBitmapSourceArray | m_rgGlyph[0] | close glyph states: Close arg2 (`D+0x00`). Glyph part 12 + DPI index |
| +0x20 | CBitmapSourceArray | m_rgGlyph[1] | help glyph states: Help arg2 (`D+0x20`). Glyph part 17 + DPI index |
| +0x40 | CBitmapSourceArray | m_rgGlyph[2] | maximize glyph states: Max arg2 (default). Glyph part 21 + DPI index |
| +0x60 | CBitmapSourceArray | m_rgGlyph[3] | minimize glyph states: Min arg2 (style 0x40000 clear). Glyph part 25 + DPI index |
| +0x80 | CBitmapSourceArray | m_rgGlyph[4] | alternate set: Max arg2 when style 0x20 is set, Min arg2 when 0x40000 is set. Glyph part 29 + DPI index |
| (fill) | | | `CreateGlyphsFromAtlas` fills the five arrays per frame and DPI set `d` (part = base + d). Base table in Constants |

### `DynArray<WindowFrame*>` `s_rgpwfWindowFrames` (static, 0x7FF72FE9120)
Data pointer at the global (indexed as an element array), count `dword_7FF72FE9138`, capacity `dword_7FF72FE9134`. Eight elements, created by `EnsureWindowFrames` and freed by `CleanupThemeStatics`. Index meaning is covered under `ChooseWindowFrame`.

## Vtable
`CTopLevelWindow::vftable` @ 0x7FF72FE2B40 (overrides noted; all other slots are CVisual's).
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FBB1C4 | `virtual ~CTopLevelWindow` (scalar deleting dtor) |
| 1 | +0x08 | 0x7FF72FB0730 | `CVisual::Initialize(MIL_CHANNEL*)` (inherited) |
| 2 | +0x10 | 0x7FF72FA2E70 | `CVisual::UpdateRenderData` (inherited) |
| 3 | +0x18 | 0x7FF72FA15F0 | **`ValidateVisual` (override)** |
| 4 | +0x20 | 0x7FF72FAFBA4 | `CVisual::OnGlobalTimeUpdated` (inherited) |
| 5 | +0x28 | 0x7FF72FA32D8 | `CVisual::SetParent` |
| 6 | +0x30 | 0x7FF72FAFBB0 | **`UpdateLayout` (override)** |
| 7 | +0x38 | 0x7FF72FA47A8 | `CVisual::SetSize` |
| 8-10 | +0x40/+0x48/+0x50 | 0x7FF72FBC3D0 | `CVisual::OnMouseLeave` (identical COMDAT copies) |
| 11 | +0x58 | 0x7FF72FBCB90 | **`DoHitTest` (override)** |
| 12 | +0x60 | 0x7FF72FC0FBC | **`OnGlobalTimeUpdated` (override)** |
| 13 | +0x68 | 0x7FF72FD9FF4 | `CVisual::Hide` |
| 14 | +0x70 | 0x7FF72FDA038 | `CVisual::Unhide` |
| 15 | +0x78 | 0x7FF72FBEAB0 | **`CloneVisualTree` (override)** |
| 16 | +0x80 | 0x7FF72FBC580 | `CVisual::UpdateOpacity` |
| 17 | +0x88 | 0x7FF72FDA1C4 | `CVisual::GetMirrorTransform` |
| 18 | +0x90 | 0x7FF72FAFCD4 | `CVisual::UpdateOffset` |
| 19 | +0x98 | 0x7FF72FB0AC8 | **`Initialize(MIL_CHANNEL*, bool deferred)` (override; overload, not slot 1)** |

Note: `Initialize` is in slot 19 (+0x98); slot 1 is the CVisual single-argument version that `Initialize(channel, deferred)` calls first.

## Static members
| Address | Type | Name | Notes |
|---------|------|------|-------|
| 0x7FF72FE9094 | int | `s_iDpiIndex` | (OpenDWM: one per frame DPI, `FrameMetrics::GlyphSet(dpi)`, `platform/FrameMetrics.h`; `Reset` forgets them.) -1 = not computed (set by `ReadSystemMetrics` and EnsureImages); 0..3 = selected DPI set in `UpdateButtonVisuals` |
| 0x7FF72FE90E8 | CBitmapSource* | `s_pbsNonClientAtlas` | NC atlas bitmap, from `CBitmapSource::CreateCompressedBitmap` (EnsureImages) |
| 0x7FF72FE90F0 | CBitmapSource* | `s_pbsEnvironmentMap` | Environment-map bitmap, atlas part 40 |
| 0x7FF72FE9110 | MARGINS | `s_marMinInflationThickness` | `{SM_CXBORDER, SM_CXBORDER, SM_CYBORDER, SM_CYBORDER}` (ReadSystemMetrics). The three companion dwords `dword_7FF72FE9114/9118/911C` hold the same values for the tests in CalculateOutsideMargins |
| 0x7FF72FE9120 | DynArray<WindowFrame*> | `s_rgpwfWindowFrames` | See above; created in `_dynamic_initializer_for__CTopLevelWindow` (DynArray ctor + atexit) |
| 0x7FF72FE9134 / 0x7FF72FE9138 | DWORD | (capacity / count) | Not named in globals.txt. Count = frames created (8) |
| 0x7FF72FE90A4 / 0A8 / 0AC | DWORD | one-time init flags | Bit 0 guards the HRESULT tag tables of UpdateNCAreaHighlightGeometry / UpdateNCAreaGeometry / UpdateHighlights |
| 0x7FF72FEA120..13C, 0x7FF72FEA170..18C, 0x7FF72FEA140..164 | DWORD tables | MIL error tags | Nine raw HRESULT values each (E_OUTOFMEMORY, ERROR_*, 0xD000009A-style MIL codes), written once; used as `MilInstrumentationCheckHR` module tags |
| 0x7FF72FECD40..48 | DWORD | UpdateInputTransform tags | Written once on first use (E_ACCESSDENIED, 0x800704F8, E_INVALIDARG) |

## Methods

All 103 functions of `CTopLevelWindow.c`, grouped by area (validation and style, margins, frame and part layout, NC layout, glass and blur, window region and input, construction, theme and atlas loading, lifetime, hit testing, clones and live preview). Addresses are IDA image-base addresses.

### `virtual HRESULT CTopLevelWindow::ValidateVisual(void)` — 0x7FF72FA15F0 (vtable +0x18, overrides CVisual)
Central per-frame validation. Reads the dirty word `D = *(DWORD*)(this+0x50)` (CVisual dirty flags, see Field layout) and a snapshot of it, then runs the update steps in a fixed order. Every failing step calls `MilInstrumentationCheckHR(5, 0, 0, hr, <tag>)` and returns the HRESULT immediately (tags 0x1105, 0x1122, 0x1129, 0x1130, 0x113B, 0x1141, 0x1151, 0x1157, 0x115B, 0x1167, 0x116C, 0x1173, 0x1178, 0x1183, 0x1188; instrumentation only).
```
if (byte[this+0xE0] & 0x08)                        // suspended state: base validation only
    { hr = CVisual::ValidateVisual(this); goto L_LIVEPREVIEW; }
inputXformDirty = D & 0x8;                         // offset dirty (asm: v39 = v5)
if (D & 0x40000) { UpdateWindowScale(); D &= ~0x40000; inputXformDirty = true; }
if (D & 0x40E000 || D & 0x200000 || D & 0x2 || D & 0x8 || D & 0x1000000)
    { hr = UpdateMarginsAndStyle(this, bit21, bit24, &marginsChanged, &styleChanged, &swrDirty);
      D &= 0xFE9F1FFF; }
if (D & 0x4000000) { UpdateClientAreaBounds(); D &= ~0x4000000; }
if (D & 0x2000000) { UpdateGDISurface();       D &= ~0x2000000; }
if (D & 0x10000)   { UpdateTitle();            D &= ~0x10000;  }   // same bit as byte[+0x52] bit0
if (D & 0x20000)   { UpdateIcon();             D &= ~0x20000;  }
ncRebuild = (D & 0x1000) || styleChanged || marginsChanged || (D & 0x1000000 snapshot)
if (ncRebuild) { UpdateNCAreaPositionsAndSizes(); D &= ~0x1000; ncHighlights = true; }
hr = CVisual::ValidateVisual(this);
colorDirty = (D&0x100000 snapshot) || (D&0x200000 snapshot) || swrDirty   // v14
if (colorDirty) { UpdateColorizationColor(); D &= ~0x100000; goto BLUR; }
if (marginsChanged || D&0x2 snapshot || D&0x4000 snapshot) goto BLUR;
BLUR:  UpdateBlurBehind();
if (D & 0x80000 || D&2 snapshot) { UpdateClientBlur(); D &= ~0x80000; }
if (colorDirty || D&2 snapshot) { UpdateOcclusionHints(); if (D&2 snapshot) goto HIGHLIGHTS; }
if (ncHighlights) { HIGHLIGHTS: UpdateHighlights(); UpdateSideHighlights(); }
if (D&8 || D&2 || D&0x80000 || marginsChanged || D&0x200000 || D&0x100000 snapshots) UpdateEnvironmentMapViewPort();
if (inputXformDirty) UpdateInputTransform();
if (marginsChanged) CWindowData::NotifySWROfMarginOrSizeChange(cwd, !(byte[0xE0]&0x20), (byte[0xE0]&0x20)!=0);
if (!(byte[0xE0]&0x20) && (marginsChanged || D&8 || D&2 snapshot)) UpdateWindowRegion();
L_LIVEPREVIEW: if (D & 0x800000) { UpdateLivePreviewAnimation(); D &= ~0x800000; }
return hr;
```
The goto structure is Hex-Rays' reconstruction; the order of steps is the observed order. Bit names are defined where they are set (see the On*Updated functions). Bits: `0x8` (snapshot `v5`), `0x2` (snapshot `v7`), `0x4000` (`v33`), `0x100000` (`v6`), `0x200000` (`v8`), `0x80000` (`v34`), `0x1000000` (`v9`, HIBYTE bit0).

OpenDWM (PORT10), not in the original: after `UpdateClientBlur`, `UpdateAccent` runs when `0x8000000` is set, or with
`colorDirty` (which a theme or metrics change brings, and with it a monitor change), a resize (`marginsChanged || D&2`)
or the drop-shadow bit (`0x1000000`, `OnSettingsUpdated(0x100)`) when the window has an accent canvas (trace 40040). A
window without an accent pays that test only. `UpdateOcclusionHints` also runs on `0x8000000`, and so does the env-map viewport.

### `static DWORD CTopLevelWindow::GetCurrentStyle(const CWindowData *cwd, bool forceEval)` — 0x7FF72FA188C
Computes the 32-bit visual-style mask cached in `+0x268` (UpdateStyle) and consumed everywhere else. Two callers: `UpdateStyle` (forceEval = false) and two `CWindowList` sites (forceEval = true, which compute the style for z-order/maximized decisions). Result is rebuilt from scratch on each call. Bit meanings are in the field-layout table; this is the exact logic (verified against the disassembly):
```
mask = 1
if (!(cwd.flags0 & 0x10)) return mask;                                     // NC style not enabled
style = cwd.dword[+0x64]; ex = cwd.dword[+0x68];
thr  = (style & 0x80) ? desk.dword[+0x100] : desk.dword[+0x9C];            // iSmCaptionHeight / iCaptionHeight
smallTop = (cwd.m_margClientScaled.top /*+0x48*/ < thr);                   // "v10"
gate = !smallTop                 // asm: cmp cl, dl with edx zeroed at 0x7FF72FA18B6 (not forceEval)
// The block below runs when any of cwd.dword[+0x40..+0x5C] is non-zero or forceEval is set
// (otherwise it jumps to the tail, skipping the caption bits).
v8 = 0;                          // asm: mov bl, dl with dl = 0
if (WS_CAPTION == (style & 0xC00000)) {                                    // caption present
    attr = cwd.dword[+0xF4];                                               // theme attributes
    if (!(attr & 1) && gate) mask = 9;                                     // 0x8 | 0x1 (title text on)
    if (style & WS_SYSMENU /*0x80000*/) {
        mask |= 0x400;                                                     // sysmenu present
        if (!(cwd.dword[+0x6C] & 0x200)) mask |= 0x4000;                   // NC flag bit 9 clear
        if (ex & 0x80 /*WS_EX_TOOLWINDOW*/) { v8 = 1; goto frame; }   // tool window: no icon, menu or min/max/help
        if (!(attr & 2) && gate) mask |= 0x10000;                      // icon shown
        if (!(attr & 4) && gate) mask |= 0x80;                         // system menu
        if (style & (WS_MINIMIZEBOX|WS_MAXIMIZEBOX)) {                     // 0x30000
            if (style & 0x20000 /*min box*/) mask |= 0x1300;               // min exists+enabled, max exists
            if (style & 0x10000 /*max box*/) mask |= 0x2300;               // max exists+enabled, min exists
        } else if (ex & 0x400 /*WS_EX_CONTEXTHELP*/) mask |= 0x8800;       // help exists+enabled
    }
}
frame: mask |= v8 ? 2 : 4;                                                 // tool-window / normal frame
// --- tail (also reached when the block above is skipped) ---
if (style & 0x1000000 /*WS_MAXIMIZE*/) mask |= 0x20;
if (style & 0x20000000 /*WS_MINIMIZE*/) mask |= 0x40000;
if (cwd.flags0 & 0x02 /*active*/)      mask |= 0x40;
rtl = (ex & 0x400000 /*WS_EX_LAYOUTRTL*/) || (cwd.flags1 & 0x01);
if (rtl) mask |= 0x20000;
if (rtl != (((ex >> 13) & 1) != 0))  mask |= 0x80000;                     // RTL differs from exstyle bit 13
if (ex & 0x1000 /*WS_EX_RIGHT*/)       mask |= 0x100000;
if (cwd.flags1 & 0x04 /*Flip3D*/)      mask |= 0x200000;
return mask;
```
When the margins are all zero and forceEval is false, the caption block is skipped and the tail still runs; `forceEval` only bypasses that skip. The 0x2 (tool frame) bit is set only on the caption + sysmenu + WS_EX_TOOLWINDOW path (asm `js loc_7FF72FBCAE0`). `thr` tests bit 0x80 of the window *style* (`test r10b, r10b`), not WS_EX_TOOLWINDOW.

### `void CTopLevelWindow::OnWindowStyleUpdated(void)` — 0x7FF72FA1A34
`CVisual::SetDirtyFlags(this, 0x8000)`. Bit 0x8000 = "style dirty"; handled by the UpdateMarginsAndStyle step of ValidateVisual.

### `bool CTopLevelWindow::UpdateStyle(void)` — 0x7FF72FA1A44
```
cur = GetCurrentStyle(this->cwd /*+0x2C8*/, false);
if (cur != dword[this+0x268]) { dword[this+0x268] = cur; return true; }
return false;
```
`dword[this+0x268]` = cached style mask (`m_dwStyleMask`).

### `bool CTopLevelWindow::IsSheetOfGlass(void)` — 0x7FF72FA1A80
True when the four client-glass margins of the CWindowData are all `INT_MAX`:
`qword[cwd+0x50] == 0x7FFFFFFF7FFFFFFF && dword[cwd+0x58] == 0x7FFFFFFF && dword[cwd+0x5C] == 0x7FFFFFFF`.
I.e. DwmExtendFrameIntoClientArea requested "sheet of glass" (whole client area is glass).

### `static void CTopLevelWindow::CalculateOutsideMargins(CWindowData *cwd, uint flags, MARGINS *out)` — 0x7FF72FA1AA0
Zeroes `*out`. Computes only if `(flags & 6) != 0`, all of `cwd.idx16 >= s_marMinInflationThickness.cxLeftWidth`, `idx17 >= ...cxRightWidth`, `idx18 >= ...cyTopHeight`, `idx19 >= ...cyBottomHeight` (the 4 `dword_7FF72FE9114/18/1C` globals), `!_bittest(cwd.exstyle, 23)`, and `GetSystemMetrics(SM_CXPADDEDBORDER=92) > 0`:
```
RECT r = {0,0,0,0};
AdjustWindowRectEx(&r, cwd.style | WS_THICKFRAME /*0x40000*/, FALSE, cwd.exstyle);
frameL = -r.left; frameT = -r.top; frameR = r.right; frameB = r.bottom;
out->cxLeftWidth    = idx16 - max(idx16, frameL);   // <= 0
out->cxRightWidth   = idx17 - max(idx17, frameR);   // <= 0
out->cyTopHeight    = idx18 - max(idx18, frameT);   // <= 0
out->cyBottomHeight = idx19 - max(idx19, frameB);   // <= 0
```
So `out` is the part of the glass inflation (idx16..19) lying outside the natural non-client frame, as non-positive insets.

`cwd.exstyle` bit 23 (`0x00800000`) is the internal `tagWND.ExStyle` flag set by `win32k!xxxCreateWindowEx` (`SetOrClrWF(TRUE, pwnd, 0x0A80, TRUE)`) when `dwCompatFlags2` bit 28 (`0x10000000`, `sysmain.sdb`'s `NoPaddedBorder`) is set. On Windows 7 no OS compatibility layer includes `NoPaddedBorder`, so pre-Vista compat-mode windows get bit 29 (`0x20000000`, `ForceLegacyResizeCM`) instead and still receive negative outside margins; on Windows 10 all standard OS compatibility layers (`Win95`, `Win98`, `WinXPSp2`/`Sp3`, `Vista*`, `Win7RTM`, `Win8RTM`) include `NoPaddedBorder`, setting `0x00800000` and suppressing outside margins (`docs/win10-19041-plan.md` §6, 2026-12-21).

### `bool CTopLevelWindow::UpdateMargins(void)` — 0x7FF72FA1BC0
Recomputes the two margin sets from CWindowData (verified against the disassembly).
```
cL = cwd.+0x40; cR = cwd.+0x44; cT = cwd.+0x48; cB = cwd.+0x4C          // m_margClientScaled (L,R,T,B)
W = max(0, cwd.rcVisual.right - cwd.rcVisual.left) - cL - cR            // client-inner width (no clamp after the subtraction)
H = max(0, cwd.rcVisual.bottom - cwd.rcVisual.top) - cT - cB            // client-inner height
changed = SetMargin(&m_marInflation /*+0x26C*/, cL, cR, cT, cB, NULL)
if (IsSheetOfGlass()) {                                                 // C division (trunc toward zero)
    L = cL + W/2;  R = cR + (W+1)/2;  T = cT + H/2;  B = cB + (H+1)/2;
} else {
    a = min(cwd.+0x50 /*glass L*/, W);   L = cL + a;   remW = W - a;     R = cR + min(cwd.+0x54 /*glass R*/, remW);
    b = min(cwd.+0x58 /*glass T*/, H);   T = cT + b;   remH = H - b;     B = cB + min(cwd.+0x5C /*glass B*/, remH);
}
return changed | SetMargin(&m_marGlass /*+0x27C*/, L, R, T, B, NULL);
```
`SetMargin(MARGINS *dst, int l, int r, int t, int b, const MARGINS *ref)` (0x7FF72FA1CD0, in `_global.c`): when `ref` is non-null each value is first clamped to the reference field (`v = min(v, ref.field)`), then each field is stored if it differs; the return value is true when any field changed. The three-argument overload `SetMargin(MARGINS *dst, const MARGINS &src, const MARGINS *ref)` (0x7FF72FA1F38) just unpacks `src` and forwards. So `m_marGlass` is not clamped by the reference (it is called with NULL), and `m_marOutside` in UpdateMarginsDependentOnStyle is clamped to `m_marGlass` (the reference argument there).

### `HRESULT CTopLevelWindow::UpdateMarginsAndStyle(bool bit21, bool bit24, bool *marginsChanged, bool *styleChanged, bool *swrDirty)` — 0x7FF72FA1D48
```
hr = 0
marginsChanged0 = UpdateMargins()                                // 0x7FF72FA1BC0, bool
oldMask = dword[this+0x268];  oldFlags = (oldMask&0x20, oldMask&0x40, oldMask&6)
styleChanged = UpdateStyle()                                     // recomputes dword[this+0x268]
sheetChanged = styleChanged && (oldMask&0x20 != newMask&0x20)    // v15
frameChanged = styleChanged && (oldMask&0x40 != newMask&0x40)    // v16
edgeChanged  = styleChanged && (oldMask&6  != newMask&6)         // v17
swr = sheetChanged || frameChanged || bit21 || edgeChanged       // v18 -> *swrDirty
needClientArea = (m_pClientArea == NULL) && (dword[cwd+0x70] != 0)  // v10: client-area node must be (re)created
v19 = UpdateMarginsDependentOnStyle() || marginsChanged0
if (bit24 || v19 || styleChanged || swr || needClientArea) {
    hr = UpdateWindowVisuals();                                  // 0x7FF72FA57A8; failure logged (0x107C) but NOT returned
}
*marginsChanged = v19;  *styleChanged = styleChanged;  *swrDirty = swr;
return hr;
```
Note: `UpdateMarginsAndStyle` never returns early; the `hr` from UpdateWindowVisuals is logged and returned at the end.

### `bool CTopLevelWindow::UpdateMarginsDependentOnStyle(void)` — 0x7FF72FA1E74
Recomputes the outside-margin pair and the maximized clip margins.
```
style = dword[this+0x268]
CalculateOutsideMargins(cwd, style, &outside);                   // into local MARGINS outside (<= 0 values)
changedA = SetMargin(&m_marOutside /*+0x28C*/, &outside, &m_marGlass /*+0x27C*/);   // 3-arg overload: min(outside, m_marGlass) per field
clip = {0,0,0,0};   useClip = false;
if (style & 0x20) {                                              // maximized-type style bit
    rw = cwd.rect (cwd+0x30..0x3C: left,top,right,bottom);
    if (!GetMonitorRect(this, &rw, &mon)) mon = rw;              // mon = monitor rect of the window (fallback: the window rect)
    overL = max(0, mon.left - rw.left);   overR = max(0, rw.right - mon.right);
    overT = max(0, mon.top  - rw.top);    overB = max(0, rw.bottom - mon.bottom);
    allow = cwd.dword[+0x60];                                    // idx24, the DPI-scaled border thickness
    if (overL > allow - m_marOutside.cxLeftWidth)   overL = 0;   // note: m_marOutside values are <= 0
    clip.cxLeftWidth = overL;
    if (overR > allow - m_marOutside.cxRightWidth)  overR = 0;
    clip.cxRightWidth = overR;
    if (overT > allow - m_marOutside.cyTopHeight)   overT = 0;
    clip.cyTopHeight = overT;
    if (overB > allow - m_marOutside.cyBottomHeight) overB = 0;
    clip.cyBottomHeight = overB;
    useClip = true;
}
changedB = SetMargin(&m_marClip /*+0x29C*/, &clip, NULL) || changedA;
if (useClip || (byte[this+0xE0] & 4)) {
    byte[this+0xE0] = (byte[this+0xE0] & ~4) | (useClip ? 4 : 0);
    CMesh2DVisual::SetClipMargins(this->m_pMesh /*+0xF8*/, (byte[+0xE0]&4) ? &clip : NULL);   // verified: address of the local clip MARGINS, or NULL
    UpdateClientAreaMaximizedClip();                              // 0x7FF72FBE5C0
}
return changedB;
```
`MARGINS` here are cxLeftWidth..cyBottomHeight in that order. The 3-arg `SetMargin(dst, src, ref)` unpacks `src` and calls the 6-arg form with `ref` as the clamp reference: `m_marOutside` (+0x28C) is stored as `min(outside, m_marGlass)` per field, and `m_marClip` (+0x29C) is stored unclamped (ref = NULL).

### `void CTopLevelWindow::OnTitleUpdated(void)` — 0x7FF72FA3100
`CVisual::SetDirtyFlags(this, 0x10000)`. Bit 0x10000 = title dirty (also byte +0x52 bit0).

### `HRESULT CTopLevelWindow::UpdateTitle(void)` — 0x7FF72FA312C
```
if (this->m_pTitleText /*+0x218*/) {
    hr = CText::SetText(this->m_pTitleText, cwd->pwszTitle /*cwd+0x10, const WCHAR* */);
    if (hr < 0) MilInstrumentationCheckHR(5, 0, 0, hr, 0x132E);
    return hr;
}
return S_OK;
```

### `void CTopLevelWindow::OnSourceConstantAlphaUpdated(void)` — 0x7FF72FA3188
`CVisual::SetOpacity(this, (double)byte[cwd+0xF0] / 255.0)`. Not dirty-flag driven: sets opacity immediately from the CWindowData source constant alpha (byte, 0..255).

### `void CTopLevelWindow::OnColorizationUpdated(void)` — 0x7FF72FA31B0
`CVisual::SetDirtyFlags(this, 0x100000)`. Bit 0x100000 = colorization dirty.

### `HRESULT CTopLevelWindow::ShowWindow(bool show)` — 0x7FF72FA32C8 (non-virtual)
`return CVisual::SetIsVisible(this->m_pContentVisual /*+0xF0, CVisual* */, show)`. The visual at +0xF0 is `m_pContentVisual` (see field layout).
OpenDWM (PORT10): `show` is false for a cloaked window (`m_pWindowData` with `WD4_CLOAKED`), whoever calls, as 10240's
(`0x1800248B4`; its exception, a flag only its Windows 10 transitions set, has no counterpart here). See
`CWindowList.md`, `CloakChange`.

### `void CTopLevelWindow::ChangeMouseOver(CVisual *newVisual)` — 0x7FF72FA3914
Holds the visual currently under the mouse at +0x2D0 (`m_pMouseOverVisual`, strong ref).
```
old = this->+0x2D0;
if (new != old) {
    this->+0x2D0 = new;
    if (new) AddRef(new);
    if (old) CVisual::MouseLeave(old);
    if (this->+0x2D0) CVisual::MouseEnter(this->+0x2D0);
    if (old) Release(old);
}
```

### `void CTopLevelWindow::UpdateCapturedButton(uint hitCode)` — 0x7FF72FA3944
Maps a non-client hit-test code to a button slot and moves mouse capture to that button's CButton.
Mapping (`v4`): `HTMINBUTTON(8)` -> 1, `HTMAXBUTTON(9)` -> 2, `HTCLOSE(20)` -> 3, `HTHELP(21)` -> 0, anything else (incl. 0) -> 4 (none).
```
if (this->+0x2D8 /*m_pCapturedButton, CButton* */) {
    CButton::SetMouseCapture(captured, false);
    Release(captured); this->+0x2D8 = NULL;
}
if (slot != 4) {
    btn = this->m_rgpButtons[slot] /*+0x1F8 + 8*slot: 0x1F8 help, 0x200 min, 0x208 max, 0x210 close*/;
    if (btn) { this->+0x2D8 = btn; AddRef(btn); CButton::SetMouseCapture(btn, true); }
}
```
The asm confirms `SetMouseCapture(newButton, true)` in the second branch (the pseudocode's `v9` is the same button).

### `void CTopLevelWindow::NotifyMouseLeave(void)` — 0x7FF72FA39A4
`UpdateCapturedButton(this, 0); ChangeMouseOver(this, NULL);`

### `void CTopLevelWindow::OnContentBoundsUpdated(void)` — 0x7FF72FA39F4
`CVisual::SetDirtyFlags(this, 0x4000000)`. Bit 0x4000000 = client-area bounds dirty (UpdateClientAreaBounds).

### `void CTopLevelWindow::OnIconUpdated(void)` — 0x7FF72FA3A10
`CVisual::SetDirtyFlags(this, 0x20000)`. Bit 0x20000 = icon dirty.

### `HRESULT CTopLevelWindow::UpdateIcon(void)` — 0x7FF72FA3A3C
Icon image sync. Object: `m_pIconImage` = CImage* at +0x220 (this[68]).
```
img = this->+0x220; if (!img) return S_OK;
wasEmpty = (dword[img+0xD8] == 0);                              // CImage field
hIcon = cwd->hIcon (cwd+0x78);
if (!(dword[this+0x268] & 0x10000) || hIcon == NULL) {          // icon not shown
    src = NULL; nowEmpty = true;
    hr = CImage::SetBitmapSource(img, NULL);                    // log 0x1348 on failure
    if (hr >= 0 && wasEmpty != nowEmpty) CVisual::SetDirtyFlags(this, 0x1000);   // NC positions dirty
} else {
    hr = CBitmapSource::Create(hIcon, this->+0x10 ->channel(+0x10) /*MIL_CHANNEL* */, &src);   // log 0x1346 on failure
    if (hr >= 0) { hr = CImage::SetBitmapSource(img, src); ... (same as above) }
}
if (src) Release(src);
return hr;
```
Note: `CBitmapSource::Create` takes the window's HICON and the MIL channel. When the icon is hidden it clears the image's source instead of freeing the image.

### `HRESULT CTopLevelWindow::UpdateEnvironmentMapViewPort(void)` — 0x7FF72FA3AFC
Positions the environment-map mesh (`m_pEnvMapMesh` +0x118, CMeshImage*) and environment image (`m_pEnvMapImage` +0x110, CImage*). Returns S_OK always (no error propagation).
```
if (env_mesh || env_img) {
    frame = (style & 0x40) ? s_rgpwfWindowFrames[0] : s_rgpwfWindowFrames[1];
    opacity = CDesktopManager::GetAdjustedEnvironmentMapOpacity(s_pDesktopManagerInstance, *(float*)(frame+0x4D4));
    rc = GetActualWindowRect(this, &tmp, 0, 0);
    InflateRect(&rc, -1, -1);
    left = rc.left;  right = max(rc.left, rc.right);
    top  = rc.top;   bottom = max(rc.top, rc.bottom);     // (pseudocode uses rc.bottom for top, same effect)
    w = max(0, right - rc.left);  h = max(0, top - rc.top);
    mirrored = dword[this+0x268] & 0x20000;
    desk = (RECT*)(s_pDesktopManagerInstance + 0x280);           // desktop RECT
    if (mirrored) left = 2*desk.left - w - rc.left + desk.right - 1;
    vx = (int)(((left + w/2 - desk.right/2 - desk.left)) * 0.125) + desk.left - left;   // (truncating)
    vy = desk.top - rc.top;                                       // the pseudocode's "*0.0" term is 0
    if (env_mesh) { CMeshImage::SetViewPort(env_mesh, {vx, vy, desk.right, desk.bottom}); CMeshImage::SetOpacity(env_mesh, opacity); }
    if (env_img) {
        sx = cwd->float[+0x8C];  sy = cwd->float[+0x90];          // DPI/scale factors
        vp = { floor(vx*sx+0.5), floor(vy*sy+0.5), floor(desk.right*sx+0.5), floor(desk.bottom*sy+0.5) };
        CImage::SetViewPort(env_img, vp);  CVisual::SetOpacity(env_img, opacity);
    }
}
return 0;
```
Floats at `cwd+0x8C` and `cwd+0x90` are per-axis scale factors.

OpenDWM (PORT10): the accent's environment map image (`+0x2E8`) gets the same viewport and opacity as `m_pEnvMapImage`,
and counts in the early return.

### `static WindowFrame *CTopLevelWindow::ChooseWindowFrame(uint styleMask, bool forceFrame) const` — 0x7FF72FA3D2C
Returns the `WindowFrame*` for the current state, or NULL when not needed (`!(styleMask & 6) && !forceFrame`). Index into `s_rgpwfWindowFrames` (data[index]):
```
idx = 2;                                                         // default
if (styleMask & 6 || forceFrame) {
    if (styleMask & 0x20) {                                      // maximized-type
        if (byte[cwd+0x1D3] >= 0 && !(styleMask & 0x40)) idx = 3;
    } else {
        if (byte[cwd+0x1D3] < 0 || (styleMask & 0x40)) { v6 = 4; idx = (styleMask & 0x200000) ? 6 : 0; }
        else                                           { v6 = 5; idx = (styleMask & 0x200000) ? 7 : 1; }
        if ((styleMask & 2) == 2) idx = v6;
    }
    return s_rgpwfWindowFrames[idx];
}
return NULL;
```
Frame indices 0..7 (8 entries). Pairs: `0` vs `1` (plain), `4` vs `5` (flag 0x2), `6` vs `7` (flag 0x200000), `2`/`3` (maximized) — see EnsureWindowFrames for the mapping to frame types.


### `HRESULT CTopLevelWindow::UpdateOcclusionHints(void)` — 0x7FF72FA3EA8
Rebuilds the occlusion-rectangle instruction on the content visual (`m_pContentVisual` +0xF0).
```
hr = CVisual::ClearInstructions(content)                           // error tag 0xDE1
if (hr >= 0 && (style & 6) && (m_marGlass.cxLeft|cxRight|cyTop|cyBottom) != 0 /* dwords 159..162 */) {
    if ((byte[cwd+0x1D1]) < 0) {                                   // sign bit (0x80) of byte cwd+0x1D1
        frame = ChooseWindowFrame(style, true);
        CGlassColorizationParameters p;                            // default ctor
        CDesktopManager::GetEffectiveGlassColorizationParameters(s_pDesktopManagerInstance,
            (byte[cwd+0x1D1] & 0x20) != 0, (style & 0x20) != 0   /* verified in asm */,
            0, frame->float[+0x4E4], &p);
        if (p.afterglowBalance (+0x0C) == 0 && p.blurBalance (+0x10) == 0) {   // asm 0x7FF72FA3F58 / 0x7FF72FCCA6A
            off = 2 * frame->int[+0x4E8] / 3;                       // two thirds of the corner radius
            R.left   = off + m_marOutside.cxLeftWidth;               // dwords 163..166 = m_marOutside (+0x28C)
            R.right  = off + m_marOutside.cxRightWidth;
            R.top    = off + m_marOutside.cyTopHeight;
            R.bottom = off + m_marOutside.cyBottomHeight;
            if (!(byte[+0xE0] & 4)) {                                   // no max-clip: take max with m_marClip
                R.left   = max(R.left,   m_marClip.cxLeft);           // dwords 167..170 = m_marClip (+0x29C)
                R.right  = max(R.right,  m_marClip.cxRight);
                R.top    = max(R.top,    m_marClip.cyTop);
                R.bottom = max(R.bottom, m_marClip.cyBottom);
            }
            hr = CDrawOcclusionRectangleInstruction::Create(&R, &instr);   // tag 0xE0D
            if (hr >= 0) hr = CVisual::AddInstruction(content, instr);     // tag 0xE0F
            Release(instr);
        }
    }
}
return hr;
```
(Verified in asm: the second flag argument is `style & 0x20`; the pseudocode's `v7` is that value.)

OpenDWM (PORT10): after the clear, a window whose accent is state 1 gets an occlusion rectangle over the whole content
visual (margins 0; traces 40041, 40042) and nothing else, as 10240's `CAccent::_AddOcclusionInstruction` hides what lies
under an opaque accent. Not when a clip limits the accent (`CWindowData::IsAccentClipped`: the window region with flag
0x10, or the rectangle of `DwmpUpdateAccentBlurRect`), nor with flag 8 (the window's monitor may be the one the fill
leaves out) or 0x800 (no fill), which 10240 tests too.

### `HRESULT CTopLevelWindow::UpdateBlurBehind(void)` — 0x7FF72FA3FB0
Maintains the blur/glass canvas `m_pBlurCanvas` (CCanvas* at +0x100, a child of the content visual +0xF0, inset 0 from parent) and its single `CDrawGlassInstruction`.
```
if (byte[cwd+0x1D0] & 0x10 && (m_marGlass dwords 159..162 nonzero)) {
    hr = UpdateNCAreaGeometry();                                    // 0x7FF72FAA610; tag 0xCCD; return on failure
    if (!m_pBlurCanvas /*+0x100*/) {
        hr = CCanvas::Create(channel, &m_pBlurCanvas);             // tag 0xCD1
        hr = CVisual::InsertChildAfter(content /*+0xF0*/, canvas, NULL);   // tag 0xCD6
        CVisual::SetInsetFromParent(canvas, {0,0,0,0});
    }
    if (dword[canvas+0xD8] == 0) {                                 // canvas has no instructions (CVisual m_instructions count, CVisual.md)
        hr = UpdateColorizationColor();                             // tag 0xCE1
        hr = CDrawGlassInstruction::Create(this->+0x238, +0x240, +0x248, +0x250,  /*4 CResource* */
                                           this->+0x260 /*CGlassColorizationResources* */, &instr);  // tag 0xCE9
        hr = CVisual::AddInstruction(canvas, instr);                 // tag 0xCEB
        Release(instr);
    }
} else if (m_pBlurCanvas) {
    hr = CVisual::ClearInstructions(m_pBlurCanvas);                // tag 0xCF5
}
return hr;
```
Note: when the canvas exists and already has content it is left alone; the glass instruction is only rebuilt if the canvas is empty.

OpenDWM (PORT10): a new blur canvas goes right above the accent canvas when there is one
(`InsertChildAfter(blur, m_pAccentCanvas)`); with none, at the bottom as in the original.

### `HRESULT CTopLevelWindow::UpdateColorizationColor(void)` — 0x7FF72FA4374
```
frame = ChooseWindowFrame(style, true);
if (m_pGlassColorRes /*+0x260*/ == NULL) {
    hr = CGlassColorizationResources::Create(channel, &m_pGlassColorRes);   // tag 0x6A8 on failure
    if (hr < 0) return hr;
}
hr = CDesktopManager::SetGlassColorizationColorResource(s_pDesktopManagerInstance, m_pGlassColorRes,
        (byte[cwd+0x1D1] & 0x20) != 0, (style & 0x20) != 0, 0, frame->float[+0x4E4]);   // tag 0x6B2 on failure
return hr;
```
`frame->float[+0x4E4]` is `m_colorizationAlpha` (f[313], theme int 2432 / 100; see WindowFrame layout).

### `HRESULT CTopLevelWindow::EnsureClientAreaNode(void)` — 0x7FF72FA47E0
Creates the client-area visual `m_pClientArea` (CClientArea* at +0x1F0) on demand.
```
if (m_pClientArea == NULL && dword[cwd+0x70] != 0) {        // cwd+0x70 = m_hSpriteRes: non-zero = redirected client content (CWindowData.md)
    hr = CClientArea::Create(channel, cwd, &m_pClientArea);          // tag 0x6CD
    hr = CVisual::InsertChildAfter(this->+0xE8 /*CVisual* parent, see field layout*/, m_pClientArea, NULL);   // tag 0x6D1
    CVisual::SetInsetFromParent(m_pClientArea, {0,0,0,0});
    if (byte[+0xE0] & 4) hr = UpdateClientAreaMaximizedClip();     // tag 0x6D8
}
return hr;
```
(`this[69]` = +0x228, the parent visual used as the insertion anchor; see field layout.)

### `HRESULT CTopLevelWindow::UpdateHighlights(void)` — 0x7FF72FA49B4
Builds the non-client highlight regions (GDI HRGN) and assigns them to five CMeshImage objects. Requires `m_pHighlightA` (+0x120, this[36]) and `m_pHighlightB` (+0x128, this[37]) to exist, otherwise returns S_OK.
Static one-time init (`dword_7FF72FE90AC` bit 0): fills the 9 HRESULT tags in globals `dword_7FF72FEA120..EA13C` (raw values -2147024882 = E_OUTOFMEMORY, -2147024888, -2147023446, -2147023441, -805306214, -805306067, -805306345, -805306300) used as MIL instrumentation tags.
```
hrgnShape = UpdateNCAreaHighlightGeometry(&hrgnShape);     // 0x7FF72FAA330, tag 0xED7 on failure
rc = GetActualWindowRect(this, &tmp, /*includeInvisible*/true, 0); InflateRect(&rc, -1, -1);
normalise rc.right/bottom >= left/top
w2 = (this+0x70)/2;                                           // half the visual width (x1)
// region A (top-left): [rc.left, min(rc.left + A.dx, w2)] x [rc.top, min(rc.top + A.dy, rc.bottom)]
//   A.dx = dword[mesh36+0x18], A.dy = dword[mesh36+0x1C]
hrgnA = CreateRectRgn(clamp(rc.left), clamp(rc.top), clamp(v13), clamp(v14));  // clamp to [-0x8000000, 0x7FFFFFF]
mesh48(+0x180).SetGeometry(hrgnA); mesh48.SetViewPort({rc.left, rc.top, 0, 0});
CombineRgn(hrgnA, hrgnA, hrgnShape, RGN_AND=1);
  -> mesh36.SetGeometry(hrgnA); mesh36.SetViewPort({rc.left, rc.top, 0, 0});
// region B (right side): x in [max(w2, rc.right - B.dx), rc.right], y in [rc.top, min(rc.bottom, rc.top + B.dy)]
hrgnB = CreateRectRgn(...);
mesh49(+0x188).SetGeometry(hrgnB); mesh49.SetViewPort(...); byte[mesh49+0x99] = 1;
CombineRgn(hrgnB, hrgnB, hrgnShape, RGN_AND);
  -> mesh37(+0x128).SetGeometry(hrgnB); SetViewPort(...); byte[mesh37+0x99] = 1;
  -> mesh35(+0x118, env map mesh).SetGeometry(hrgnShape);
cleanup: DeleteObject(hrgnShape/hrgnA/hrgnB)
```
GDI failures (CreateRectRgn/CombineRgn returning NULL/0) are converted with `HRESULT_FROM_WIN32(GetLastError())` (or the fallback `-2003304445` = 0x88980003 when that is >= 0; the MIL custom code), reported with tags 0xF01, 0xF04, 0xF12, 0xF16; on the fallback error the function returns E_OUTOFMEMORY (-2147024882) via CheckGUIHandleQuota. The `this+0x70` term is the CVisual width (see field layout, guess).

### `void CTopLevelWindow::UpdateSideHighlights(void)` — 0x7FF72FA4D70
Only when `m_pSideA` (+0x130) and `m_pSideB` (+0x138) both exist:
```
h = this->+0x74 (visual height) - m_marGlass.cyTop (dword161) - m_marGlass.cyBottom (dword162);  clamp >= 0
inset = { read from meshA+0x20..0x2C }; inset.cyBottom = m_marGlass.cyBottom - (int)(h * -0.75);
CMeshImage::SetInsetFromParent(meshA, inset)
inset = { read from meshB+0x20..0x2C }; inset.cyBottom = <same expression; asm reuses the same register value>;
CMeshImage::SetInsetFromParent(meshB, inset)
```
Verified in asm: the second mesh gets the same `cyBottomHeight` value (the register computed for the first call is reused), so both meshes use `m_marGlass.cyBottom - trunc(-0.75 * h)`.

### `HRESULT CTopLevelWindow::UpdatePinnedParts(void)` — 0x7FF72FA4E24
Lays out the 27 part meshes `m_rgpParts[27]` at `this+0x118 .. 0x1EF` (`this[35]..this[61]`, see the field layout) by giving each one an inset from the parent and, optionally, a fixed size. Always returns S_OK.
Symbols (all dword reads from the object, `gL..gB` = `m_marGlass` (+0x27C), `oL..oB` = `m_marOutside` (+0x28C), `P58..P61` = part sizes read from parts 23..26):
```
gL = d159 (+0x27C), gR = d160, gT = d161, gB = d162
oL = d163 (+0x28C), oR = d164, oT = d165, oB = d166
P58 = *(this[58]+0x18), P59 = *(this[59]+0x18)     // CMeshImage width  (+0x18)
P60 = *(this[60]+0x1C), P61 = *(this[61]+0x1C)     // CMeshImage height (+0x1C)   (0 when the part is NULL)
m_rgPartSizes (+0x2AC, 16 bytes) = {P58, P59, P60, P61}
```
Built table (27 entries, one per part; each entry = inset {cxLeft, cxRight, cyTop, cyBottom} plus size {cx, cy}; `INF` = 0x7FFFFFFF = "leave unset"). Derived by reading the pseudocode writes (the decompiler stores the table as a 24-byte-stride array starting at a stack struct; the indices below are the true entry numbers):
```
[ 0] part[35]: cxL=0        cxR=0      cyT=0      cyB=0      w=INF          h=INF
[ 1] part[36]: cxL=0        cxR=INF    cyT=0      cyB=INF    w=INF          h=INF
[ 2] part[37]: cxL=0        cxR=INF    cyT=0      cyB=INF    w=INF          h=INF
[ 3] part[38]: cxL=oL+1     cxR=INF    cyT=gT     cyB=INF    w=max(gL-oL-2,0) h=INF
[ 4] part[39]: cxL=INF      cxR=oR+1   cyT=gT     cyB=INF    w=max(gR-oR-2,0) h=INF
[ 5] part[40]: cxL=oL       cxR=INF    cyT=oT     cyB=INF    w=gL-oL      h=gT-oT
[ 6] part[41]: cxL=gL       cxR=gR     cyT=oT     cyB=INF    w=INF        h=gT-oT
[ 7] part[42]: cxL=INF      cxR=oR     cyT=oT     cyB=INF    w=gR-oR      h=gT-oT
[ 8] part[43]: cxL=oL       cxR=INF    cyT=gT     cyB=gB     w=gL-oL      h=INF
[ 9] part[44]: cxL=INF      cxR=oR     cyT=gT     cyB=gB     w=gR-oR      h=INF
[10] part[45]: cxL=oL       cxR=INF    cyT=INF    cyB=oB     w=gL-oL      h=gB-oB
[11] part[46]: cxL=gL       cxR=gR     cyT=INF    cyB=oB     w=INF        h=gB-oB
[12] part[47]: cxL=INF      cxR=oR     cyT=INF    cyB=oB     w=gR-oR      h=gB-oB
[13] part[48]: cxL=0        cxR=INF    cyT=0      cyB=INF    w=INF        h=INF
[14] part[49]: cxL=0        cxR=INF    cyT=0      cyB=INF    w=INF        h=INF
[15] part[50]: cxL=oL       cxR=INF    cyT=oT     cyB=INF    w=gL-oL      h=gT-oT
[16] part[51]: cxL=gL       cxR=gR     cyT=oT     cyB=INF    w=INF        h=gT-oT
[17] part[52]: cxL=INF      cxR=oR     cyT=oT     cyB=INF    w=gR-oR      h=gT-oT
[18] part[53]: cxL=oL       cxR=INF    cyT=gT     cyB=gB     w=gL-oL      h=INF
[19] part[54]: cxL=INF      cxR=oR     cyT=gT     cyB=gB     w=gR-oR      h=INF
[20] part[55]: cxL=oL       cxR=INF    cyT=INF    cyB=oB     w=gL-oL      h=gB-oB
[21] part[56]: cxL=gL       cxR=gR     cyT=INF    cyB=oB     w=INF        h=gB-oB
[22] part[57]: cxL=INF      cxR=oR     cyT=INF    cyB=oB     w=gR-oR      h=gB-oB
[23] part[58]: cxL=oL-P58   cxR=INF    cyT=oT     cyB=oB     w=INF        h=INF
[24] part[59]: cxL=INF      cxR=oR-P59 cyT=oT     cyB=oB     w=INF        h=INF
[25] part[60]: cxL=oL-P58   cxR=oR-P59 cyT=oT-P60 cyB=INF    w=INF        h=INF
[26] part[61]: cxL=oL-P58   cxR=oR-P59 cyT=INF    cyB=oB-P61 w=INF        h=INF
```
(Entries 0..26 follow the decompiler's writes exactly; the 3x3-grid reading of entries 5..12 (corners/edges around a centre) is an interpretation. Entries 13..22 repeat the pattern of 0..12 with one set of margins; entries 23..26 use the part sizes P58..P61.)

Loop (after the table is filled):
```
for i in 0..26:
    part = this[35+i];
    if (part) {
        CMeshImage::SetInsetFromParent(part, margins_i);            // {cxL,cxR,cyT,cyB} as above
        if (w_i != INF) CMeshImage::SetSize(part, {w_i, part->cy});   // cy at +0x1C
        if (h_i != INF) CMeshImage::SetSize(part, {part->cx, h_i});   // cx at +0x18
    }
```
`CMeshImage` layout used here: size (cx) at +0x18, size (cy) at +0x1C, byte +0x99 is a flag set elsewhere (UpdateHighlights), inset-from-parent (MARGINS) at +0x20..+0x2C (`m_insetFromParent`, see `CMeshImage.md`).


### `HRESULT CTopLevelWindow::UpdateButtonVisuals(const WindowFrame *frame)` — 0x7FF72FA5550
Creates the four caption buttons on demand and gives each one its visual-state bitmap arrays from the frame. Button slots: `m_rgpButtons[0..3]` at this+0x1F8, 0x200, 0x208, 0x210 = `[0]` Help, `[1]` Minimize, `[2]` Maximize, `[3]` Close (see EnsureNonClientAreaButton).
```
hr = EnsureNonClientAreaButton(this, 1);  // Minimize  (fail: tag 0x889)
hr = EnsureNonClientAreaButton(this, 2);  // Maximize  (fail: 0x88A)
hr = EnsureNonClientAreaButton(this, 3);  // Close     (fail: 0x88B)
hr = EnsureNonClientAreaButton(this, 0);  // Help      (fail: 0x88C)
if (s_iDpiIndex == -1) { ...compute (see below)... }
if (frame == NULL) return hr;             // nothing else to do
dpi = s_iDpiIndex;                        // 0..3
D = frame + 0x90 + 0xA0 * dpi             // DPIImages[dpi] (160 bytes, 5 CBitmapSourceArray)
```
s_iDpiIndex computation (static, once, `-1` = not computed; the value ends up 0..3):
```
f0   = s_rgpwfWindowFrames[0]                                   // WindowFrame*
e    = f0.arr@0x40 .data[0]                                      // CBitmapSource* (frame array #2, element 0)
v25  = e.dword[0x48] + e.dword[0x4C]
v26  = floor(desk.dword[+0x9C] * 0.95238096 + 0.5)               // round(x / 1.05)
for (v = 0; v < 3; ++v)
    if (v25 + DPIImages[v+1] .arr@0x00 .data[0]->dword[+0x1C] > v26) break;   // DPIImages[] = f0 + 0x90 + 0xA0*k
s_iDpiIndex = v;
```
(The pseudocode's `s_rgpwfWindowFrames` is read as the element-array pointer, so `[0]`/`[8]` are element indices.)
Button visual selection (pointer arguments are `CBitmapSourceArray*`, 32-byte DynArray objects in the frame/DPI structs):
- Minimize (`this[64]`, if exists): `SetVisualStates(btn, arg1, arg2, arg3)` with `arg1 = (style & 0x800) ? frame+0x00 : frame+0x20`; `arg2 = (style & 0x40000) ? D+0x80 : D+0x60`; `arg3 = frame.qword[0x88]`. On failure (tag 0x8BB) return.
- Maximize (`this[65]`): `arg1 = frame+0x00`; `arg2 = (style & 0x20) ? D+0x80 : D+0x40`; `arg3 = frame.qword[0x88]`. (Tag 0x8C6.)
- Close (`this[66]`): `arg1 = (style & 0xB00) == 0 ? frame+0x60 : frame+0x40`; `arg2 = D+0x00`; `arg3 = frame.qword[0x80]`; on failure (0x8D2) return. Then if `byte[cwd+0x1D0] < 0` → `CButton::SetGhost(close)`.
- Help (`this[63]`): `SetVisualStates(btn, frame+0x20, D+0x20, frame.qword[0x88])` (0x8E0); on success `CButton::SetReverseRTLMirror(btn, (dword[cwd+0xF4] & 8) != 0)`.
All four `SetVisualStates(CButton*, CBitmapSourceArray* a, CBitmapSourceArray* b, CBitmapSource* c)` calls take the same argument shape; the CButton reads the arrays as state-indexed bitmap lists (exact indexing to be documented in CButton).

### `HRESULT CTopLevelWindow::EnsureNonClientAreaButton(ButtonType type)` — 0x7FF72FA56F8
ButtonType: 0 = Help, 1 = Minimize, 2 = Maximize, 3 = Close. Uses a 3-DWORD-per-type table `dword_7FF72FE3260[3*type + {0,1,2}]`:
`[0]` = style mask bit that makes the button exist, `[1]` = style mask bit that makes it enabled, `[2]` = value stored at CButton+0xA8 (its hit-test code). Values (peek.py, `dword_7FF72FE3260`): Help `{0x800, 0x8000, 21 HTHELP}`, Minimize `{0x100, 0x1000, 8 HTMINBUTTON}`, Maximize `{0x200, 0x2000, 9 HTMAXBUTTON}`, Close `{0x400, 0x4000, 20 HTCLOSE}`.
```
if (dword[+0x268] & T[3*type+0]) {                                  // button wanted
    slot = &m_rgpButtons[type];                                     // this+0x1F8 + 8*type
    if (*slot) { CButton::SetEnabled(*slot, (T[3*type+1] & style) != 0); return S_OK; }
    btn = ProcessHeap->Alloc(384 bytes) -> CButton::CButton(btn);   // 0x180-byte object
    btn->vtbl[+8](channel)  /* Initialize(MIL_CHANNEL*) */          // failure: tag 0x15
    *slot = btn;   (on failure: release and return the HRESULT)
    hr = CVisual::AddChild(this->+0xF8 /*CMesh2DVisual*/, btn, 1);  // failure: tag 0x90A
    btn->+0xA8 = T[3*type+2];
    CButton::SetEnabled(btn, (T[3*type+1] & style) != 0);
    return S_OK;
} else if (*slot) {                                                 // button not wanted any more
    hr = CVisual::RemoveChild(this->+0xF8, *slot);                  // failure: tag 0x915 (2325)
    Release(*slot); *slot = NULL;
}
return S_OK;
```
(Pseudocode-level details: the `this + 8*type == -504` guard returns E_INVALIDARG `0x80070057`; allocation failure gives E_OUTOFMEMORY.)

### `HRESULT CTopLevelWindow::UpdateWindowVisuals(void)` — 0x7FF72FA57A8
Top-level NC visual sync: creates/removes the 27 part meshes and sets their bitmaps, opacities, hidden margins, the icon image, the title text, and finally the client area node. Called from UpdateMarginsAndStyle.
```
frame = ChooseWindowFrame(style, false)                           // 0x7FF72FA3D2C
active = (style & 6) != 0;   // a frame (normal or tool window)   mirror = (style & 0x20000) != 0;
content(+0xF0)->SetRTLMirror(mirror);   m_pNCRoot(+0x230)->SetRTLMirror(mirror);
prev = NULL
for i in 0..26:                                                    // part = this[35+i]
    if (active) {
        if (!part) {                                                // create (fail tag 0x706)
            CMeshImage::Create(channel, &part);
            CMesh2DVisual::InsertAfterMeshImage(this->+0xF8, part, prev);   // tag 0x70C
        }
        bmp = frame ? GetWindowFramePart(frame, i) : NULL;          // 0x7FF72FA9B78
        CMeshImage::SetBitmapSource(part, bmp);
        if (i - 23 > 3 || (byte[desk+0x12]) ) {                    // parts 23..26 only when desk flag set
            size = bmp ? bmp+0x18 (CBitmapSource size, tagSIZE) : {0,0};
            CMeshImage::SetSize(part, size);
            prev = part;
        } else {                                                    // parts 23..26 removed
            CMeshImage::DisconnectFromParent(part); Release(part); part = NULL;
        }
        active_prev = active;                                       // (pseudocode's v7 = v44)
    } else if (part) {                                              // not active: remove every part
        CMeshImage::DisconnectFromParent(part); Release(part); part = NULL;
    }
IsSheet = IsSheetOfGlass();
if (frame) {
    if (env_mesh(this[35])) SetOpacity(env_mesh, GetAdjustedEnvironmentMapOpacity(desk, frame.f[0x4D4]));
    if (env_img(this[34]))  UpdateEnvironmentMapVisuals(this, env_img, true);   // 0x7FF72FB51E8
    this[36] (hl A) SetOpacity(frame.f[0x4D8]);   this[37] (hl B) SetOpacity(frame.f[0x4DC]);
    this[48]        SetOpacity(frame.f[0x4D8]);   this[49]        SetOpacity(frame.f[0x4DC]);
    this[38] (sideA) SetOpacity(IsSheet ? 0 : frame.f[0x4E0]);
    this[39] (sideB) SetOpacity(IsSheet ? 0 : frame.f[0x4E0]);
}
if (active) {                                                        // SetHiddenMargins(part, code) — code = cell-hide mask
    if (IsSheet) {  this[40]:10, [41]:8, [42]:9, [43]:2, [44]:1, [45]:6, [46]:4, [47]:5,
                    [50]:10, [51]:8, [52]:9, [53]:2, [54]:1, [55]:6, [56]:4, [57]:5 }   // verified in asm: codes are edge flags 1=left 2=right 4=top 8=bottom
    else            { parts 40..47, 50..56 -> 0 ; [57]:0 }
}
hr = UpdateButtonVisuals(this, frame)                              // fail: tag 0x794 (1940)
if (style & 0x10080) {                                               // icon present (0x10000 = icon shown, 0x80)
    if (!icon /*this+0x220*/) {
        CImage::Create(channel, &icon);                             // tag 0x7A2
        CVisual::InsertChildAfter(content, icon, this[31]);          // tag 0x7A3
        SetDirtyFlags(0x20000);
    }
    *(DWORD*)(icon+0xA8) = ((style & 0x80) | 0x100) >> 7;           // 2 or 3 (z-order/kind)
    icon->SetRTLMirror(mirror);
} else if (icon) {
    CVisual::RemoveChild(icon->parent /*+0x18*/, icon);             // tag 0x7AA
    SetDirtyFlags(0x1000);
    Release(icon); icon = NULL;
}
if (style & 8) {                                                     // caption text
    if (!text /*this+0x218*/) {
        text = CText::CText(ProcessHeap->Alloc(400));                // 0x190-byte object
        text->vtbl[+0x98](channel, 0);                               // Initialize (tag 0x15)
        CText::SetTopLevelWindow(text, this);
        CVisual::InsertChildAfter(this[31], text, NULL);            // tag 0x7AB (1979)
        SetDirtyFlags(0x10000);
    }
    if (frame) {
        CText::SetColor(text, frame.dword[0x4C0]);
        CText::SetGlowImage(text, frame.qword[0x4C8]);
        CText::SetGlowOpacity(text, frame.f[0x4D0]);
    }
    CText::SetFont(text, (LOGFONTW*)(desk + 0xA0));
    text->SetRTLMirror(mirror);
    CText::SetRTLReading(text, style & 0x80000);
    CText::SetReverseAlignment(text, style & 0x100000);
} else if (text) {
    CVisual::RemoveChild(this[31], text);                           // tag 0x7D0
    Release(text); text = NULL;
}
return EnsureClientAreaNode();                                        // 0x7FF72FA47E0 (fail tag 0x800)
```
Notes: `frame.f[k]` means float at byte offset 4k of the WindowFrame (the frame's 0x4C0+ region is documented in the WindowFrame section). `style` = `dword[this+0x268]`. The pseudocode's `v7` (loop flag) is the active flag `style & 2` / `style & 6` test (verified in asm), and the second `SetRTLMirror` argument is `style & 0x20000` (verified: both calls use the same mirror bit).


### `HRESULT CTopLevelWindow::UpdateNCAreaPositionsAndSizes(void)` — 0x7FF72FA5AC8
Positions the non-client children (NC root `m_pNCRoot` +0x230, icon, title, four caption buttons) and then the part meshes. Uses the margin structures from the field layout: `inf` = `m_marInflation` (+0x26C), `ch` = the active clip set (`m_marClip` +0x29C if `byte[+0xE0]&4`, else `m_marOutside` +0x28C).
```
if (m_pClientArea) {                                         // client area exists
    m_pNCRoot.SetInsetFromParentLeft (inf.cxLeft);           // dword 155
    m_pNCRoot.SetInsetFromParentTop  (inf.cyTop);            // dword 157
    m_pNCRoot.SetInsetFromParentRight(inf.cxRight);          // dword 156
    m_pNCRoot.SetInsetFromParentBottom(inf.cyBottom);        // dword 158
    if (this[33]) this[33]->SetInsetFromParent(&m_pNCRoot->inset /*+0x78*/);
}
w      = inf.cxRight > 0 ? inf.cxRight : cwd.dword[+0x60];   // else the DPI-scaled border thickness
left   = inf.cxLeft;                                         // running x cursor (v4)
chsel  = ch (MARGINS*)
rightCursor = max(chsel.cxRight + 2, w - 2);                 // v7, passed as int* to the buttons
if (style & 2) {                                             // tool-window frame
    btnH = desk.dword[+0x100];                                // iSmCaptionHeight
} else {
    capH = floor(desk.dword[+0x9C] * 0.95238096 + 0.5);      // round(caption / 1.05)
    btnH = min(m_marGlass.cyTop - chsel.cyTop, capH); if (btnH < 0) btnH = 0;   // d161 (+0x284), not inf: an app that removes its caption (WM_NCCALCSIZE) and extends glass over it still gets buttons
}
top = chsel.cyTop;
if (tool frame)                top = max(top, inf.cyTop - btnH - 4);
else if (ch is clip && m_marClip.cyTop > m_marOutside.cyTop) top -= 1;
else                           top += 1;
UpdateNCAreaButton(3 /*Close*/,    btnH, top, &rightCursor);   // tags 0xB4D
UpdateNCAreaButton(2 /*Maximize*/, btnH, top, &rightCursor);   // 0xB4E
UpdateNCAreaButton(1 /*Minimize*/, btnH, top, &rightCursor);   // 0xB4F
UpdateNCAreaButton(0 /*Help*/,     btnH, top, &rightCursor);   // 0xB50
if (m_pIcon /*this+0x220*/) {
    iconCx = iconCy = 0;
    if (hIcon(cwd+0x78) != 0 || !(style & 0x10000)) { iconCx = GetSystemMetrics(SM_CXSMICON=49); iconCy = GetSystemMetrics(SM_CYSMICON=50); }
    m_pIcon->SetSize({iconCx, iconCy});                       // vtbl+0x38 (CVisual::SetSize), tag 0xB61
    m_pIcon->SetInsetFromParentTop(chsel.cyTop + (inf.cyTop - m_pIcon.h(+0x74) - chsel.cyTop) / 2);
    m_pIcon->SetInsetFromParentLeft(left);
    if (m_pIcon.w(+0x70) > 0) left += m_pIcon.w + 5;          // icon width + 5 px gap
}
if (m_pTitle /*this+0x218*/) {
    m_pTitle->SetInsetFromParentTop(chsel.cyTop);
    m_pTitle->SetInsetFromParentLeft(left);
    m_pTitle->SetInsetFromParentRight(rightCursor);          // after the buttons consumed their widths
    m_pTitle->SetSize({m_pTitle.w(+0x70), inf.cyTop - chsel.cyTop});   // tag 0xBA4
    *(POINT*)(m_pTitle + 0x188) = {-chsel.cxLeft, -chsel.cyTop};       // CText::m_glowInset
}
return UpdatePinnedParts();                                  // 0x7FF72FA4E24 (tag 0xBAC)
```
(`CVisual::SetInsetFromParent*` set the visual's inset at +0x78..+0x84; `SetSize` is `vtbl[7]`.)

### `HRESULT CTopLevelWindow::UpdateNCAreaButton(ButtonType type, int btnH, int top, int *rightCursor)` — 0x7FF72FA5E14
If `m_rgpButtons[type]` is NULL, returns S_OK. Otherwise (verified against the disassembly):
```
tool = (style & 2) == 2          // tool-window frame: square buttons
if (active) { width = height = desk.dword[+0x100]; }                        // both dimensions: iSmCaptionHeight
else {
    factor = (type == 3) ? 2.3333333 : (type == 1 && m_rgpButtons[0] == NULL) ? 1.3809524
           : (type == 0) ? 1.3809524 : 1.2857143;                           // float constants at 0x..2B0/2B4/2B8
    width  = floor(desk.dword[+0x9C] * factor + 0.5);                       // iCaptionHeight scaled; double math, floor(x+0.5)
    height = btnH;                                                          // the caller's button height
}
btn.SetInsetFromParentTop(top);
btn.SetInsetFromParentRight(*rightCursor);
btn->vtbl[+0x38](width, height);                                            // CVisual::SetSize (tag 0xBEA on failure)
*rightCursor += btn.+0x70;                                                  // consume the width (only when SetSize succeeded)
```
Buttons are laid out right-to-left in the call order Close, Maximize, Minimize, Help. For a tool-window frame the caller's `btnH` is ignored (replaced by `desk+0x100`).

### `RECT CTopLevelWindow::GetActualWindowRect(bool normalise, bool useClip) const` — 0x7FF72FA8EBC
```
r = cwd.rect (cwd+0x30: left, top, right, bottom);
if (normalise) OffsetRect(&r, -r.left, -r.top);             // move to (0,0)
M = (byte[+0xE0] & 4) && useClip ? m_marClip (+0x29C) : m_marOutside (+0x28C);
r.left += M.cxLeft; r.right -= M.cxRight; r.top += M.cyTop; r.bottom -= M.cyBottom;
return r;
```
Because `m_marOutside` values are <= 0, this returns the window rectangle expanded by the outside glass inflation.

### `static CBitmapSource *CTopLevelWindow::GetWindowFramePart(WindowFrame *frame, uint i)` — 0x7FF72FA9B78
Returns part `i` (0..26) from the frame's `[27][2]` table at `frame+0x310 + 16*i`:
```
p = frame.qword[0x310 + 16*i];                         // primary
if (!byte[desk+0x12] && frame.qword[0x318 + 16*i]) p = frame.qword[0x318 + 16*i];   // alternate when desk flag clear
return p;
```

### `HRESULT CTopLevelWindow::UpdateNCAreaHighlightGeometry(HRGN *out)` — 0x7FF72FAA330
Builds the NC "ring" region (outer rounded rect minus the client-glass hole). Same static-init pattern as UpdateHighlights (9 HRESULT tags at globals `dword_7FF72FEA170..18C`; the constants are the same values as in UpdateHighlights). `w = this+0x70`, `h = this+0x74` (visual size).
```
frame = ChooseWindowFrame(style, true);   r = 2 * frame.dword[+0x4E8];    // corner size
// outer: [oL+1, oT+1] .. [max(w-oR-1, oL+1)+1, max(h-oB-1, oT+1)+1]
outer = CreateRoundRectRgn(oL+1, oT+1, max(w-oR-1, oL+1)+1, max(h-oB-1, oT+1)+1, r, r);   // (tag 0x12E8 on failure)
hr = ApplyMaximizedClip(this, outer);                               // tag 0x12EA
if (IsSheetOfGlass()) hole = NULL;
else {
    // hole = RR( gL-1, gT-1, max(gL-1, w-gR+1)+1, max(gT-1, h-gB+1)+1 , 2, 2 )
    hole = CreateRoundRectRgn(gL-1, gT-1, max(gL-1, w-gR+1)+1, max(gT-1, h-gB+1)+1, 2, 2);   // tag 0x12FD
    CombineRgn(outer, outer, hole, RGN_DIFF /*4*/);                  // tag 0x12FF
}
*out = outer;  (ownership to caller; outer = NULL here)
DeleteObject(hole);
return hr;
```
Field use: `gL..gB` = m_marGlass (+0x27C), `oL..oB` = m_marOutside (+0x28C), `w,h` = visual size (+0x70,+0x74). The `frame.dword[+0x4E8]` corner value is the same one used by UpdateOcclusionHints.

### `HRESULT CTopLevelWindow::ApplyMaximizedClip(HRGN rgn)` — 0x7FF72FAA5A4
Only when `byte[+0xE0] & 4` (maximized clip active). Intersects `rgn` with `[clipL, clipT, max(w-clipR, clipL), max(h-clipB, clipT)]`, where clip = `m_marClip` (+0x29C: cxLeft=dword167, cxRight=168, cyTop=169, cyBottom=170). Uses `CreateRectRgn` + `CombineRgn(rgn, rgn, rect, RGN_AND)`. Returns S_OK when the flag is clear (rgn untouched).

### `HRESULT CTopLevelWindow::UpdateNCAreaGeometry(void)` — 0x7FF72FAA610
Computes the four glass-region geometries (`CResource*`) that the blur/glass instructions draw with: top band, left band, right band and bottom band. Each is produced with `ResourceHelper::CreateGeometryFromHRGN(hrgn, &slot)`.
```
frame = ChooseWindowFrame(style, true);
x1 = GetActualWindowRect(normalise=true, useClip=false);            // window rect grown by m_marOutside
gTopY = x1.top  + (gT - oT)        // client glass top   (v5)
gLeftX= x1.left + (gL - oL)        // client glass left  (v66)
gRightX = x1.right - (gR - oR)     // client glass right (v68)
gBotY = x1.bottom - (gB - oB)      // client glass bottom (v6)
mid  = max(gTopY, gBotY)           // (v65 == v67)
botTop = max(gBotY, 0)             // (v74)
OR = CreateRoundRectRgn(x1.left, x1.top, x1.right+1, x1.bottom+1, 2*f[0x4E8], 2*f[0x4E8]);   // tag 0x128C
ApplyMaximizedClip(OR);                                                                        // tag 0x128E

// 1. top band:    RECT(x1.left, x1.top,   x1.right,   gTopY)   AND OR  -> CreateGeometryFromHRGN -> this[71] (+0x238)
// 2. bottom band: RECT(x1.left, botTop,   x1.right,   x1.bottom) AND OR -> CreateGeometryFromHRGN -> this[74] (+0x250)
// 3. left band:   RECT(x1.left, gTopY,    gLeftX,     mid)               -> ApplyMaximizedClip -> CreateGeometryFromHRGN -> this[72] (+0x240)
// 4. right band:  RECT(gRightX, gTopY,    x1.right,   mid)               -> ApplyMaximizedClip -> CreateGeometryFromHRGN -> this[73] (+0x248)
DeleteObject(OR), DeleteObject(RectRgn) etc. on the way out
```
Order of the four geometry slots matches the argument order of `CDrawGlassInstruction::Create(this[71], this[72], this[73], this[74], ...)` in UpdateBlurBehind, i.e. (top, left, right, bottom). Failures are logged with tags 0x1293..0x12AE (CreateRectRgn/CombineRgn) and 0x1296..0x12AA (CreateGeometryFromHRGN); returned HRESULT follows the same HRESULT_FROM_WIN32 / fallback convention as UpdateHighlights.


### `HRESULT CTopLevelWindow::UpdateLayout(void)` — 0x7FF72FAFBB0 (vtable +0x30, overrides CVisual)
```
hr = content(+0xF0)->vtbl[+0x38](&this->size /*+0x70*/);     // CVisual::SetSize on the content visual (tag 0x11B7)
if (hr >= 0) hr = CVisual::UpdateLayout(this);                 // base layout (tag 0x11B9)
return hr;
```

### `HRESULT CTopLevelWindow::UpdateClientAreaBounds(void)` — 0x7FF72FAFED4
Sends the client-area bounds to dwmcore as a 56-byte resource command.
```
hr = EnsureClientAreaNode();                                    // tag 0x145A
if (hr >= 0 && m_pClientArea /*+0x1F0*/) {
    msg = { DWORD opcode = 46; DWORD handle /*set by Send*/;
            RECT rcWindow  = cwd.m_rcWindow  /*+0x9C*/;        // msg+0x08
            RECT rcClient  = cwd.m_rcClient  /*+0xAC*/;        // msg+0x18
            RECT rcContent = cwd.m_rcContent /*+0xBC*/; };     // msg+0x28   (56 bytes total)
    hr = CResource::Send(m_pClientArea->+0x10 /*CResource*/, &msg, 0x38);   // tag 0x1469
}
return hr;
```
(Opcode 46 is `MILCMD_WINDOWNODE_SETBOUNDS`. The three RECTs are `CWindowData`'s window, client and content rectangles (asm 0x7FF72FAFF2B..0x7FF72FAFF52 copies them to `rsp+var_40/30/20`, right after the opcode and handle). dwmcore's `CWindowNode::ProcessSetBounds` (dwmcore 0x7FF4E0E0E00) compares the size of the third with the node's previous one to detect a resize of the redirected surface.)

### `HRESULT CTopLevelWindow::UpdateClientBlur(void)` — 0x7FF72FAFFA4
Client-area blur (the "blur behind the client area" / glass hole) canvas `m_pClientBlurCanvas` (CCanvas* +0x108) and environment image `m_pEnvMapImage` (+0x110). Dirty bit 0x80000.
```
if (!(byte[cwd+0x1D1] & 0x10)) {                                 // client blur disabled
    if (this[33]) ClearInstructions(this[33]);                    // tag 0xD8E
    if (this[34]) SetIsVisible(this[34], false);                  // tag 0xD93
    return;
}
if (cwd.qword[+0x100] != NULL) {                                  // a custom region exists
    Release(this[75] /*+0x258*/), this[75] = NULL;
} else {
    w  = max(0, cwd.d[+0xA4] - cwd.d[+0x9C]) ... (as computed)   // see note
    x  = cwd.d[+0xDC];  y = cwd.d[+0xE4];
    wx = max(0, max(0, w) - cwd.d[+0xD0] - cwd.d[+0xCC] - cwd.d[+0xE0] - x);
    hy = max(0, h - cwd.d[+0xD8] - cwd.d[+0xD4] - cwd.d[+0xE8] - y);     // h = max(0, cwd.d[+0xA8]-cwd.d[+0xA0])
    CreateRectangleGeometry(x, y, wx, hy, &this[75]);             // tag 0xD2E
}
if (!this[33]) {                                                  // create canvas
    CCanvas::Create(channel, &this[33]);                          // tag 0xD3B
    CVisual::InsertChildAfter(content, this[33], this[32]);       // tag 0xD3D (after the BlurBehind canvas)
    if (this[70]) CVisual::SetInsetFromParent(this[33], &this[70]->inset);
    if (!this[34]) {
        CImage::Create(channel, &this[34]);                       // tag 0xD49
        CVisual::SetInsetFromParent(this[34], {0,0,0,0});
        UpdateEnvironmentMapVisuals(this, this[34], true);
    }
    CVisual::AddChild(this[33], this[34], 1);                     // tag 0xD51
    UpdateWindowScale();
}
if (this[33]->dword[+0xD8] == 0) {                                // canvas empty: (re)build its glass
    geomSrc = cwd.qword[+0x100] ? cwd.qword[+0x100] : this[75];
    hr = (cwd.qword[+0x18] /*IDwmWindow*/)->GetBlurBehindGeometry(&hrgn);   // vt+0x100, tag 0xD5F
    if (hrgn) {
        g1 = ResourceHelper::CreateGeometryFromHRGN(hrgn);        // tag 0xD64
        g2 = ResourceHelper::CreateCombinedGeometry(g1, geomSrc, 1 /*intersect*/); // tag 0xD70
    } else g2 = geomSrc (AddRef);
    UpdateColorizationColor();                                    // tag 0xD77
    instr = CDrawGlassInstruction::Create(g2, NULL, NULL, NULL, this[76], ...);   // tag 0xD7F
    CVisual::AddInstruction(this[33], instr);                     // tag 0xD81 (3457)
    CImage::SetGeometry(this[34], g2);                            // tag 0xD86 (3462)
    CVisual::SetIsVisible(this[34], true);                        // tag 0xD87 (3463)
    Release g1/g2/instr
}
return hr;
```
(`cwd.d[+0xNN]` is the CWindowData dword at byte offset NN; the rectangle formula is transcribed from the pseudocode and the field meanings are open questions.)

OpenDWM (PORT10): a new client-blur canvas goes after the blur canvas, or after the accent canvas when there is no blur
canvas (a popup with blur behind and an accent), so the accent stays below it.

### `void CTopLevelWindow::OnBlurBehindUpdated(void)` — 0x7FF72FB0020
`if (this[33]) ClearInstructions(this[33]);` then `SetDirtyFlags(0x80000)`. Dirty bit 0x80000 = client blur dirty (UpdateClientBlur).


### `void CTopLevelWindow::UpdateWindowRegion(void)` — 0x7FF72FB0098
Applies the window region (`SetWindowRgnEx(hwnd, rgn, 1)`) equal to the client rect shrunk by the glass/inset margins, scaled by the window scale. Called from ValidateVisual when `!(byte[+0xE0]&0x20)` and margins/style/flags changed.
```
if (cwd.qword[+0x28] /*HWND*/) {
    m = (byte[+0xE0]&4) ? m_marClip(+0x29C) : m_marOutside(+0x28C);
    rc = cwd.rect2 (cwd+0x9C .. +0xAB: left, top, right, bottom);
    sx = cwd.float[+0x8C];  sy = cwd.float[+0x90];      // window scale (not the visual scale at 0x94/0x98)
    if (|sx| >= 1.19e-6) {
        if (m.cxLeft  < 0) rc.left  += round(m.cxLeft  / sx);
        if (m.cxRight < 0) rc.right -= round(m.cxRight / sx);
    }
    if (|sy| >= 1.19e-6) {
        if (m.cyTop    < 0) rc.top    += round(m.cyTop    / sy);
        if (m.cyBottom < 0) rc.bottom -= round(m.cyBottom / sy);
    }
    same = EqualRect(&rc, cwd+0x9C);
    if (!(byte[+0xE0] & 2) || !same) {
        rgn = same ? NULL : CreateRectRgnIndirect(&rc);
        if (!SetWindowRgnEx(hwnd, rgn, 1) && rgn) DeleteObject(rgn);
        byte[+0xE0] = (byte[+0xE0] & ~2) | (same ? 2 : 0);      // bit 0x2 = "window region in sync with rect"
    }
}
```
`round(x)` is `(int)floor(x + 0.5f)` (float). `SetWindowRgnEx` is a DWM/USER import (not a public USER32 export; signature `(HWND, HRGN, BOOL)`, returns BOOL).

### `void CTopLevelWindow::OnGDISurfaceChange(void)` — 0x7FF72FB01D0
`SetDirtyFlags(0x2000000)`. Bit 0x2000000 = GDI surface dirty (UpdateGDISurface).

### `HRESULT CTopLevelWindow::UpdateGDISurface(void)` — 0x7FF72FB01FC
```
if (m_pClientArea /*+0x1F0*/) {
    msg = { int opcode = 50; int 0; int surfaceVal = *(cwd.+0x110 ->dword[+0x18]) };   // 12 bytes
    hr = CResource::Send(m_pClientArea->+0x10, &msg, 12);                            // tag 0x148A
} else { hr = E_OUTOFMEMORY; log(0x1483); }                                          // as coded
return hr;
```
(opcode 50 = GDI surface update to dwmcore; the value is the handle at +0x18 of `cwd+0x110`, which CWindowData.md names `m_pGdiSurface`, a CResource.)

### `HRESULT CTopLevelWindow::OnWindowSizeUpdated(void)` — 0x7FF72FB0270
```
w = max(0, cwd.d[+0x38] - cwd.d[+0x30]);       // window rect (cwd+0x30) width
h = max(0, cwd.d[+0x3C] - cwd.d[+0x34]);       // height
hr = this->vtbl[+0x38](this, {w, h});          // virtual CVisual::SetSize (tag 0x4E7 on failure)
if (hr >= 0) NotifyMouseLeave();
return hr;
```

### `void CTopLevelWindow::OnOffsetUpdated(void)` — 0x7FF72FB03F4
`CVisual::SetOffset(this, POINT{cwd.d[+0x30], cwd.d[+0x34]})` (window rect top-left), then `NotifyMouseLeave()`.

### `HRESULT CTopLevelWindow::UpdateInputTransform(void)` — 0x7FF72FB0470
Pushes the window scale to win32k as the window's input/transform matrix. Dirty bit (ValidateVisual's `inputXformDirty`) is set when bit 0x40000 (window scale) was processed.
```
hr = 0;
if (cwd.qword[+0x28] /*HWND*/) {
    dx = cwd.float[+0x8C] - 1;  dy = cwd.float[+0x90] - 1;
    identity = |dx| < 1.19e-6 && |dy| < 1.19e-6;
    if (!(byte[+0xE0] & 1) || !identity) {
        D2DMatrixScaling(&m, cwd.float[+0x8C], cwd.float[+0x90], 1.0);
        if (!(g_bUpdateWindowTransformOnce & 1)) { init 3 HRESULT tags (dword_7FF72FECD40..48) }
        if (UpdateWindowTransform(hwnd, &m, TRUE)) {                       // win32k, returns BOOL
            byte[+0xE0] = (byte[+0xE0] & ~1) | identity;                   // bit 0x1 = "transform = identity/applied"
        } else {
            e = GetLastError(); hr = HRESULT_FROM_WIN32(e) (or -2003304445 if that is >= 0);  // log tag 0x1403
            if (hr == -2147023496 || hr == -2147024809 || hr == -2147024891) hr = 0;   // E_INVALIDARG, E_ACCESSDENIED, ... treated as success
        }
    }
}
return hr;
```

### `void CTopLevelWindow::OnClientAreaUpdated(void)` — 0x7FF72FB0828
`SetDirtyFlags(0x400000)` (client area bounds; ValidateVisual's step via UpdateMarginsAndStyle).

### `void CTopLevelWindow::OnWindowScaleUpdated(void)` — 0x7FF72FB0838
`SetDirtyFlags(0x40000)`. Bit 0x40000 = window scale dirty (UpdateWindowScale + inputXformDirty).

### `void CTopLevelWindow::OnClientGlassUpdated(void)` — 0x7FF72FB0848
`SetDirtyFlags(0x4000)`. Bit 0x4000 = client glass dirty (also snapshot-tested for the blur path).

### `void CTopLevelWindow::UpdateWindowScale(void)` — 0x7FF72FB0924
Pushes the visual scale (`cwd+0x94` = scaleX, `cwd+0x98` = scaleY, floats) to the NC root and the client blur canvas.
```
if (m_pNCRoot /*this[70]*/) {
    m_pNCRoot->SetScale(cwd.f[+0x94], cwd.f[+0x98]);
    if (|cwd.f[+0x94]-1| >= eps || |cwd.f[+0x98]-1| >= eps) ClearInterpolationMode(this[70] /*+0x230 target, see note*/);
    else                                                    SetInterpolationMode(this[70], 0);
}
if (m_pClientBlurCanvas /*this[33]*/) m_pClientBlurCanvas->SetScale(cwd.f[+0x94], cwd.f[+0x98]);
```
(The interpolation-mode call uses `*(this+560)` = `this[70]` as the target: a non-unit scale clears the interpolation mode, a unit scale forces mode 0. The pseudocode dereferences `this[70]` then `(v3+560)`; treated here as the same object.)

OpenDWM (PORT10): the accent canvas gets the same (aligned) scale as the client blur canvas.

### `CTopLevelWindow::CTopLevelWindow(void)` — 0x7FF72FB0A58 (protected; called from Create)
```
CVisual::CVisual(this);                                         // base constructor
byte[+0xE0] |= 3;                                               // bit0 input-transform applied, bit1 window-region applied
dword[+0x26C..+0x278] = -1  (m_marInflation = {-1,-1,-1,-1})
m_marGlass = m_marOutside = m_marClip = m_marInflation;         // all four MARGINS = {-1,-1,-1,-1}
vtbl = CTopLevelWindow::`vftable'
```

### `HRESULT CTopLevelWindow::Initialize(MIL_CHANNEL *channel, bool deferred)` — 0x7FF72FB0AC8 (vtable +0x98)
```
hr = CVisual::Initialize(this, channel)                          // vtbl+0x08 base (tag 0x82)
if (hr < 0) return;
if (deferred) { byte[+0xE0] |= 8; return S_OK; }                // "suspended" state (see ValidateVisual)
CCanvas::Create(channel, &this[30] /*content +0xF0*/);            // tag 0x86
CCanvas::Create(channel, &this[69] /*NC parent +0x228*/);        // tag 0x87
CCanvas::Create(channel, &this[70] /*NC root  +0x230*/);         // tag 0x88
this[31] (+0xF8) = CTopLevelMesh2DVisual::CTopLevelMesh2DVisual(ProcessHeap->Alloc(272)) ->Initialize(channel);   // 0x110-byte object
AddChild(this[30], this[31], 1);                                 // tag 0x8B   content -> mesh
AddChild(this[30], this[70], 1);                                 // tag 0x8C   content -> NC root
AddChild(this[70], this[69], 1);                                 // tag 0x8D   NC root -> NC parent
this[69].SetInsetFromParent({0,0,0,0}); this[31].SetInsetFromParent({0,0,0,0});
AddChild(this, this[30], 0);                                     // tag 0x95   self -> content (index 0)
this[70]->+0xA8 = -1;                                            // NC root kind/z-order
```
Visual tree created here: `self -> content(+0xF0) -> { mesh2D(+0xF8), NC root(+0x230) -> NC parent(+0x228) -> [client area] }`. Blur canvases (+0x100, +0x108) and the icon/title/buttons are added later. Note `Initialize(channel, true)` leaves the visual in the suspended state (`byte[+0xE0] & 8`), so the tree is created on the first `Initialize(channel,false)` or later.

### `static HRESULT CTopLevelWindow::Create(MIL_CHANNEL *channel, CTopLevelWindow **out)` — 0x7FF72FB1254
```
if (!out) return E_INVALIDARG (0x80070057);                       // tag 0xE4
obj = ProcessHeap->Alloc(736 /*0x2E0*/);  obj = CTopLevelWindow::CTopLevelWindow(obj);   // E_OUTOFMEMORY on failure
hr = obj->vtbl[+0x98](channel, false);                           // Initialize(channel, false)
if (hr >= 0) *out = obj, obj = NULL;  else log
Release(obj) if non-null
```
`sizeof(CTopLevelWindow) = 0x2E0` (736 bytes).

### `SetWindowData(CWindowData *cwd)` — 0x7FF72FB0E24
`this->cwd (+0x2C8) = cwd`. The CWindowData is not owned (no AddRef in this function).

### `CMeshImage *CTopLevelWindow::GetLastNonClientMeshImage(void)` — 0x7FF72FB3AA0
Scans `this[61]` down to `this[35]` and returns the first non-null part (the highest-index NC part mesh), or NULL.

### `void CTopLevelWindow::OnClientMarginsUpdated(void)` — 0x7FF72FB445C
`SetDirtyFlags(0x2000)`. Bit 0x2000 = client margins dirty (in the 0x40E000 mask, so it goes through UpdateMarginsAndStyle).


### `void CTopLevelWindow::UpdateEnvironmentMapVisuals(CImage *img, bool)` — 0x7FF72FB51E8
```
frame = (style & 0x40) ? s_rgpwfWindowFrames[0] : s_rgpwfWindowFrames[1];
CImage::SetBitmapSource(img, frame.qword[+0x310]);                 // frame part 0 primary bitmap (env map source)
CVisual::SetOpacity(img, CDesktopManager::GetAdjustedEnvironmentMapOpacity(desk, frame.f[+0x4D4]));
```
(The bool argument is not used by the body in the pseudocode.)

### `void CTopLevelWindow::OnSettingsUpdated(uint16 flags)` — 0x7FF72FB563C
System-settings change to dirty bits (`a2` is the settings change mask, 16-bit as passed):
```
if ((flags & 4) || (flags & 9))  SetDirtyFlags(0x201000);      // 0x200000 | 0x1000
if (flags & 0x100)               SetDirtyFlags(0x1001000);     // 0x1000000 | 0x1000   (HIBYTE bit 0)
if (flags & 0x10)                SetDirtyFlags(0x100000);      // colorization
```

### `static void CTopLevelWindow::CleanupThemeStatics(void)` — 0x7FF72FB5E80
Releases the shared statics and destroys the frames:
```
Release(s_pbsEnvironmentMap); s_pbsEnvironmentMap = NULL;     // CBitmapSource*
Release(s_pbsNonClientAtlas); s_pbsNonClientAtlas = NULL;     // CBitmapSource*
for (i = 0; i < count (dword_7FF72FE9138); ++i) {
    f = s_rgpwfWindowFrames[i];
    if (f) { f->~WindowFrame(); ProcessHeap->Free(f); }        // ProcessHeap vtbl +0x20 = Free
    s_rgpwfWindowFrames[i] = NULL;
}
count = 0;
s_rgpwfWindowFrames.ShrinkToSize(8);
```

### `static void CTopLevelWindow::ReadSystemColors(void)` — 0x7FF72FB63C0
Sets the caption text colour `frame.dword[+0x4C0]` (COLORREF from `GetSysColor(COLOR_CAPTIONTEXT = 9)`) on frames 0, 1, 4, 5 (as the body writes `frame[+0x4C0]` for `data[0]`, `data[1]`, `data[4]`, `data[5]`; the two calls to GetSysColor(9) return the same value). Frames 2, 3, 6, 7 are not written here.

### `static HRESULT CTopLevelWindow::ReadSystemMetrics(void)` — 0x7FF72FB642C
```
hr = EnsureWindowFrames();                                        // tag 0x146
if (hr >= 0) {
    s_marMinInflationThickness = { cxLeft = GetSystemMetrics(SM_CXBORDER=5),
                                   cxRight = same,  cyTop = GetSystemMetrics(SM_CYBORDER=6), cyBottom = same };   // see below
    s_iDpiIndex = -1;                                             // force DPI selection on next UpdateButtonVisuals
}
```
(The body stores `SM_CXBORDER` into `s_marMinInflationThickness.cxLeftWidth` and into the separate globals `dword_7FF72FE9114` (cxRightWidth) and `SM_CYBORDER` into `dword_7FF72FE9118` (cyTopHeight) and `dword_7FF72FE911C` (cyBottomHeight); i.e. the struct `s_marMinInflationThickness` = `{SM_CXBORDER, SM_CXBORDER, SM_CYBORDER, SM_CYBORDER}`.)

### `static HRESULT CTopLevelWindow::EnsureWindowFrames(void)` — 0x7FF72FB648C
Creates the eight `WindowFrame` objects once (count `dword_7FF72FE9138`, capacity `dword_7FF72FE9134`):
```
if (count == 0) {
    for (i = 0; i < 8; ++i) {
        f = ProcessHeap->Alloc(1264 /*0x4F0 = sizeof(WindowFrame)*/); f = new(f) WindowFrame();
        if (!f) { hr = E_OUTOFMEMORY; log 0x177; break; }
        if (count + 1 > capacity) s_rgpwfWindowFrames.AddMultipleAndSet(8, 1, &f);   // log 0xBB
        else { s_rgpwfWindowFrames[count] = f; count++; }
    }
}
```
Index layout of `s_rgpwfWindowFrames[0..7]` is read by ChooseWindowFrame (see that section). Frames are populated later by the atlas/theme code (EnsureImages / CreateNCButtons / CreateBitmapsFromAtlas...).


### UxTheme / atlas helpers (all static)
The theme source is a UxTheme `HTHEME` (`hTheme`, the NC theme of the uxtheme "window" class); every part's bitmap is a sub-rectangle of the shared NC atlas bitmap `s_pbsNonClientAtlas` (CBitmapSource*, loaded in EnsureImages). The atlas rectangle of a part comes from the theme property **8002** (`TMT_ATLASRECT`, read with `GetThemeRect(hTheme, part, state=0, 8002, &rc)`); the 9-slice / sizing margins come from property **3601** (`TMT_SIZINGMARGINS`, `GetThemeMargins(hTheme, NULL, part, 0, 3601, NULL, &m)`) and the content margins from **3602** (`TMT_CONTENTMARGINS`). (Property IDs are from the standard tmschema numbering; verify in IDA.) Each sub-bitmap is cut as `CBitmapSource::Create(s_pbsNonClientAtlas, &rect, margins_or_NULL, &out)`; all rects are first shrunk by `InflateRect(-1,-1)` to avoid atlas bleeding.

### `static HRESULT CTopLevelWindow::CreateBitmapsFromAtlasImageStrip(HTHEME, int partId, uint nStates, MARGINS *m, CBitmapSource **out)` — 0x7FF72FB6D58
```
GetThemeRect(h, part, 0, 8002, &R)                                       // fail: tag 0x2A7
if (m) GetThemeMargins(h, NULL, part, 0, 3601, NULL, m)                  // fail: 0x2AB
h_strip = max(0, R.bottom - R.top) / nStates;                          // integer
for (k = 0; k < nStates; ++k) {
    rc = { R.left, R.top + k*h_strip, R.right, R.top + (k+1)*h_strip };
    InflateRect(&rc, -1, -1);
    out[k] = CBitmapSource::Create(atlas, &rc, m, &out[k]);              // fail: 0x2C2
}
```
(The first overload fills `out[k]` for k in `[0, nStates)`; the second overload of the same name at 0x7FF72FB9A80 takes a `DynArray<CBitmapSource*>&` and is documented with it.)

### `static HRESULT CTopLevelWindow::CreateBitmapFromAtlas(HTHEME, int partId, MARGINS *m, CBitmapSource **out)` — 0x7FF72FB6E64
```
if (m) GetThemeMargins(h, NULL, part, 0, 3601, NULL, m)                  // fail: 0xB2
GetThemeRect(h, part, 0, 8002, &rc)                                       // fail: 0xB6
InflateRect(&rc, -1, -1);
*out = CBitmapSource::Create(atlas, &rc, m, out);                         // fail: 0xBE
```

### `static HRESULT CTopLevelWindow::GetNCAreaHorizontalStripHelper(void *h, uint basePart, int cap, int a4, int a5, int a6, WindowFrame *fA, WindowFrame *fB)` — 0x7FF72FB7008
Slices a horizontal NC strip (left cap | centre | right cap) for two parts and two rows, storing the pieces in the frames' 27x2 part table (see WindowFrame layout: entry `[X][v]` at `frame+0x310 + 16*X + 8*v`).
```
for (v = 0; v < 2; ++v) {                                                   // v = sub-index (0/1)
    part = MapPartId(basePart, v);                                          // see MapPartId
    GetThemeRect(h, part, 0, 8002, &R)                                     // fail: tag 0x480
    half = max(0, R.bottom - R.top) / 2;
    X = { a4, a5, a6 }                                                      // three table entries (left, centre, right)
    for (row = 0; row < 2; ++row) {                                         // row 0 -> fA, row 1 -> fB
        rowFrame = (row == 0) ? fA : fB;
        rc = { R.left, R.top + row*half, R.right, R.top + (row+1)*half }; InflateRect(&rc, -1, -1);
        pieces = { {rc.left, rc.top, rc.left+cap, rc.bottom},
                   {rc.left+cap, rc.top, rc.right-cap, rc.bottom},
                   {rc.right-cap, rc.top, rc.right, rc.bottom} };
        for (k = 0; k < 3; ++k)
            CBitmapSource::Create(atlas, &pieces[k], NULL, &rowFrame->part[X[k]][v]);   // fail: 0x4A6
    }
}
```
(`cap` is the first argument `a3` and is the cap width in pixels; the frame element `rowFrame->part[X][v]` is the qword at `0x310 + 16*X + 8*v`.)

### `static HRESULT CTopLevelWindow::CreateGlyphsFromAtlas(HTHEME)` — 0x7FF72FB7218
Glyph bitmaps for the caption buttons. Table `unk_7FF72FE3F20` (5 rows of `{a, b, c}`, values read with peek.py): row0 `{12, 48, 0}`, row1 `{17, 0, 32}`, row2 `{21, 0, 64}`, row3 `{25, 0, 96}`, row4 `{29, 0, 128}`. `c` is the byte offset of the DPIImages array (0x00 close, 0x20 help, 0x40 max, 0x60 min, 0x80 alternate). Frames 4 and 5 use `b` (only row0 is non-zero, part 48), so rows 1..4 are skipped for them. For every frame `f = 0..7` and row `r = 0..4`:
```
partBase = (f == 4 || f == 5) ? row.b : row.a;   // (decompiler: *(v4) for f=4,5 else *(v4-1))
if (partBase == 0) continue;
for (d = 0; d < 4; ++d)                             // four DPI image sets
    CreateBitmapsFromAtlasImageStrip(h, partBase + d, 4 /*states*/, NULL,
          frame[f]->DPIImages[d] (base = frame+0x90+0xA0*d) + row.c);   // array selected by row.c (byte offset 0..0x80)
```
(The DPI-set index `d` is added to the part base, so one table row covers four consecutive part IDs; the array is one of the five CBitmapSourceArrays of the DPIImages object.)

### `static HRESULT CTopLevelWindow::CreateNCButtons(HTHEME, WindowFrame *a2, WindowFrame *a3)` — 0x7FF72FB72D8
Creates the caption-button bitmaps for two frames (a2 = first, a3 = second: the active/inactive pair chosen by the caller). `isFrame4 = (a2 == s_rgpwfWindowFrames[4])` selects the alternate part IDs.
```
pairs (partId, CBitmapSourceArray*):
  (isFrame4 ? -1 : 3,  a2+0x00)    (isFrame4 ? -1 : 4,  a3+0x00)
  (isFrame4 ? -1 : 5,  a2+0x20)    (isFrame4 ? -1 : 6,  a3+0x20)
  (isFrame4 ? -1 : 7,  a2+0x40)    (isFrame4 ? -1 : 8,  a3+0x40)
  (isFrame4 ? 45 : 9,  a2+0x60)    (isFrame4 ? 46 : 10, a3+0x60)
for each pair (skip partId == -1):
    CreateBitmapsFromAtlasImageStrip(h, partId, 4, &m, array)             // 4 states; fail: 0x312
    GetThemeMargins(h, NULL, partId, 0, 3602, NULL, &m)                   // content margins; fail: 0x313
    for each element e of array (count at array+0x18): e->content_margins = m   // CBitmapSource+0x40..0x4F
```
So every caption-button bitmap carries its content margins in the CBitmapSource at `+0x40` (cxLeft, cxRight, cyTop, cyBottom). The `+0x48 + +0x4C` sum (`cyTop + cyBottom`) is what `UpdateButtonVisuals`' DPI pass reads (see above).

### `static uint CTopLevelWindow::MapPartId(uint basePart, int index)` — 0x7FF72FB74A8
`index == 1` remaps the part ID: `1 -> 59`, `0x38 (56) -> 58`, `0x3E (62) -> 70`, `0x3F (63) -> 71`; any other combination returns `basePart` unchanged.


### `static HRESULT CTopLevelWindow::EnsureImages(MIL_CHANNEL *channel)` — 0x7FF72FB74D8
One-time creation of all theme-derived frame bitmaps. Returns S_OK immediately if the frame array is already populated (`dword_7FF72FE9138 != 0`).
```
h    = desk.qword[+0x328] (HTHEME, NC theme);   hInst = desk.qword[+0x330] (theme module HINSTANCE)
EnsureWindowFrames()                                                            // fail: tag 403
CBitmapSource::CreateCompressedBitmap(hInst, h, 0, channel, &s_pbsNonClientAtlas)   // fail: tag 411
GetNCAreaHelper(h, T_3F60, T_3FD0, frame[0], frame[1]);                         // fail: tag 464
GetNCAreaHelper(h, T_3FE0, T_4050, frame[2], frame[3]);                         // fail: tag 512
GetThemeColor(h, 56, 3, 3803, &frame[2]->dword[+0x4C0]);                        // fail: tag 520
GetThemeColor(h, 56, 4, 3803, &frame[3]->dword[+0x4C0]);                        // fail: tag 527
GetNCAreaHelper(h, T_4060, T_3FD0, frame[4], frame[5]);                         // fail: tag 569
GetNCAreaHelper(h, T_40D0, T_3FD0, frame[6], frame[7]);                         // fail: tag 611
CreateButtonGlowsFromAtlas(h);                                                  // fail: tag 617
CreateGlyphsFromAtlas(h);                                                       // fail: tag 620
CreateBitmapFromAtlas(h, 40, NULL, &s_pbsEnvironmentMap);                       // fail: tag 625
for (i = 0..7) {                                                                 // every frame
    frame[i].qword[+0x310] = s_pbsEnvironmentMap (AddRef; old released)         // part[0][0] = env-map bitmap
}
CreateBitmapsFromAtlasImageStrip(h, 55, 1, &m, &bmp55);                         // fail: 0x27D
GetThemeMargins(h, NULL, 55, 0, 3602, NULL, &m)                                   // fail: 0x282
bmp55.qword[+0x30] = m;                                                            // 16-byte MARGINS at +0x30
for (i = 0..7) {
    frame[i].qword[+0x4C8] = bmp55 (AddRef)                                     // glow/ glass bitmap, WindowFrame[153]
    frame[i].dword[+0x4E8] = (i == 4 || i == 5) ? 0 : 6;                       // corner half-size (see UpdateNCAreaGeometry)
}
```
Notes: frame index `i` is the index in `s_rgpwfWindowFrames`. `dword[+0x4E8]` is the corner parameter used by `CreateRoundRectRgn(..., 2*v, 2*v)` in UpdateNCAreaGeometry/HighlightGeometry and `/3` in UpdateOcclusionHints; the value is 6 for frames other than 4 and 5 (which get 0, i.e. square corners - presumably the maximized frames).

### `static HRESULT CTopLevelWindow::CreateButtonGlowsFromAtlas(HTHEME)` — 0x7FF72FB79E4
Three rows of four DWORDs `{partA, partB, f1, f2}` at `unk_7FF72FEA278` (values read with peek.py): row0 `{16, 11, 0, 1}`, row1 `{16, 11, 2, 3}`, row2 `{-1, 47, 4, 5}`. `-1` means "skip". For each row:
```
if (partA != -1) { bmp = CreateBitmapFromAtlas(h, partA, &m, &bmp); bmp.+0x30 = m;
                   frame[f1].qword[+0x88] = bmp; frame[f2].qword[+0x88] = bmp (AddRef) }
if (partB != -1) { bmp = CreateBitmapFromAtlas(h, partB, &m, &bmp); bmp.+0x30 = m;
                   frame[f1].qword[+0x80] = bmp; frame[f2].qword[+0x80] = bmp (AddRef) }
```
So `WindowFrame+0x80` and `+0x88` are single-state glow/extra bitmaps for each frame (these are the `a2[16]` / `a2[17]` arguments used by UpdateButtonVisuals).


### `static HRESULT CTopLevelWindow::GetNCAreaHelper(HTHEME h, int *a2, int *a3, WindowFrame *A, WindowFrame *B)` — 0x7FF72FB7B20
Fills one pair of frames (A, B; the two states `a3[0]` for A and `a3[1]` for B) from a per-frame-type table. `a2` is an int table of theme part IDs (indices used below), `a3` a two-entry table of theme state IDs. Writes into the frames' 27x2 part table (`X`, `v`) - see WindowFrame layout - and the float fields.
Argument tables (values read with peek.py; index = `a2[i]`, the frame's part-number slot as used below; all six tables are 28 DWORDs):
```
a2 for frames 0,1  (T_3F60): [0]=40 [1]=34 [3]=43 [6]=56 [8]=33 [9]=41 [11]=1  [13]=34 [16]=62 [18]=60 [19]=61 [21]=63 [23]=35 [24]=42 [25]=57 [26]=2
a2 for frames 2,3  (T_3FE0): [0]=40 [1]=34 [3]=43 [6]=56 [8]=33 [9]=41 [11]=1  [13]=34 [16]=62 [18]=60 [19]=61 [21]=63 [23..26]=0 (no shadow parts)
a2 for frames 4,5  (T_4060): [0]=40 [1]=34 [3]=43 [6]=54 [8]=52 [9]=53 [11]=44 [13]=34 [16]=66 [18]=64 [19]=65 [21]=67 [23]=35 [24]=42 [25]=57 [26]=2
a2 for frames 6,7  (T_40D0): [0]=40 [1]=34 [3]=43 [6]=39 [8]=37 [9]=38 [11]=36 [13]=34 [16]=62 [18]=60 [19]=61 [21]=63 [23]=35 [24]=42 [25]=57 [26]=2
a3 (states) T_3FD0 = {1, 2}  (frames 0,1,4,5,6,7);   T_4050 = {3, 4} (frames 2,3)
```
The `a2[6]` value (56 / 54 / 39) is the part whose `GetThemeColor(56, 3|4, 3803)` also appears in EnsureImages. Part-ID table `a2[i]` as used:
```
cap   = GetThemeMargins(h, a2[6], 3602 content).cxLeft    (fail tag 843)
strip(a2[8], 2 states, margins)  -> A.part[8][0] = s0, B.part[8][0] = s1          (855)
strip(a2[9], 2 states, margins)  -> A.part[9][0], B.part[9][0]                    (864)
HorizStrip(h, base=a2[6], cap, X=5,6,7, A, B)                                       (882)
A.f[308] = GetThemeInt(h, a2[6], a3[0], 2430)/100 ; B.f[308] = same with a3[1]      (885/886)
A.f[313] = GetThemeInt(h, a2[6], a3[0], 2432)/100 ; B.f[313] = same with a3[1]      (889/890)
SetSizingMargins(A, B, 6, GetThemeMargins(h, a2[6], 3601 sizing))                   (892)
HorizStrip(h, base=a2[11], cap, X=10,11,12, A, B)                                   (909)
GetThemeMargins(h, a2[11], 3601) -> SetSizingMargins(A,B, 11, m); then
    SetSizingMargins(A,B, 5, derived), (A,B, 7, derived), (A,B, 10, derived), (A,B, 12, derived)   (911)
v31 = GetThemeMargins(h, a2[16], 3602).cxLeft                                        (925)
strip(a2[18], 2 states) -> part[18][0] ; strip(a2[19], 2 states) -> part[19][0]     (931, 940)
HorizStrip(h, base=a2[16], cap=v31, X=15,16,17, A, B)                                 (958)
GetThemeMargins(h, a2[16], 3601) -> SetSizingMargins(A,B, 16, m); derived for 15,17,20,22  (960)
HorizStrip(h, base=a2[21], cap=v31, X=20,21,22, A, B)                                 (977)
GetThemeMargins(h, a2[21], 3601) -> SetSizingMargins(A,B, 21, m); derived for 15,17,20,22 (979)
strip(a2[1], 2 states, NULL margins) -> part[1][0] (= s0 A, s1 B); part[2][0] = the same bitmap (AddRef'd)   (995)
A.f[310] = GetThemeInt(h, a2[1], a3[0], 2430)/100 ; A.f[311] = A.f[310] ;   B.f[310] = same with a3[1]; B.f[311] = B.f[310]   (997, 999)
strip(a2[13], 2 states) -> part[13][0]; part[14][0] = same bitmap (AddRef'd)          (1008)
strip(a2[3], 2 states, margins) -> part[3][0]; part[4][0] = same bitmap (AddRef'd)    (1015)
A.f[312] = GetThemeInt(h, a2[3], 1 /*literal state*/, 2430)/100 ; B.f[312] = GetThemeInt(h, a2[3], 2, 2430)/100   (1017, 1019)
for X = 23..26 (a2[23..26], skipped when 0): strip(a2[X], 2 states, margins) -> A.part[X][0] = s0 , B.part[X][0] = s1   (1030)
A.f[309] = GetThemeInt(h, a2[0], a3[0], 2430)/100 ; B.f[309] = same with a3[1]        (1037/1038)  -- env-map opacity
CreateNCButtons(h, A, B)                                                               (1041)
```
(`strip(p, n, m)` = `CreateBitmapsFromAtlasImageStrip(h, p, n, m, out)`; `part[X][v]` = frame qword at `0x310 + 16*X + 8*v`. The two states of each strip go to A and B respectively. `derived` margins are built from the earlier strip margins and the part sizing margins in the same way for each index; the exact combination is in the pseudocode (lines 5490-5502, 5593-5599).)
The float fields written here are: `f[308]` = glow opacity (0x4D0), `f[309]` = env-map opacity (0x4D4), `f[310]` = highlight A/B opacity (0x4D8), `f[311]` = second highlight opacity (0x4DC), `f[312]` = side-highlight opacity (0x4E0), `f[313]` = colorization alpha (0x4E4). (`GetThemeInt` property 2430/2432 values are percentages.)

### `static void CTopLevelWindow::SetSizingMargins(WindowFrame *A, WindowFrame *B, uint idx, const MARGINS *m)` — 0x7FF72FB86F0
Stores `m` into the sizing-margin field (`CBitmapSource+0x20`) of both state bitmaps of part `idx` in A and B (`part[idx][0]` and `part[idx][1]`, each if non-null).

### `static HRESULT CTopLevelWindow::CreateBitmapsFromAtlasImageStrip(HTHEME, int partId, uint n, MARGINS *m, DynArray<CBitmapSource*,0> &out)` — 0x7FF72FB9A80
`DynArray::AddMultiple(out, 8, n)` then the pointer overload (`0x7FF72FB6D58`) into `out` data (log tags 0x2D8, 0x2E0).

### `void CTopLevelWindow::StopLivePreviewAnimation(void)` — 0x7FF72FBAFC0
```
if (dword[this+0xE4] /*live-preview anim active*/) {
    dword[this+0xE4] = 0;
    if (!(byte[+0xE0] & 0x40)) CDesktopManager::UnregisterForGlobalTimeChangeNotification(this);
    Release(this[88] /*+0x2C0*/), this[88] = NULL;
}
```


### `virtual CTopLevelWindow::~CTopLevelWindow(void)` — 0x7FF72FBB204 (vtable +0x00 scalar deleting dtor at 0x7FF72FBB1C4)
```
vtbl = CTopLevelWindow::`vftable'
StopIconicAnimation(); StopLivePreviewAnimation();
if (!(byte[+0xE0] & 0x2|0x8|0x20)) SetWindowRgnEx(hwnd, NULL, 1);     // clear the window region
Release+NULL: this[63..66] (help, min, max, close buttons)
Release+NULL: this[35..61] (27 part meshes)
Release+NULL: this[71..74] (four glass geometries)
Release+NULL: this[30] content, this[67] title, this[69], this[70], this[31] mesh2D, this[62] client area,
              this[68] icon, this[90] mouse-over, this[91] captured button, this[75] client-blur geometry,
              this[33] client-blur canvas, this[34] env image, this[32] blur canvas, this[76] colorization res, this[88]
CVisual::~CVisual()
```
Not released: `cwd` (+0x2C8, not owned), `s_*` statics. The scalar deleting destructor frees the 0x2E0 block through the process heap.
OpenDWM (PORT10) also releases the accent's members (`ReleaseAccentResources`, `RemoveAccentShadows`, then the env-map
image and the canvas).

### `void CTopLevelWindow::StopIconicAnimation(void)` — 0x7FF72FBB3F8
If `byte[+0xE0] & 0x40` (registered for global time), clear the bit and, when the live-preview counter `dword[+0xE4]` is 0, call `CDesktopManager::UnregisterForGlobalTimeChangeNotification(this)`.

### `void CTopLevelWindow::OnClipUpdated(void)` — 0x7FF72FBC228
If `byte[cwd+0x1D1] & 0x10`, call `OnBlurBehindUpdated()`. OpenDWM (PORT10): also `OnAccentPolicyUpdated()` when the
window has an accent canvas and its accent has flag 0x10 (clipped to the window region).

### `virtual bool CTopLevelWindow::DoHitTest(const POINT &p, CVisual **hit, uint *code)` — 0x7FF72FBCB90 (vtable +0x58)
Base `CVisual::DoHitTest` first (returns child visual `hit` and `code`; code -2 = "non-client candidate"). If `hit && code == -2`:
```
x = code (-2); 
if (p.x in [inf.cxL, w - inf.cxR) && p.y in [cwd.dword[+0x60], inf.cyT)) x = 2;      // HTCAPTION
rc = {0, 0, max(0, cwd.w), max(0, cwd.h)};   if (!PtInRect(rc, p)) x = (p.y < 0) ? 2 : 18;   // HTBORDER
if (style & 0x20) {                                                // maximized-type: buttons + icon
    px = (style & 0x20000) ? w - p.x - 1 : p.x;
    for b in [icon(+0x220), help, min, max, close]:              // slots 68, 63, 64, 65, 66
        if (b) { r = {b.x, inf_top_clip?, b.x+b.w, b.y+b.h}; (left := clip.cxL for icon; right := w - clip.cxR for close)
                 if (PtInRect(r, (px,p.y))) { x = b.+0xA8 /*hit code*/; hit = b; } }
} else if (icon) {
    capTop = GetSystemMetrics(SM_CYSIZE=31) - GetSystemMetrics(SM_CYEDGE=46);   // v21
    v22 = max(0, (capTop - GetSystemMetrics(SM_CYSMICON=50)) / 2);
    if (v22 > 0) { r = {icon.x, icon.y - v22, icon.x+icon.w, icon.y+v22+icon.h}; if (PtInRect(r, p)) { hit = icon; x = icon.+0xA8; } }
}
*hit_out = hit; *code_out = x; return hit != NULL;
```
(Hit codes: 2 = HTCAPTION, 3 = HTSYSMENU, 8/9/20/21 = HTMINBUTTON/HTMAXBUTTON/HTCLOSE/HTHELP, 18 = HTBORDER. The per-button codes are the `+0xA8` value written by EnsureNonClientAreaButton from table `dword_7FF72FE3260[3*type+2]`, and by UpdateWindowVisuals for the icon: 2 or 3.)

### `void CTopLevelWindow::HitTestQuery(const POINT &p, bool flag, uint hitId, uint *code)` — 0x7FF72FBCFB4
```
hit = NULL;
if (TransformFromParent(this, p, &lp)) virtual DoHitTest(lp, &hit, code) (vtbl +0x58 call); else *code = 0;
UpdateCapturedButton(this, hitId);
if (captured /*+0x2D8*/) hover = (hitId == *code) ? captured : NULL;
else { hover = hit; if (hit == this) hover = NULL; }
ChangeMouseOver(this, hover);
if (mouseOver /*+0x2D0*/) mouseOver->vtbl[+0x50](flag);                     // notify the hover visual
```

### `void CTopLevelWindow::GetTitleBarInfo(TITLEBARINFOEX *tbi, bool *handled)` — 0x7FF72FBD268
For `WM_GETTITLEBARINFOEX`. If `style & 6` (glass/frame present): `*handled = true`; zeroes `rgstate[6]`, `rgrect[6]`; `rgstate[0] |= 0x100000`.
- If `(cwd.style & 0xC00000) == WS_CAPTION`: `rcTitleBar = {inf.cxL, round(GetSystemMetrics(SM_CYDLGFRAME=8) * cwd.f[+0x90]), w - inf.cxR, inf.cyT}`; if `style & 0x10000` (icon shown) remove `icon.w` from the right (`0x20000`, mirrored) or add to the left; `OffsetRect(rcTitleBar, cwd.x, cwd.y)`; `rgstate[1] = 0x8000`.
  Then for i = 2..5 (index into rgstate/rgrect: 2 = minimize (button 1), 3 = maximize (button 2), 4 = help (button 0), 5 = close (button 3)) the state is derived from the style mask pair in `dword_7FF72FE4300[2*b]`, `[2*b+1]`: not wanted -> `|= 0x8000`; wanted and enabled -> `|= 8` if the button's `+0x168 == 2`; wanted but disabled -> `|= 1`. Table values (peek.py): help `{0x800, 0x8000}`, min `{0x100, 0x1000}`, max `{0x200, 0x2000}`, close `{0x400, 0x4000}` (the same bits as `dword_7FF72FE3260`). Unless bit 0x8000 is set, `NcAdornmentInfoQuery` fills `rgrect[i]`.
- else `rgstate[0] |= 0x8000`.
Else `*handled = false`.

### `HRESULT CTopLevelWindow::NcAdornmentInfoQuery(NCADORNMENT_INFO *info)` — 0x7FF72FBD444
`info->kind` (dword 0) selects the element: 0 = help (this[63]), 1 = min (this[64]), 2 = max (this[65]), 3 = close (this[66]), 4 = icon (this[68], only when `style & 0x10000`); other values -> `E_INVALIDARG` (0x80070057). (kind 0 is also used when the field is 0 on entry.)
For the chosen visual: `GetLocalToWorldTransform(v, &M)`; the rectangle is built from the visual's (x,y,w,h) mapped through M (min/max x, y from the transformed origin and `h`), then `IntersectRect`'d with the window rect shrunk by the clip/outside margins (`m_marClip` if `byte[+0xE0]&4`, else `m_marOutside`). Result stored at `info->rect`.

### `static bool CTopLevelWindow::GetMonitorRect(const RECT *in, RECT *out)` — 0x7FF72FBE510
`MonitorFromRect(in, MONITOR_DEFAULTTONULL=0)`; if found and `GetMonitorInfoW` succeeds: `*out = rcWork` (work area, not rcMonitor) and return true; else zero `*out`, return false.

### `HRESULT CTopLevelWindow::UpdateClientAreaMaximizedClip(void)` — 0x7FF72FBE5C0
If `m_pClientArea` exists: `r = m_marClip` (+0x29C); if `|scaleX-1| >= eps || |scaleY-1| >= eps` (cwd floats at +0x94/+0x98): `r.left/.right` are divided by scaleX (`floorf`) and `r.top/.bottom` by scaleY. Then `CClientArea::SetMaximizedClipMargins(m_pClientArea, (byte[+0xE0]&4) ? &r : NULL)` (log 0x14A6).


### `virtual HRESULT CTopLevelWindow::CloneVisualTree(CVisual **out)` — 0x7FF72FBEAB0 (vtable +0x78)
Creates a second CTopLevelWindow (the thumbnail/clone used for Flip3D, Aero Peek, live preview) and copies the layout state.
```
clone = ProcessHeap->Alloc(736) + CTopLevelWindow::CTopLevelWindow()      // tag 0x14B9 on failure
clone->vtbl[+0x98](channel(this->+0x10->+0x10), true)                     // Initialize(channel, deferred=true): suspended
*out = clone; AddRef(clone);
CVisual::CloneVisualTree(this, out)                                       // base: clones the visual subtree (tag 0x14BE)
clone.content(+0xF0) = first child of clone.(+0x30 children)[0]           // the content visual of the clone
if (this.NCroot(+0x230) && !(NCroot.flags(+0x54) & 8)) {
    clone.NCroot(+0x230) = last child of clone.content;  clone.NCparent(+0x228) = first child of that
}
if (this.title(+0x218) && !(title.+0x54 & 8) && this.mesh(+0xF8) && !(mesh.+0x54 & 8)) {
    idx = (this.blurCanvas(+0x100) valid && !flagged) + (this.clientBlurCanvas(+0x108) valid && !flagged)
    clone.title(+0x218) = first child of clone.content's child idx   // idx skips the cloned glass canvases, so it is the mesh clone; the caption text is its first child
}
copy: clone.+0x26C..+0x27B (m_marInflation), +0x27C (m_marGlass), +0x28C (m_marOutside), +0x29C (m_marClip), +0x2AC (m_partSizes)   // 16-byte blocks
byte[clone+0xE0] bit 0x4 = byte[this+0xE0] bit 0x4                        // maximized-clip flag
if (!(byte[this+0xE0] & 0x10)) {                                          // not in a live-preview clone
    ClearInstructions(this.blurCanvas(+0x100));
    Release+NULL this[71..74] (four glass geometries) and this[76] (colorization res)   // source drops them
    SetDirtyFlags(this, 0x4000)                                           // source re-validates glass
}
```
(`+0x54` bit 0x8 on a child visual = "excluded" (set by CloneVisualTreeForLivePreview); the clone skips excluded children.)

OpenDWM (PORT10): the caption text's mesh index also counts the accent canvas, the content's bottom child. A frozen clone
(not a live-preview one) shares the accent's instructions, so the source clears its accent canvas, releases the brush and
the tint (`ReleaseAccentResources`) and sets `0x8000000`; the next validation rebuilds them with new resources.

### `HRESULT CTopLevelWindow::OnGlobalTimeUpdated(void)` — 0x7FF72FC0FBC (vtable +0x60)
```
if (byte[+0xE0] & 0x40) CWindowIconic::OnGlobalTimeUpdated(cwd->+0x138 /*CWindowIconic* */);
if (dword[+0xE4] /*live-preview/iconic animation active*/) SetDirtyFlags(this, 0x800000);   // ValidateVisual -> UpdateLivePreviewAnimation
return S_OK;
```

### `static HRESULT CTopLevelWindow::GetLivePreviewVisual(CWindowData *cwd, CTopLevelWindow **outVisual, CWindowIconic **outIconic)` — 0x7FF72FC1000
Chooses the visual used to represent a window in live preview / Aero Peek. Zeroes both outputs first.
```
if (cwd.byte[+0x1D1] & 2) -> iconic path
else if (cwd.qword[+0x130] /*representation object*/) {        // v6 = rep; visual = rep->+0x10
    rc = rep->+0x18 window rect (+0x30) ; if (cwd.dword[+0x64]>>29 & 1) rc = GetWindowRestoreRect(cwd, rc, 1)   // fail: tag 5398
    OffsetRect(&rc, -rep.visual.m_marClip.left, -rep.visual.m_marClip.top) ; visual->SetOffset(rc)   // fail: 5401
    *outVisual = visual
} else if (cwd.qword[+0x120] /*CTopLevelWindow* window */ && !(cwd.dword[+0x64] & WS_MINIMIZE)) {
    return CloneVisualTreeForLivePreview(cwd.+0x120 window, false, false, outVisual)  // fail: tag 5408
} else iconic path:
    CWindowIconic::Create(cwd, outIconic, 1)                              // fail: tag 5387
    *outVisual = (*outIconic)->+0x58 (its top-level visual); AddRef it if non-null
```

### `HRESULT CTopLevelWindow::UpdateLivePreviewAnimation(void)` — 0x7FF72FC1140
Dispatches on `dword[this+0xE8]` (the LivePreviewAnimation::Enum set by StartLivePreviewAnimation):
- `<= 0` -> E_FAIL (`0x80004005`), tag 4321
- `1..2` -> `LivePreviewAnimation_Flipped()`, tag 4312 on failure
- `3..4` -> `LivePreviewAnimation_Animated()`, tag 4317 on failure
- `> 4` -> E_FAIL, tag 4321

### `HRESULT CTopLevelWindow::LivePreviewAnimation_Animated(void)` — 0x7FF72FC1184
```
opacity = timeline(this+0x2C0)->GetCurrentOpacity() * this.m_opacity;      // CVisual::m_opacity (+0xA0, double; set by SetOpacity)
msg = { int opcode = 31; int 0; double opacity; }                            // 16 bytes
hr = CResource::Send(this->+0x10 /*resource*/, &msg, 16);                    // tag 0x10B4
if (hr >= 0 && CTimelineBase::IsFinished(timeline)) StopLivePreviewAnimation();
```

### `HRESULT CTopLevelWindow::UpdateTitle(const WCHAR *text)` — 0x7FF72FC135C
Overload of UpdateTitle(void) that takes the text directly: `CText::SetText(m_pTitleText, text)` if the text exists (tag 0x131C).

### `HRESULT CTopLevelWindow::StartLivePreviewAnimation(LivePreviewAnimation::Enum e)` — 0x7FF72FC13BC
```
dword[+0xE8] = e;
if (dword[+0xE4] == 0 && !(byte[+0xE0] & 0x40)) CDesktopManager::RegisterForGlobalTimeChangeNotification(this);
dword[+0xE4]++;                                   // active-animation counter
if (e == 3 || e == 4) CLivePreview::GetAnimationDuration();          // result unused
if (timeline(+0x2C0) == NULL) { timeline = ProcessHeap->Alloc(80) -> CLivePreviewTimeline::CLivePreviewTimeline(); }   // tag 0x11E8 on failure
timeline->RestartTimeline(e);
```

### `HRESULT CTopLevelWindow::CloneVisualTreeForLivePreview(bool withInstructions, bool withGlass, CTopLevelWindow **out)` — 0x7FF72FC1948
Builds the clone used for live preview with instruction sets attached.
```
blurCanvas = this[32]; v6 = !withInstructions && dword[blurCanvas+0xD8];         // canvas has content
flag(+0x54 bit 8) set on: blurCanvas to (!v6), this[33], this[68] icon, this[70] NC root, this[67] title, this[63..66] buttons
    to (withInstructions & 1)   -- i.e. excluded from the clone when withInstructions
this[31].+0x108 (mesh) = 1                                                   // "for live preview" marker
byte[+0xE0] |= 0x10                                                          // clone-in-progress
hr = this->vtbl[+0x78](this, out, 0, ...)   // virtual CloneVisualTree (tag 0x156F)
byte[+0xE0] &= ~0x10; mesh.+0x108 = 0
if (withInstructions) { root = clone.content.children[0]; ClearInstructions(root);
                        instr = CTopLevelMesh2DVisual::GetInstructionForLivePreview(this[31], (style&0x20)==0);  // 0x1580 / 0x1581
                        AddInstruction(root, instr); Release(instr) }
if (v6 && withGlass) { ClearInstructions(root); instr = GetGlassInstructionForLivePreview(this);    // 0x158F / 0x1590
                        AddInstruction(root, instr); Release(instr) }
clear the 0x8 flags again on the same visuals
```
(`root` is the first child of the clone's content visual (`clone->m_pContentVisual`'s children[0]). In the `withInstructions` (mesh-only) path the blur canvas is excluded from the clone, so it is the clone of the root mesh; in the glass path the blur canvas is cloned and, as the bottom child, comes first.)

OpenDWM (PORT10): the accent canvas is excluded with the others in the mesh-only path, so the mesh clone stays first. In
the glass path it is cloned (sharing its instructions, as the clone is live), and the frame glass is the clone's second
child.

### OpenDWM: the accent (PORT10)
Not in the original; 10240's udwm has `CTopLevelWindow::UpdateAccent` (`0x1800218B0`) and a `CAccent` visual
(`CAccent::UpdateAccentPolicy` `0x180036BAC`). The design is `../../docs/accent-plan.md` decision 1: Windows 7's
machinery, from the application's values. The policy is `CWindowData::m_accent` (`+0x214`, `CWindowData.md`).

#### `void CTopLevelWindow::OnAccentPolicyUpdated(void)`
`SetDirtyFlags(0x8000000)`. Called by `CWindowList::AccentPolicyChange` and `CWindowList::ShowHide` (with the other
`On*Updated`), and by `OnClipUpdated` for a clipped accent.

#### `HRESULT CTopLevelWindow::UpdateAccent(void)`
Run by `ValidateVisual` (see there). Traces 40044 to 40060, 40062, 40063. Its steps are methods of their own: `RemoveAccent`,
`EnsureAccentCanvas`, `CreateAccentGeometry`, then `DrawAccentGlass` (`GetAccentColorization`, `ShowAccentEnvMap`) for states
3 and 4 or `DrawAccentFill` (`UpdateAccentBrush`) for states 1 and 2.
- **No accent** (state 0, or anything but 1 to 4: 19041's 5 and 6; 10240's 4 reaches the record as 0,
  `../../docs/accent-plan.md` §9; `CWindowData::HasAccent`): a canvas is removed from the content
  visual and released, with its drop shadows, env-map image and resources. Nothing else.
- **The canvas**: made the first time, inserted at the bottom of the content visual (`InsertChildAfter(canvas, NULL)`),
  inset 0 (the window's rectangle), with the window's aligned scale (`UpdateWindowScale`). Later updates clear its
  instructions and rebuild them.
- **The geometry**: the window region (`cwd->m_pClipResource`) with flag 0x10 when the window has one; otherwise a
  rectangle `(0, 0, cx, cy)` of the window's size in window pixels (`m_rcWindow`). Without flag 0x10, a non-empty
  `cwd->m_rcAccentBlur` (the rectangle of `DwmpUpdateAccentBlurRect`, `CWindowList::UpdateAccentBlurRect`) cuts that
  rectangle to itself, as 10240's `CAccent::UpdateAccentBlurRect` (`0x1800024C4`) clips the accent to it: the taskbar
  thumbnails' window spans the screen's width, their glass only the thumbnails.
- **The colours** start from Windows 7's effective glass colorization for the window
  (`CDesktopManager::GetEffectiveGlassColorizationParameters`, with the arguments `UpdateColorizationColor` uses: the
  frame's `m_colorizationAlpha`, the activation state through `ChooseWindowFrame`). The application's colour
  (`0xAABBGGRR`) becomes Windows 7's ARGB.
- **State 1**: a `CDrawGeometryInstruction` filling the geometry with `m_pAccentBrush` (`MILCMD_SOLIDCOLORBRUSH`,
  opacity 1, the colour through `GammaLUT_sRGB_to_scRGB`), alpha 1.
- **State 2**: the same fill at the colour's alpha. Without flag 2 the colour is the effective glass colour
  (`m_color`, its alpha included) whatever the application's, opaque when `m_opaqueBlend` is set.
- **State 3**: `CDrawGlassInstruction(geometry, NULL, NULL, NULL, colorization)` and an env-map `CImage` child of the
  canvas (inset 0, `UpdateEnvironmentMapVisuals`, the geometry), as `UpdateClientBlur` draws.
  - Without flag 2 the colorization is the window's own (`UpdateColorizationColor`, `m_pGlassColorRes`).
  - With flag 2 it is `m_pAccentColorRes`, filled from the tint: colour = the tint's RGB with alpha `A`, colour
    balance `floor(A / 255 * 100 + 0.5)` %, blur balance the rest, afterglow balance 0; `A` = the tint's alpha, or 255
    when `m_opaqueBlend` is set. dwmcore's glass pass then draws `tint * A + blur * (1 - A)` (decision 1).
- **State 4** (19041's acrylic, `../../docs/accent-plan.md` §9): state 3's glass, flags and tint the same, without the
  env-map image (released if a state 3 made one).
- **Flag 0x800** (decision 7, as 10240's `_UpdateSolidFill` gives the fill and the tint opacity 0): states 1 and 2 draw
  no fill (the brush is released); state 3's tint gets `A` = 0, so the glass is the blur alone.
- **Flag 4** (decision 7) on states 1 and 2: instead of the geometry, one rectangle per monitor
  (`AddAccentMonitorFills`, a file-local helper: `EnumDisplayMonitors`, each `rcMonitor` minus the window's top left,
  one `CDrawGeometryInstruction` with the brush). With flag 8 the monitor at `(0, 0)` is left out. With a clip (flag
  0x10 and a region, or the blur rectangle) the geometry is filled as without flag 4: 10240 clips the monitor fills to
  the clip, which differs only where the clip reaches the monitor flag 8 leaves out. 10240 also grows its accent rectangle to the virtual screen's size
  from the window's top left (`UpdateAccentPolicy`); the occlusion here stays the window's.
- Resources the state does not use are released (the brush for states 3 and 4, the env-map image for 4, the tint and
  the env-map image for 1 and 2).
- Then, when all went well, `UpdateAccentShadows` (trace 40063).
- Host tests: `TopLevelWindowTests` `CTopLevelWindow_Accent`, `CTopLevelWindow_AccentTint`, `CTopLevelWindow_AccentShadows`,
  `CTopLevelWindow_AccentBlurRect`, `CTopLevelWindow_AccentMonitors`; `FeatureTests` `CWindowList_AccentPolicy`,
  `CWindowList_AccentBlurRect`.

#### `HRESULT CTopLevelWindow::UpdateAccentShadows(void)`
Decision 6, after 10240's `CAccent::_EnsureBorderShadowAtlas` (`0x1800356FC`), `_UpdateBorderShadowParts`
(`0x180035D50`) and `_UpdateBorderShadowForAccent` (`0x1800361DC`), with Windows 7's images.
- **When**: flag 0x20, 0x40 or 0x80 is set (as on 10240, 0x100 alone draws none), `CDesktopManager::m_fDropShadow` is
  set, the frames are loaded, and no clip limits the accent (`CWindowData::IsAccentClipped`: flag 0x10 with
  `m_pClipResource`, or the blur rectangle; 10240 clips its whole accent, shadows included, to it). Otherwise
  `RemoveAccentShadows`.
- **The mesh**: a `CMesh2DVisual` (`CMesh2DVisual::Create`) inserted at the bottom of the accent canvas, inset 0.
- **The images**: one `CMeshImage` per edge whose flag is set (left 0x20, top 0x40, right 0x80, bottom 0x100), with the
  inactive normal frame's shadow part (`s_rgpwfWindowFrames[1]->m_parts[PartShadowLeft..Bottom][0]`; 10240 takes its
  inactive frame's, `s_rgpwfWindowFrames[1]` there too). An edge without its flag loses its image.
- **The layout**, as `UpdatePinnedParts` lays out the frame's shadows with zero outside margins: `L`, `R` the side
  shadows' widths and `T`, `B` the top and bottom ones' heights, whether or not those edges are drawn. Left
  `{-L, unset, 0, 0}`, right `{unset, -R, 0, 0}` (the window's height), top `{-L, -R, -T, unset}`, bottom
  `{-L, -R, unset, -B}` (the window's width and both side shadows', so they carry the corners, as 10240's top and bottom
  strips do). Each image is reset to its bitmap's size and the mesh's layout marked dirty, so the layout stretches it
  again.
- Clones need nothing: the mesh is cloned with the accent canvas (`CMesh2DVisual::CloneVisualTree`), and Aero Peek's
  mesh-only clone leaves the canvas out.
- Traces 40064 to 40067.

#### `void CTopLevelWindow::RemoveAccentShadows(void)`
Disconnects and releases the shadow images, removes the mesh from the accent canvas (trace 40068) and releases it. Used
by `UpdateAccentShadows`, `UpdateAccent` (no accent) and the destructor.

What a DirectComposition window shows needs nothing here: its targets hang off its client-area node in dwmcore
(`../../dwmredir/docs/dwmredir.md`, hwnd targets), under the NC root, which is above the accent canvas.

#### `void CTopLevelWindow::ReleaseAccentResources(void)`
Releases `m_pAccentBrush` and `m_pAccentColorRes`, the resources updated in place. Used by `UpdateAccent`, the destructor
and `CloneVisualTree`.

### `HRESULT CTopLevelWindow::OnThumbnailRemoved(CThumbnailVisual *t)` — 0x7FF72FC2000
`RemoveChild(this[69] /*NC parent*/, t)` (tag 0x5D2); if the NC parent's child count (`+0x48`) == (`this[62] != 0`), `CWindowData::NotifyRepresentationChanged(cwd)` (tag 0x5DB).

### `HRESULT CTopLevelWindow::OnThumbnailAdded(CThumbnailVisual *t)` — 0x7FF72FC3078
`AddChild(this[69], t, 1)` (tag 0x5B6); if the child count == `(this[62] != 0) + 1`, `NotifyRepresentationChanged(cwd)` (tag 0x5BE).
So thumbnails are children of the NC parent visual (`+0x228`), alongside the client-area visual.

### `HRESULT CTopLevelWindow::OnParametrizedRenderingChange(bool renderForCapture, bool contextualizedOpacity, double opacity)` — 0x7FF72FC3EFC
`CVisual::SetRenderForCapture(this, a)` (0x1658), `CVisual::SetHasContextualizedOpacity(this, b)` (0x1659), `CVisual::ApplyContextualizedOpacityParameter(this, opacity)` (0x165A). Stops at the first failure.

### `void CTopLevelWindow::ForceDisconnectClientArea(void)` — 0x7FF72FD9BB0
If `this[62]`: `RemoveChild(client->parent /*+0x18*/, client)`, then Release and NULL `this[62]`.

### `int CTopLevelWindow::GetCornerRadius(void) const` — 0x7FF72FD9BF8
```
if (!(cwd.dword[+0x64] & 0x80000000 /*WS_POPUP*/)) { f = ChooseWindowFrame(style, true); if (f) return f->dword[+0x4E8]; }
return 0;
```
`dword[+0x4E8]` is 6 for ordinary frames and 0 for frames 4 and 5 (see EnsureImages). Corner radius in pixels = 2 * this value in the region code.

### `HRESULT CTopLevelWindow::GetGlassInstructionForLivePreview(CDrawGlassInstruction **out)` — 0x7FF72FD9C38
Like the blur glass instruction, but with fresh colorization resources: `frame = ChooseWindowFrame(style, true)`; `res = CGlassColorizationResources::Create(channel)` (tag 0xC99); `CDesktopManager::SetGlassColorizationColorResource(desk, res, (cwd.byte[+0x1D1]&0x20)!=0, (style&0x20)!=0, 1 /*live preview*/, frame.f[+0x4E4])` (tag 0xCA1); `CDrawGlassInstruction::Create(this[71], this[72], this[73], this[74], res, out)` (tag 0xCA8). Releases `res`.

### `HRESULT CTopLevelWindow::LivePreviewAnimation_Flipped(void)` — 0x7FF72FD9D5C
- `dword[+0xE8] == 1`: `ShowWindow(this, false)` (tag 0x109C), then `StopLivePreviewAnimation()`.
- `dword[+0xE8] == 2`: if the desktop manager's flip timeline (`desk.qword[+0x148]`, a CTimelineBase) `IsFinished()`: `ShowWindow(this, true)` (tag 0x10A4), then `StopLivePreviewAnimation()`.

### `void CTopLevelWindow::StartIconicAnimation(void)` — 0x7FF72FD9E00
If `!(byte[+0xE0] & 0x40)`: if `dword[+0xE4] == 0`, `CDesktopManager::RegisterForGlobalTimeChangeNotification(this)`; then set `byte[+0xE0] |= 0x40`. (The reverse is `StopIconicAnimation`.)

### `RECT CTopLevelWindow::GetOpaqueRect() const` (OpenDWM, not in the original)
The part of the window, in screen coordinates, that nothing behind it shows through; empty for none. Aero Peek leaves out
the windows it covers (`CLivePreview.md`, "windows seen through glass"). The window rectangle less `m_marGlass`, or all of
the visible window when the frame's glass is opaque (`IsFrameGlassOpaque`, the test of `UpdateOcclusionHints`). Empty with
blur behind, an accent, a colour key or per-pixel or constant alpha (`IDwmWindow::IsGDIContentOpaque`), a window region,
or `WS_EX_NOREDIRECTIONBITMAP`.

### `RECT CTopLevelWindow::GetLivePreviewWindowRect(bool expandForParts) const` — 0x7FF72FD9E34
```
r = GetActualWindowRect(normalise=false, useClip=true);
if (expandForParts && !(byte[+0xE0] & 4)) {
    r.left   -= P58;  r.top -= P60;  r.right += P59;  r.bottom += P61;     // m_partSizes at +0x2AC (dwords 171..174)
}
return r;
```



## Constants, strings, registry values, messages

### Frame selection (`ChooseWindowFrame`, index into `s_rgpwfWindowFrames`)
Input: style mask (`S`) and `forceFrame`. Frames are returned only when `S & 6` (active or inactive) or `forceFrame`. Flip3D = `S & 0x200000`; "alt" = `(cwd.flags3 & 0x80) || (S & 0x40)` (cwd force-active-appearance sign bit or window-active flag); "active" = `S & 2`.
| Index | Condition | Corner half (`+0x4E8`) | Caption-button states (T_3FD0 / T_4050) | Base part `a2[6]` |
|-------|-----------|-----|-----|-----|
| 0 | normal frame, active | 6 | {1,2} | 56 |
| 1 | normal frame, inactive | 6 | {1,2} | 56 |
| 2 | maximized, active | 6 | {3,4} | 56 |
| 3 | maximized, inactive | 6 | {3,4} | 56 |
| 4 | tool-window frame (`S & 2`), active | 0 | {1,2} | 54 |
| 5 | tool-window frame, inactive | 0 | {1,2} | 54 |
| 6 | in Flip3D, active | 6 | {1,2} | 39 |
| 7 | in Flip3D, inactive | 6 | {1,2} | 39 |

"Active" is `S & 0x40` (foreground) or the forced active appearance (`cwd+0x1D3` sign bit). Style bit 0x2 is the tool-window frame (see GetCurrentStyle), hence frames 4/5: square corners, small caption, close button only (`CreateNCButtons` and `CreateGlyphsFromAtlas` only cut the close button's images for them).

Frames 2 and 3 have no shadow parts (`a2[23..26] = 0`) and frames 4, 5 use alternate glyph/part IDs (`a2[6]` 54 and `CreateNCButtons` `isFrame4` → part IDs -1/45/46). `CreateButtonGlowsFromAtlas` fills frames 0..5 only.

### Caption-button tables (values read with `tools/peek.py`)
- `dword_7FF72FE3260` (button attributes, 3 DWORDs per ButtonType 0..3): Help `{0x800, 0x8000, 21}`, Minimize `{0x100, 0x1000, 8}`, Maximize `{0x200, 0x2000, 9}`, Close `{0x400, 0x4000, 20}`. Fields: style bit that creates the button, style bit that enables it, hit-test code stored at CButton+0xA8.
- `dword_7FF72FE4300` (GetTitleBarInfo): same values, read as `{help, min, max, close}` pairs.
- `unk_7FF72FE3F20` (CreateGlyphsFromAtlas, 5 rows of `{a, b, c}`): row0 `{12, 48, 0}`, row1 `{17, 0, 32}`, row2 `{21, 0, 64}`, row3 `{25, 0, 96}`, row4 `{29, 0, 128}`. `c` = DPIImages array offset; `b` only used for frames 4, 5.
- `unk_7FF72FEA278` (CreateButtonGlowsFromAtlas, rows of `{partA, partB, f1, f2}`): `{16, 11, 0, 1}`, `{16, 11, 2, 3}`, `{-1, 47, 4, 5}`.
- `dword_7FF72FE3F60` / `3FE0` / `4060` / `40D0` (GetNCAreaHelper `a2`, one per frame pair) and `dword_7FF72FE3FD0` / `4050` (`a3` states): listed under "Frame selection" and in m13.

### Theme and system constants (names as used by the code)
- UxTheme class `"DWMWindow"` (`desk+0x328`, see CDesktopManager); module `desk+0x330` (LOAD_LIBRARY_AS_DATAFILE).
- Theme properties: 8002 TMT_ATLASRECT (`GetThemeRect`), 3601 TMT_SIZINGMARGINS, 3602 TMT_CONTENTMARGINS (`GetThemeMargins`), 2430 (per-state int, opacity percent) and 2432 (int, colorization alpha percent) (`GetThemeInt`), 3803 (colour, `GetThemeColor`).
- Theme part IDs: the `a2` tables above (e.g. 56 = caption, 54/39 = active/Flip3D caption, 40 = environment map, 55 = glow bitmap, 33..63 = frame parts; the strip numbers are the DWM window theme's part numbers, not verified against the theme file).
- System metrics: `SM_CXBORDER` 5, `SM_CYBORDER` 6, `SM_CYDLGFRAME` 8, `SM_CYSIZE` 31, `SM_CYEDGE` 46, `SM_CXSMICON` 49, `SM_CYSMICON` 50, `SM_CXPADDEDBORDER` 92. `GetSysColor(COLOR_CAPTIONTEXT)` = 9.
- NONCLIENTMETRICS fields read through the desktop manager (base `desk+0x88`): `iCaptionHeight` at `desk+0x9C`, `lfCaptionFont` at `desk+0xA0` (92 bytes), and `desk+0x100` (taken as `iSmCaptionHeight`, the value used as the active caption-button height; layout inference, verify).
- Desktop manager flags: `desk+0x12` = drop shadow enabled (BOOL). When clear, the alternate part set is used (`GetWindowFramePart`) and parts 23..26 are not created.
- Window styles: `WS_THICKFRAME` 0x40000, `WS_SYSMENU` 0x80000, `WS_MAXIMIZEBOX` 0x10000, `WS_MINIMIZEBOX` 0x20000, `WS_CAPTION` 0xC00000, `WS_MAXIMIZE` 0x1000000, `WS_MINIMIZE` 0x20000000, `WS_POPUP` 0x80000000. Ex styles: `WS_EX_RIGHT` 0x1000, `WS_EX_LAYOUTRTL` 0x400000.
- Hit-test codes: HTCAPTION 2, HTSYSMENU 3, HTMINBUTTON 8, HTMAXBUTTON 9, HTBORDER 18, HTCLOSE 20, HTHELP 21.
- Region modes: `CombineRgn` RGN_AND 1, RGN_DIFF 4. `USER32!SetWindowRgnEx(HWND, HRGN, BOOL)` and `USER32!UpdateWindowTransform(HWND, const D2DMatrix*, BOOL)`: undocumented USER32 exports, imported by name (imports.txt). OpenDWM: 19041 has no `UpdateWindowTransform`; it is a runtime binding of 7600-10240, and on 19041 the import shim (`src/platform/Imports.cpp`) sends nothing and returns TRUE (`../docs/win10-19041-plan.md` §7 Q7). `SetWindowRgnEx` is a runtime binding of 7600-15062: 19041 removed `tagWND::hrgnNewFrame`, making `SetWindowRgnEx(..., TRUE)` fall through to `xxxSetWindowRgn` and corrupt `hrgnClip`; from build 15063 on, `UpdateWindowRegion` skips `SetWindowRgnEx` and `src/platform/MitHitTest.cpp` handles outer-ring hit-testing for win32kbase's MIT hit-test callback, which dwmcore's Master Input Thread forwards (`udwm.md` §20).
- Float constants: epsilon `1.1920929e-6` for "scale is 1"; rounding is `floor(x + 0.5f)`; DPI caption factor `0.95238096` (= 1/1.05); caption-button width factors `2.3333333` (close, float @0x7FF72FE32B0), `1.2857143` (max, min when help exists, float @0x7FF72FE32B8), `1.3809524` (help, min without help, float @0x7FF72FE32B4). Data addresses verified with peek.py: DPI factor float @0x7FF72FE3290 = 0.95238096; rounding constant double @0x7FF72FE3198 = 0.5 (`floor(x + 0.5)`).
- Opacity/alpha: `OnSourceConstantAlphaUpdated` uses `byte[cwd+0xF0] / 255.0`.

### Error values
- `E_OUTOFMEMORY` -2147024882 (0x8007000E), `E_INVALIDARG` -2147024809 (0x80070057), `E_FAIL` -2147467259, `E_ACCESSDENIED` -2147024891 (0x80070005), and -2147023496 (0x800704F8, meaning not identified; UpdateInputTransform treats it as success together with E_INVALIDARG and E_ACCESSDENIED).
- Fallback for a GDI failure with no `GetLastError` code: -2003304445 (0x88980003). On error paths where it is returned, E_OUTOFMEMORY is substituted (UpdateHighlights, UpdateNCAreaGeometry).
- `MilInstrumentationCheckHR(5, ..., tag)` is called with each failure; the tags are instrumentation line numbers (decimal in some functions, hex in others, see the pseudocode).

### MIL messages sent by this class (`CResource::Send` on the target's `+0x10`)
- opcode 46 (0x2E): client-area bounds, 56 bytes = `{46, 0, 0, payload[48]}`; payload = `cwd+0x9C..0xCB` (m_rcWindow, m_rcClient-area data block). Sent to the client-area node (`UpdateClientAreaBounds`).
- opcode 50 (0x32): GDI surface, 12 bytes = `{50, 0, surfaceValue}`; `surfaceValue = *(cwd+0x110 ->+0x18)`. Sent to the client-area node (`UpdateGDISurface`).
- opcode 31 (0x1F): live-preview opacity, 16 bytes = `{31, 0, double}`. Sent to the window's own visual (`LivePreviewAnimation_Animated`).

### Strings and globals
No string constants are referenced directly. The DWMWindow theme name is in `CDesktopManager`. Titles come from `cwd+0x10` (WCHAR*).

## Relationships
- **Created by:** `CTopLevelWindow::Create(channel, out)` (0x7FF72FB1254), stored at `CWindowData::m_pTopLevel` (`cwd+0x120`) by `CWindowList::ShowHide` (per CWindowData.md). Clones: `CloneVisualTree` (0x7FF72FBEAB0) and `CloneVisualTreeForLivePreview` (0x7FF72FC1948), used for live-preview / Flip3D / thumbnail representations.
- **Owns:** 27 `CMeshImage` part meshes (`+0x118`), `CMesh2DVisual` root (`+0xF8`), 3 to 5 `CCanvas`, `CImage` (icon, env map), `CText` (title), 4 `CButton`, `CClientArea` (`+0x1F0`), 4 glass `CResource` geometries, a client-blur geometry, `CGlassColorizationResources`, `CLivePreviewTimeline`, and the mouse-over and captured-button strong refs. Destructor releases all of them.
- **Reads (never writes) from `CWindowData`** (`cwd` at `+0x2C8`, not owned): `+0x10` title; `+0x18` `IDwmWindow*` (`GetBlurBehindGeometry`, vt+0x100, used in client blur); `+0x28` HWND; `+0x30` m_rcVisual (window rect), `+0x40` client NC insets, `+0x50` glass margins (0x7FFFFFFF on all four = sheet of glass), `+0x60` scaled border thickness, `+0x64` style, `+0x68` exstyle, `+0x6C` class style (`CS_NOCLOSE` 0x200), `+0x70` client node handle (non-zero = client content), `+0x78` HICON, `+0x8C/+0x90` window scale, `+0x94/+0x98` pixel-aligned scale, `+0x9C` m_rcWindow, `+0xCC` client margins raw, `+0xDC` glass margins raw, `+0xF0` source constant alpha, `+0xF4` theme attributes, `+0x100` clip resource, `+0x110` GDI surface, `+0x120` the TLW itself, `+0x130` snapshot representation, `+0x138` iconic representation; flags bytes `+0x1D0..+0x1D3` (see below).
  - cwd flag bits used: `+0x1D0`: 0x02 active, 0x10 (ctor-set, gates NC style), 0x80 ghost (close button). `+0x1D1`: 0x01 StyleChange getter (`vt+0x90`; feeds the 0x20000 style bit), 0x02 force-iconic, 0x04 in Flip3D (frames 6/7), 0x10 blur-behind enabled, 0x20 blur transition on maximized. `+0x1D3`: 0x80 force active-window appearance (frame "alt" branch, sign bit).
- **Calls into CVisual base:** `SetDirtyFlags`, `AddChild`, `RemoveChild`, `InsertChildAfter`, `SetInsetFromParent` (and Left/Top/Right/Bottom variants), `SetSize`, `SetOffset`, `SetScale`, `SetOpacity`, `SetRTLMirror`, `SetIsVisible`, `ClearInstructions`, `AddInstruction`, `Initialize`, `CloneVisualTree`, `DoHitTest`, `TransformFromParent`, `GetLocalToWorldTransform`, `SetRenderForCapture`, `SetHasContextualizedOpacity`, `ApplyContextualizedOpacityParameter`, `MouseEnter/MouseLeave`.
- **Calls into subclasses** (each in its own doc): `CMeshImage` (Create, SetBitmapSource, SetSize, SetInsetFromParent, SetViewPort, SetGeometry, SetOpacity, SetHiddenMargins, DisconnectFromParent), `CMesh2DVisual::InsertAfterMeshImage`, `CTopLevelMesh2DVisual::GetInstructionForLivePreview`, `CImage` (Create, SetBitmapSource, SetViewPort, SetGeometry), `CCanvas::Create`, `CText` (SetText, SetColor, SetGlowImage, SetGlowOpacity, SetFont, SetRTLReading, SetReverseAlignment, SetTopLevelWindow), `CButton` (SetVisualStates, SetEnabled, SetGhost, SetMouseCapture, SetReverseRTLMirror), `CClientArea` (Create, SetMaximizedClipMargins), `CDrawGlassInstruction::Create`, `CDrawOcclusionRectangleInstruction::Create`, `CGlassColorizationResources::Create`, `CLivePreviewTimeline` (ctor, GetCurrentOpacity, RestartTimeline), `CTimelineBase::IsFinished`, `CWindowIconic` (Create, OnGlobalTimeUpdated), `CWindowData` (NotifySWROfMarginOrSizeChange, NotifyRepresentationChanged, GetWindowRestoreRect).
- **Calls into CDesktopManager (static instance):** `GetAdjustedEnvironmentMapOpacity`, `GetEffectiveGlassColorizationParameters`, `SetGlassColorizationColorResource`, `RegisterForGlobalTimeChangeNotification`, `UnregisterForGlobalTimeChangeNotification`; reads fields `+0x12`, `+0x9C`, `+0xA0`, `+0x100`, `+0x148` (flip timeline), `+0x280`, `+0x290/+0x298`, `+0x328`, `+0x330`.
- **Calls into dwmcore resource helpers:** `ResourceHelper::CreateGeometryFromHRGN`, `CreateCombinedGeometry(a, b, 1)`, `CreateRectangleGeometry(x,y,w,h,&out)`; `CBitmapSource::Create(atlas, rect, margins, &out)` and `CBitmapSource::CreateCompressedBitmap(hInst, hTheme, 0, channel, &out)`.
- **Win32:** USER32 (`AdjustWindowRectEx`, `GetSystemMetrics`, `GetSysColor`, `MonitorFromRect`, `GetMonitorInfoW`, `SetWindowRgnEx`, `UpdateWindowTransform`), GDI32 (`CreateRectRgn`, `CreateRectRgnIndirect`, `CreateRoundRectRgn`, `CombineRgn`, `DeleteObject`), UxTheme (`GetThemeRect`, `GetThemeMargins`, `GetThemeInt`, `GetThemeColor`), KERNEL32 (`SetLastError`, `GetLastError`). `D2DMatrixScaling`, `D3DXVec2TransformCoord` are DWM math helpers.
- **Heap:** `WPF::g_pProcessHeap` vtable: `+0x10` Alloc, `+0x20` Free. Sizes: CTopLevelWindow 736, CButton 384, CText 400, CTopLevelMesh2DVisual 272, WindowFrame 1264, CLivePreviewTimeline 80.
- **Static state** lives in `s_rgpwfWindowFrames` (8 frames), the two atlas bitmaps, `s_iDpiIndex`, `s_marMinInflationThickness`; released in `CleanupThemeStatics` (called from CDesktopManager teardown).

## Re-implementation notes
1. **Validation order is the contract.** `ValidateVisual` must run in exactly the order in its section (window scale, margins/style, client-area bounds, GDI surface, title, icon, NC positions, base validate, colorization, blur, client blur, occlusion, highlights, env map, input transform, SWR notify, window region, live-preview tick). Each step clears only its own dirty bits (`D &= 0xFE9F1FFF` after the margins step).
2. **Dirty-bit snapshot.** `ValidateVisual` snapshots the word at entry. Several branches test the snapshot (`v7`, `v5`, `v6`, `v8`, `v33`, `v34`, `v35`), not the live word. Re-implement with the same snapshot semantics.
3. **Early state.** Constructor sets `byte[+0xE0] |= 3` and fills all four margin sets with `-1`. `Initialize(channel, true)` sets `byte[+0xE0] |= 8` and creates nothing else; the first `Initialize(channel, false)` builds the tree.
4. **`s_marMinInflationThickness`, `s_iDpiIndex` are populated in `ReadSystemMetrics`** before any frame code runs. `s_iDpiIndex` is reset to -1 there so UpdateButtonVisuals recomputes it.
5. **GDI error handling.** Each HRGN/Combine failure reads `GetLastError()` and converts with `HRESULT_FROM_WIN32` (or the fallback -2003304445). E_OUTOFMEMORY is substituted on the fallback path. Keep the same mapping for compatibility with the tags.
6. **Frames are shared across instances.** The 8 WindowFrame objects and their bitmaps are process-wide. `EnsureImages` returns early when the frame array is non-empty; `CleanupThemeStatics` destroys them. Clones (CloneVisualTree) share the same frames.
7. **Pseudocode artifacts** are resolved from the disassembly (see the method sections): `UpdateMargins` sizes, `UpdateNCAreaButton` width, `UpdateWindowVisuals` hidden-margin codes and RTL argument, `UpdateSideHighlights`, `UpdateOcclusionHints`, `UpdateMarginsDependentOnStyle` clip argument, `UpdateCapturedButton` capture argument, `s_iDpiIndex`. Only the `ValidateVisual` goto structure is reconstructed by hand.
8. **The UpdatePinnedParts table** is a 27 x 24-byte struct array (inset + width + height per part) written with a decompiler-broken stride; the entries in the section above are the true ones.
9. **Frame metric layout:** `WindowFrame+0x4D4..0x4E8` are read as floats/ints by several functions. Keep the exact offsets, because `WindowFrame` is filled from the atlas by code that uses index arithmetic (`0x310 + 16X + 8v`).
10. `CMesh2DVisual::CloneVisualTree` (through `CTopLevelWindow::CloneVisualTree`, a snapshot) makes the source's mesh images drop their mesh resources but only marks the mesh layout dirty, so the frame mesh is not rebuilt until a part's size or offset changes. A `CloneVisualTreeForLivePreview(true, ...)` in that state dereferences a NULL mesh resource in `CTopLevelMesh2DVisual::GetInstructionForLivePreview` (the original has no check either). Probably unreachable: snapshots are taken from windows being minimized or destroyed, and Peek then shows the snapshot. `/src` keeps the behavior.
11. `CloneVisualTreeForLivePreview` sets `VISUAL_STATE_NOCLONE` on the caption buttons when `fMeshOnly` is set and never clears it (the five other visuals are cleared). A later snapshot of that window would leave its buttons out. Kept in `/src`; `udwm.md` 16.3 (flags left set on failure) is fixed.
12. `GetCurrentStyle` picks the small caption height from bit 0x80 of the window style (`cwd+0x64`), not WS_EX_TOOLWINDOW; for top-level windows that is a class-specific style bit (e.g. `DS_MODALFRAME`). Probably a bug in the original; kept.
13. The Windows 10 `DWMWindow` theme class (seen with a Windows 7 style theme on Windows 10) has the atlas rectangles but not the per-state ints 2430/2432 and several margins, so `EnsureImages` fails there with ERROR_NOT_FOUND. Only a Windows 7 theme exercises the atlas code (host tests use recorded theme data, the VM the real one).

## Open questions
None open.

Resolved:
- ~~First-pass pseudocode questions~~ resolved (verified in the disassembly, recorded in the method sections): `SetMargin` semantics (clamp to reference, `MARGINS*` 6th argument); `UpdateMargins` sizes (client-inner width and height); `UpdateNCAreaButton` width (active and inactive); `UpdateSideHighlights` second `cyBottomHeight`; `UpdateOcclusionHints` `v7` (= `style & 0x20`); `UpdateWindowVisuals` hidden-margin codes (v17..v19 = 9, 2, 4) and the RTL mirror argument; the `SetClipMargins` argument (`&clip` or NULL); the `s_iDpiIndex` formula; `GetCurrentStyle` bits (full logic); the caption-button and title-bar tables; the glyph and glow tables; the NC-helper tables and frame states; `SetMouseCapture` argument.
- ~~Hidden-margin flag meaning~~ confirmed: `CAnimatedGlassSheet::Initialize` builds the mask from the sides whose inset is `0x7FFFFFFF`, as `l→1, r→2, t→4, b→8` (see `CAnimatedGlassSheet.md`). So 1 = left, 2 = right, 4 = top, 8 = bottom.
- ~~`CMeshImage` and `CText` offsets~~ cross-checked: `CMeshImage` `+0x18/+0x1C` (size), `+0x44` (colour) and `+0x48/+0x50` (source, rects) are confirmed in `CMeshImage.md`/`Mesh2D.md`. `CText+0x188` is `m_glowInset`, written here as `(-m.cxLeftWidth, -m.cyTopHeight)` of `(+0xE0 & 4) ? m_marClip : m_marOutside` (asm 0x7FF72FA5B6B/0x7FF72FA5DD7); see `CText.md`.
- ~~`CBitmapSource` offsets~~ confirmed against `CBitmapSource.md`: `+0x18` size, `+0x20` `m_nineGrid` (sizing margins), `+0x30` `m_outset`, `+0x40` `m_contentMargins` (`TMT_CONTENTMARGINS`), so `+0x48`/`+0x4C` are its `cyTopHeight`/`cyBottomHeight`.
- ~~Opcodes 31/46/50~~ resolved from dwmcore's dispatcher: 31 = `VISUAL_SETALPHA` (on the window's visual), 46 = `WINDOWNODE_SETBOUNDS` (client-area node bounds), 50 = `WINDOWNODE_SETSPRITEIMAGE` (binds the GDI surface as the node's image). See `udwm.md` §5.
- ~~Third argument of `CreateCompressedBitmap`~~ resolved: unused. `CBitmapSource::CreateCompressedBitmap` (0x7FF72FB8AC0) never reads `r8d`; it overwrites it with the `iStateId` 0 of `GetThemeStream(hTheme, 0, 0, 213 /*TMT_DISKSTREAM*/, …, hInst)`. Its only caller passes 0, so it is an LTCG-specialized parameter (presumably a part or state id).
- ~~Frames 6 and 7 without caption colour and button glows~~ resolved as far as the binary can tell: nothing writes them. Frames 6/7 are the Flip3D frames (`CTLW_STYLE_FLIP3D`, set while `WD1_IN_FLIP3D`, which `CWindowSnapshot::Initialize` also sets while it clones a window, so snapshots use frame 7 too), and the `WindowFrame` allocation is zeroed (`AllocClear(1264)`, CTopLevelWindow.c:4550), which leaves their caption colour 0, so such a window draws its title black whatever `COLOR_CAPTIONTEXT` says (the same as the Aero default, which is black). The missing button glows never show because the caption buttons can't be hovered while Flip3D owns the input. `/src` reproduces both.
- ~~Frame pairs 0/1 versus 4/5~~ resolved (layer 5): style bit 0x2 is the tool-window frame, so 4/5 are the tool-window frames, and "alt" is simply active (foreground or forced active appearance).
- ~~`desk+0x100` = `iSmCaptionHeight`~~ confirmed: `CDesktopManager` fills `desk+0x88` with `SystemParametersInfoW(SPI_GETNONCLIENTMETRICS /*0x29*/, 0x1F8, desk+0x88, 0)` (0x7FF72FB5454), the 504-byte `NONCLIENTMETRICSW` with `iPaddedBorderWidth`. In that struct `iSmCaptionHeight` is at +0x78, i.e. `desk+0x100`.
- ~~Clone callers~~ resolved (cross-class): `CWindowSnapshot` (the snapshot holds `CloneVisualTree` of the TLW), `CLivePreview` (`CloneVisualTreeForLivePreview`, copies A/B per window), and `CThumbnailVisual`/`CSecondaryWindowRepresentation` (thumbnails reference the visual instead of cloning it). `Initialize(channel, true)` is called only from `CTopLevelWindow::CloneVisualTree` (virtual slot 19 via `[r9+98h]` with `r8b = 1`, 0x7FF72FBEB07). `CTopLevelWindow::Create` makes the other call (0x7FF72FB12AF). So "deferred" means "this TLW is a clone".
- ~~Margin names~~ resolved: the public symbols carry no member names. `m_marInflation`, `m_marGlass`, `m_marOutside` and `m_marClip` are ours, chosen from their use; the values and the arithmetic are verified.
- ~~`UpdatePinnedParts` `INF`~~ confirmed: `0x7FFFFFFF` is the canvas "unset" value (`CVisual::DoCanvasLayout` treats an INT_MAX margin as "not anchored on that side", and `CMeshImage` hidden-margin masks are built from INT_MAX sides).
