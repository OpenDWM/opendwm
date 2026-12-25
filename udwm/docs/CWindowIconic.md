# CWindowIconic

**Base:** `CBaseObject` (refcount at +0x08, virtual dtor slot 0) · **Implements:** none · **Size:** 0x78 bytes (from `CWindowIconic::Create`, `HeapAlloc(120)`)
**Source:** `../shared/dll/udwm/export/classes/CWindowIconic.c` (25 functions) + `_dynamic_initializer_for__CWindowIconic.c` (static init, 0x7FF72FBA3C4) + `_dynamic_atexit_destructor_for__CWindowIconic.c` (0x7FF72FE1264)

## Purpose
A `CWindowIconic` is the "iconic representation" of one top-level window: the icon-sized picture DWM composes for a window that has no live content to show (the consumers are not verified here; taskbar/Aero Peek fallback is a guess). It owns a private composition subtree (client area -> canvas -> central image) under its own top-level visual, plus a cloned `CWindowData` (`m_pIconicData`) that carries a copy of the window's geometry, style, icon and title for rendering.

The representation is chosen by `CIconicBitmapRegistry` (`m_representationType`, see `CIconicBitmapRegistry.md`):
- `0` icon: the window icon (`hIcon`), or `IDI_APPLICATION` if neither icon exists.
- `1` waiting: an 18-frame spinner (`s_rgpBitmapPendingImages`) driven by a 0.54 s timeline, while udwm waits for the application to supply a bitmap.
- `2` bitmap: an application-supplied `CBitmapSource` (from `DwmSetIconicThumbnail` / `DwmSetIconicLivePreviewBitmap`).

Two kinds exist. Thumbnail iconics (`m_bLivePreview == 0`) are created by `CWindowData` (`CWindowData.c:971`) and stored in the source window's `+0x138`. Live-preview iconics (`m_bLivePreview == 1`) are created by `CTopLevelWindow.c:6701`. A live-preview iconic is sized from the real window rectangle and is shown immediately.

Lifetime: created by `CWindowIconic::Create` (refcount 1, returned to caller). The source `CWindowData` owns one reference via `+0x138`. The destructor releases the top-level window, the visual children and the bitmap, then frees the clone.

## Field layout
Offsets are bytes. `+0x08` is the `CBaseObject` refcount.

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CWindowIconic::vftable` @ 0x7FF72FE49B0 (see Vtable) |
| +0x08 | DWORD | m_cRef | CBaseObject refcount |
| +0x10 | DWORD | m_representationType | `IconicRepresentationType`: 0 icon, 1 waiting (spinner), 2 bitmap. `Initialize` sets it to 3 so the first `SetRepresentationType` always differs. |
| +0x14 | BYTE | m_bLivePreview (guess) | `a3` of `Create`. Selects live-preview geometry in `UpdateSizeOrMargins`, suppresses the initial `SetBitmap` in `Initialize`, and makes `Initialize` call `CTopLevelWindow::ShowWindow(top, 1)`. |
| +0x15 | BYTE | m_bBitmapFlag | `SetBitmap` `a3`: `DWM_SIT_DISPLAYFRAME` of the app bitmap (source `+0x1D2 & 0x08`; `m_fDisplayFrame` in `/src`). In `OnWindowStyleUpdated` it forces the caption-box style bits when set. |
| +0x18 | CBitmapSource* | m_pBitmap | current bitmap (AddRef'd) set by `SetBitmap`. Used for representation 2, for the size in `UpdateSizeOrMargins`, and as `v3==2` source in `LoadCentralImage`. Released in dtor. |
| +0x20 | DynArrayImpl<0> (CBitmapSourceArray) | m_rgpFrames | spinner frames, element = CBitmapSource* (8 bytes). Data ptr +0x20, count DWORD +0x38. Filled by `CBitmapSourceArray::CopyAndAddRef` from `s_rgpBitmapPendingImages`. |
| +0x40 | CTimeline<unsigned int>* | m_pFrameTimeline | 56-byte object, period 0.54 s. Created in `SetRepresentationType(1)`, released in `CleanupAnimationResources`. |
| +0x48 | CWindowData* | m_pSourceWindow | the real window this iconic represents. Not owned. |
| +0x50 | CWindowData* | m_pIconicData | owned clone, 536 bytes. Its geometry, style, icon and title are copied from `+0x48`. Its `+0x120` (top-level) and `+0x138` (back-pointer to this) are set in `Initialize`. |
| +0x58 | CTopLevelWindow* | m_pTopLevel | owned. Root of the iconic's visual tree. `AddRef`'d in `Initialize` for the clone's `+0x120`. |
| +0x60 | CImage* | m_pCentralImage | owned. Shows the bitmap; `SetSize` and `SetBitmapSource`. |
| +0x68 | CCanvas* | m_pCanvas | owned. Holds the gradient `CRectangleInstruction` (spinner/icon backdrop) and is parent of the image. |
| +0x70 | CClientArea* | m_pClientArea | owned. Root of the content subtree; child of canvas. |

Fields of the CLONE (`m_pIconicData`, 536 bytes) that CWindowIconic reads or writes (all offsets relative to the clone):

| Offset | Meaning (as used by CWindowIconic) |
|--------|------|
| +0x20, +0x28 | copied from source +0x20/+0x28 in `Initialize`. +0x28 is the HWND (used by `WasMaximized`, `PostMessage` targets in the registry). |
| +0x30 | RECT (16 bytes): window rect copied from source +0x30 by `UpdateCloneSize`. |
| +0x40 | MARGINS (16 bytes): cxLeftWidth, cxRightWidth, cyTopHeight, cyBottomHeight (non-client frame size from `AdjustWindowRectEx`). |
| +0x64 | DWORD dwStyle (copied from source +0x64, then modified in `OnWindowStyleUpdated`) |
| +0x68, +0x6C | DWORD copies of source +0x68/+0x6C (`OnWindowStyleUpdated`) |
| +0x70 | `m_hClientNode`: the handle of this iconic's `CClientArea` visual resource (`Initialize` step 11), standing in for the window's client node |
| +0x78 | HICON, copied from source +0x78 (`OnIconUpdated`). Second choice in `LoadCentralImage`. |
| +0x80 | HICON, copied from source +0x80. First choice in `LoadCentralImage`. |
| +0x8C, +0x90 | `m_scaleX/Y`, the DPI scale; 1.0 in the clone (`UpdateCloneSize`). `GetWindowRectForLivePreview` reads the source's (or snapshot's) values. |
| +0x94, +0x98 | floats, also set to 1.0 by `UpdateCloneSize`. |
| +0x9C | RECT copy of +0x30 (`UpdateCloneSize`). Read by `UpdateClientArea` as the content rectangle. |
| +0xCC | MARGINS copy of +0x40 (`UpdateCloneSize`). Read by `UpdateClientArea`. |
| +0xF0 (240) | BYTE constant alpha copied from source +0xF0 (`OnAlphaUpdated`) |
| +0xF4 (244) | DWORD copied from source +0xF4 (`OnWindowStyleUpdated`) |
| +0x118 (280) | (source only) app bitmap CBitmapSource*, owned by CIconicBitmapRegistry |
| +0x120 (288) | clone: owned ref to m_pTopLevel |
| +0x138 (312) | clone: non-owning back-pointer to this iconic. Source: owning reference to the iconic (set by `Create`). |
| +0x1D0 (464) BYTE flags | bit 0x08: geometry dirty (set in `UpdateCloneSize`). bit 0x10: style dirty (set in `OnWindowStyleUpdated`). bit 0x02 copied from source in `OnWindowStyleUpdated`. |
| +0x1D1 (465) BYTE flags | bit 0x40 set in `Initialize`. bit 0x80 copied from source in `OnColorizationUpdated` (other bits kept). bit 0x04 copied from source in `OnWindowStyleUpdated`. |
| +0x1D2 (466) (source only) | window flags owned by CIconicBitmapRegistry, read here: 0x04 = `DWMWA_HAS_ICONIC_BITMAP` (also the MDI-owner check in `GetWindowRectForLivePreview` / `WasMaximized`); 0x08 = `DWM_SIT_DISPLAYFRAME` of the app bitmap (copied to `m_bBitmapFlag`); 0x10 = bitmap request pending; 0x20 = request expired (set by registry `ProcessTick`). |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FDB2F8 | `CWindowIconic::\`vector deleting destructor'` (calls `~CWindowIconic`) |
| 1 | +0x08 | 0x7FF72FE49B8 | (null) | zero pointer in the binary (peek.py); the vtable has only the deleting destructor. The next vtable, `WPF::HeapBase`, starts at 0x7FF72FE49C0. |

The class has no other virtual methods in the dump. Every method below is a direct call.

## Methods

### `static void CWindowIconic::CleanupThemeStatics(void)` — 0x7FF72FB5E64
`CBitmapSourceArray::ReleaseContents(&s_rgpBitmapPendingImages, 1)`: releases every frame and shrinks the buffer (ShrinkToSize(8)).

### `static HRESULT CWindowIconic::EnsureThemeStatics(void)` — 0x7FF72FB9A38
Builds the global spinner frame array.
```
hr = CTopLevelWindow::CreateBitmapsFromAtlasImageStrip(
        *(HTHEME*)(CDesktopManager::s_pDesktopManagerInstance + 0x328),  // desktop+101*8
        68, 18, 0, &s_rgpBitmapPendingImages);     // DWMWindow theme part 68: an 18-frame strip
if (hr < 0) MilInstrumentationCheckHR(5, 0, 0, hr, 0x31A);
return hr;
```

### `CWindowIconic::CWindowIconic(void)` — 0x7FF72FDB2B8
`CBaseObject::CBaseObject(this)` (refcount=1), set vftable, `DynArrayImpl<0>(this+0x20, 0, 0)`. Other fields are not initialised here (they are zeroed by the caller's heap allocation in `Create`).

### `virtual CWindowIconic::~CWindowIconic(void)` — 0x7FF72FDB338
1. vftable = CWindowIconic::vftable.
2. `CleanupAnimationResources()`.
3. Release, in this order and null-checked: `+0x58` (top-level), `+0x68` (canvas), `+0x70` (client area), `+0x60` (central image), `+0x18` (bitmap).
4. If clone `+0x50` non-null:
   - Release clone `+0x120` (the top-level it AddRef'd in `Initialize`).
   - Free clone: if `clone+0x10` (intrusive list head) != `clone+0x1E0` (sentinel), the pseudocode calls heap vtable slot +0x20 with only the heap object (diagnostic path, likely an assertion that the list is empty; unresolved). Then `DynArrayImpl<0>` dtors at clone +0x1B0, +0x188, +0x168, +0x140, then heap free (heap vtable slot +0x20 with the clone). `this+0x50 = 0`.
5. `DynArrayImpl<0>` dtor at `this+0x20` (frame array; data buffer freed if `data != alloc`).
6. `CBaseObject::~CBaseObject`.

Not released here: `+0x48` (source window, not owned) and `+0x40` (timeline; released by `CleanupAnimationResources`).

### `static HRESULT CWindowIconic::Create(CWindowData* src, CWindowIconic** out, bool bLivePreview)` — 0x7FF72FDB440
```
p = heap_alloc(WPF::g_pProcessHeap, 120)       // vtable slot +0x10 of heap object
if (!p) return E_OUTOFMEMORY (0x8007000E)     // trace line 0x3D
p = CWindowIconic::CWindowIconic(p)
p->m_bLivePreview (+0x14) = bLivePreview
hr = CWindowIconic::Initialize(p, src)
if (hr >= 0) { *out = p; p = null; }          // ownership to caller
else trace 0x41
if (p) {                                       // failed: unregister and free
    CIconicBitmapRegistry::IconicRepresentationDestroyed(desktop+0x70, src);
    CBaseObject::Release(p);
}
return hr
```
Callers: `CWindowData.c:971` with `bLivePreview = 0` and out = `&srcWindow->+0x138`; `CTopLevelWindow.c:6701` with `bLivePreview = 1`.

### `HRESULT CWindowIconic::Initialize(CWindowData* src)` — 0x7FF72FDB51C
Strict order. The first failure returns `hr` (trace line noted):
1. `+0x48 = src`. `+0x10 = 3`.
2. `clone = heap_alloc(536)` then `CWindowData::CWindowData(clone)`; fail -> E_OUTOFMEMORY (0x5E). `+0x50 = clone`.
3. `CTopLevelWindow::Create(desktop->channel (desktop+0x20), &this->+0x58)` (0x63).
4. `clone+0x120 = top; AddRef(top)`. `clone+0x138 = this`. `CTopLevelWindow::SetWindowData(top, clone)`.
5. `top+0xE0 |= 0x20` (BYTE at top+224). `clone+0x28 = src+0x28; clone+0x20 = src+0x20` (QWORDs). `clone+0x1D1 |= 0x40`.
6. `CCanvas::Create(channel, &this->+0x68)` (0x7F).
7. `CImage::Create(channel, &this->+0x60)` (0x80).
8. `CVisual::AddChild(canvas, image, 1)` (0x81) — image becomes child of canvas.
9. `CClientArea::Create(channel, 0, &this->+0x70)` (0x82).
10. `CVisual::AddChild(clientArea, canvas, 1)` (0x83).
11. `clone+0x70 (m_hClientNode) = m_pClientArea->m_pVisualRes ? m_pClientArea->m_pVisualRes->handle : 0`: the clone's "client node" is the iconic's own client-area visual.
12. `CIconicBitmapRegistry::RegisterIconicRepresentation(desktop+0x70, this, &type)`. Its HRESULT is ignored here; `type` = 0/1/2.
13. `SetRepresentationType(this, type, false)` (0x8B).
14. `OnColorizationUpdated(this, false)`, `OnAlphaUpdated(this, false)`, `OnTitleUpdated(this, false)`, `OnIconUpdated(this, false)` (0x8C..0x8F).
15. If `!m_bLivePreview`: `SetBitmap(this, src+0x118, (src+0x1D2 & 0x08) != 0, false)` (0x92).
16. `LoadCentralImage()` (0x94). `OnWindowStyleUpdated(this, false)` (0x95). `UpdateSizeOrMargins(this, false)` (0x96).
17. If `m_bLivePreview`: `CTopLevelWindow::ShowWindow(top, 1)`.

### `HRESULT CWindowIconic::LoadCentralImage(void)` — 0x7FF72FDB860
Builds the content of `m_pCentralImage` from the current representation.
- Mode 0 (representation 0, icon):
  - `hIcon = clone+0x80` if non-null, else `clone+0x78`, else `LoadIconWithScaleDown(NULL, IDI_APPLICATION (MAKEINTRESOURCE 0x7F00), 32, 32, &hIcon)` with `destroy = true`.
  - If no icon: done. Else `CBitmapSource::Create(hIcon, channel, &bmp)` (0xC6). The bitmap is used as in the common tail below. `DestroyIcon(hIcon)` at the end if it was the fallback.
- Mode 1 (representation 1, waiting/spinner):
  - `idx = min(CTimelineBase::GetCurrentValue(timeline), count-1)` where `count = DWORD +0x38`. `bmp = frames[idx]` (AddRef).
- Mode 2 (representation 2, bitmap): `bmp = this+0x18` (AddRef). If null, done.
- Other representation values: returns S_OK with nothing done.
- Common tail when `bmp` != null:
  - `CVisual::SetSize(image, &bmp->size)` — the vtable slot +0x38 of CImage is `CVisual::SetSize(tagSIZE const*)`; `bmp+0x18` is a SIZE (cx low DWORD, cy high DWORD). Error 0xDE.
  - `CImage::SetBitmapSource(image, bmp)` (0xDF).
  - Release bmp (the AddRef'd one).

### `HRESULT CWindowIconic::UpdateClientArea(void)` — 0x7FF72FDB9E8
Computes the content rectangle size and positions the central image.
```
W = max(0, clone[41] - clone[39]) - clone[52] - clone[51]  // right-left minus margins(+0xCC,+0xD0 -> cxLeft,cxRight)
H = max(0, clone[42] - clone[40]) - clone[54] - clone[53]  // bottom-top minus cyTop, cyBottom
```
where `clone[k]` are DWORDs (k*4): rect at +0x9C (`[39]`=left, `[40]`=top, `[41]`=right, `[42]`=bottom) and margins at +0xCC.. (`[51]`=cxLeft, `[52]`=cxRight, `[53]`=cyTop, `[54]`=cyBottom). Clamp each to >= 0 before subtracting.

Then:
- `CVisual::ClearInstructions(canvas)` (after `CCanvas::SetSize`-like call `vtbl+0x38` on canvas with `{W,H}`; error 0xF9).
- If `representation <= 1` (icons and spinner):
  - `CRectangleInstruction::Create(channel, &rect)`; `SetLinearGradientFill(rect, 0, &stru_7FF72FE4520, &stru_7FF72FE4530, 1.0, 0)`; `SetRect(rect, {0,0,W,H})`; `CVisual::AddInstruction(canvas, rect)`. Errors 0x107..0x10B. Release rect.
  - Then `CVisual::SetInsetFromParentLeft(image, (W - bmpW) / 2)`, `SetInsetFromParentTop(image, (H - bmpH) / 2)` where `bmpW/bmpH` are the bitmap size (packed QWORD at `image+0xE0` -> `+0x18`, low/high DWORDs). Note that the second value in the pseudocode is an unassigned register (r9d), so the high DWORD is inferred.
- If `representation == 2`: `SetInsetFromParentLeft(image, 0)`, `SetInsetFromParentTop(image, 0)`.
- Other values: no-op.
- PORT10: an immersive window's colour changes this ("Immersive windows" below).

### `void CWindowIconic::UpdateCloneSize(const RECT& rc, const MARGINS& m)` — 0x7FF72FDBBFC
```
clone+0x40 (MARGINS) = m                 // a3, 16 bytes
clone+0xCC = clone+0x40                  // copy
clone+0x30 (RECT)    = rc                // a2, 16 bytes
clone+0x9C = clone+0x30
clone+0x8C = clone+0x90 = clone+0x94 = clone+0x98 = 1.0f
clone+0x1D0 |= 0x08
```

### `HRESULT CWindowIconic::UpdateSizeOrMargins(bool updateRender)` — 0x7FF72FDBC7C
Recomputes the clone rectangle and margins, then re-renders what changed. Argument `updateRender` (`v35`) gates the final notification.
1. `rc = source+0x30 (RECT)`. `oldRc = clone+0x30`. `oldMargins = clone+0x40`. `style = clone+0x64`.
2. `AdjustWindowRectEx(&zero, style, bMenu=0, dwExStyle=0)` gives the non-client extents. Let `L,T,R,B` = result. Margins = `{cxLeftWidth = -L, cxRightWidth = R, cyTopHeight = -T, cyBottomHeight = B}`.
3. If `m_bLivePreview`: `GetWindowRectForLivePreview(this, &newRc)` (fail -> trace 0x161, return error).
4. Else (thumbnail):
   - `DwmGetIdealIconicThumbnailSize(&ideal)`. This returns BOOL; see `_global.c` (0x7FF72FE0390), which yields 200x200 scaled by DPI and fitted to the work area.
   - If `representation == 2` and `this+0x18` (bitmap) != null: `ext = bitmap->size`. Else `ext = ideal`. PORT10: an
     immersive window with its colour keeps `ideal` with a bitmap too.
   - `newRc.right = -L + R + rc.left + ext.cx` and `newRc.bottom = -T + B + rc.top + ext.cy` (Hex-Rays: `v12 + right + v29.left + cx`, `v13 + bottom + v29.top + cy`, with `v12 = -L`, `v13 = -T`).
5. `UpdateCloneSize(this, newRc, margins)`.
6. `sizeChanged` = (width or height of newRc differs from `oldRc`, each clamped at 0). `posChanged` = (`newRc.left/top` differ from `oldRc.left/top`). `marginsChanged` = (margins differ from the previous margins, computed as `{-L,R,-T,B}` vs old). Note the comparison is against the old clone margins (clone+0x40 before step 5).
7. If `sizeChanged`: `CTopLevelWindow::OnWindowSizeUpdated(top)`; fail -> trace 0x16E, return. Otherwise continue.
8. If `marginsChanged`: `CTopLevelWindow::OnClientMarginsUpdated(top)`. If `posChanged`: `CTopLevelWindow::OnOffsetUpdated(top)`.
9. If `sizeChanged || marginsChanged`:
   - `UpdateClientArea()` (0x17D), `CVisual::RenderRecursive(top)` (0x17E), `CVisual::RenderRecursive(canvas)` (0x17F).
   - If `updateRender`: `CWindowData::NotifySWROfMarginOrSizeChange(source, 1, 1)`.

### `HRESULT CWindowIconic::GetWindowRectForLivePreview(RECT* out)` — 0x7FF72FDBF0C
- `obj = source` (`+0x48`). If `(source+0x1D2 & 4)` and `CWindowData::GetMDIOwner(source)` != null, `obj = MDI owner`.
- `inner = obj+0x130` (a pointer). If `inner` non-null: `out = inner->+0x18 -> +0x30 (RECT)`. Else `out = CWindowData::GetWindowRestoreRect(obj, out, true)` (error 0x1AE).
- If `representation == 2` and `bitmap` (this+0x18) != null:
  - `bw = bitmap->size.cx, bh = bitmap->size.cy`.
  - `regX, regY` = the POINT at `CIconicBitmapRegistry+0x68` (`m_ptLivePreviewOffset`, set by `LivePreviewBitmapReceived`), read here as two ints (`(int)low DWORD` and `(int)high DWORD`).
  - `sx = (int)((float)regX * obj.m_scaleX(+0x8C) + (float)obj.m_margClientScaled.left(+0x40))`, `sy = (int)((float)regY * obj.m_scaleY(+0x90) + (float)obj.m_margClientScaled.top(+0x48))`: the app's offset is in client coordinates, so it is DPI-scaled and moved past the frame.
  - `out.left += sx; out.top += sy;` `out.right = out.left + bw; out.bottom = out.top + bh`.
  - `AdjustWindowRectEx(out, clone+0x64 (style), 0, 0)`.
  - `obj` is the source window or its MDI owner (or that window's snapshot data), not the clone; its `+0x40/+0x48` are `CWindowData::m_margClientScaled` (left, top) and `+0x8C/+0x90` `m_scaleX/Y`.
- Otherwise `out` is the restore rect unmodified.

### `HRESULT CWindowIconic::OnWindowSizeUpdated(void)` — 0x7FF72FDC050
`return UpdateSizeOrMargins(false)`.

### `HRESULT CWindowIconic::OnColorizationUpdated(bool)` — 0x7FF72FDC060
- `clone+0x1D1 = (clone+0x1D1 & 0x7F) | (source+0x1D1 & 0x80)` — the expression `src ^ ((dst ^ src) & 0x7F)` keeps the low 7 bits of the clone and copies bit 0x80 from the source.
- `CTopLevelWindow::OnColorizationUpdated(top)`.
- If the bool argument is set (asm: `test r10b, r10b` on `dl`): `CVisual::RenderRecursive(top)` (trace 0x1E4).
- The clone colour bit is `clone = src ^ ((clone ^ src) & 0x7F)` (asm `xor/and/xor` sequence), i.e. bit 0x80 is copied from the source and bits 0x7F are kept.

### `HRESULT CWindowIconic::OnWindowStyleUpdated(bool renderTop)` — 0x7FF72FDC0DC
```
clone+0x64 = source+0x64
clone+0x68 = source+0x68
clone+0x6C = source+0x6C
clone+0x1D0 |= 0x10                 // style dirty
clone+0xF4 = source+0xF4
clone+0x1D0 bit 0x02 = source+0x1D0 bit 0x02    // bit-select copy
clone+0x1D1 bit 0x04 = source+0x1D1 bit 0x04
clone+0x64 &= 0xFF30FFFF            // clear WS_* 0x00CF0000
if (representation != 2 || this->m_bBitmapFlag)
    clone+0x64 |= 0x00CF0000        // force caption box bits on
clone+0x64 &= ~0x20000000           // clear WS_MINIMIZE
if (WasMaximized(this))
    clone+0x64 |= 0x01000000        // WS_MAXIMIZE
CTopLevelWindow::OnWindowStyleUpdated(top)
if (renderTop) RenderRecursive(top) (trace 0x20F)
```
Note `0x00CF0000` = WS_CAPTION (0x00C00000) | WS_SYSMENU (0x00080000) | WS_MINIMIZEBOX (0x00020000) | WS_MAXIMIZEBOX (0x00010000). `0x01000000` = WS_MAXIMIZE. `0x20000000` = WS_MINIMIZE.

### `HRESULT CWindowIconic::OnIconUpdated(bool renderNow)` — 0x7FF72FDC208
- `clone+0x78 = source+0x78; clone+0x80 = source+0x80` (QWORDs, the HICONs).
- If `renderNow && representation == 0`: `LoadCentralImage()` (0x223), `UpdateClientArea()` (0x226), `RenderRecursive(canvas)` (0x227).
- `CTopLevelWindow::OnIconUpdated(top)`.
- If `renderNow`: `RenderRecursive(top)` (0x22E).

### `HRESULT CWindowIconic::SetBitmap(CBitmapSource* bmp, bool hasBitmapFlag, bool updateNow)` — 0x7FF72FDC2E4
```
if (this+0x18) Release(this+0x18)          // release old first
this+0x18 = bmp; if (bmp) AddRef(bmp)
changed = (this+0x15 != hasBitmapFlag); this+0x15 = hasBitmapFlag
if (updateNow && representation == 2):
    LoadCentralImage() (0x244)
    if (changed) OnWindowStyleUpdated(false)  (0x248)
    UpdateSizeOrMargins(true)  (0x24D)
    RenderRecursive(canvas) (0x24E)
```
Callers include `CIconicBitmapRegistry::ClearBitmap` (`SetBitmap(v3, 0, 0, 1)`) and `AcceptBitmap`.

### `HRESULT CWindowIconic::OnTitleUpdated(bool renderNow)` — 0x7FF72FDC3DC
- `wsz = source+0x10` (a `WCHAR*` title). If null -> E_INVALIDARG (0x80070057), trace 0x260.
- Scan for the NUL terminator, at most 0x7FFFFFFF characters. Not found -> E_INVALIDARG (0x260). Length = count.
- `CWindowData::SetTitle(clone, wsz, length)` (0x262).
- `CTopLevelWindow::OnTitleUpdated(top)`. If `renderNow`: `RenderRecursive(top)` (0x268).

### `HRESULT CWindowIconic::OnSettingsUpdated(ULONG flags, bool)` — 0x7FF72FDC4C0
`CTopLevelWindow::OnSettingsUpdated(top, flags)`, then `RenderRecursive(top)` unconditionally (trace 0x27C). The mangled name is `(K, _N)`, but the pseudocode passes `__int16 a2` and never reads the bool, so the bool is not used here. Treat the flags as 16-bit until IDA confirms.

### `HRESULT CWindowIconic::OnAlphaUpdated(bool renderNow)` — 0x7FF72FDC508
- `clone+0xF0 = source+0xF0` (BYTE, constant alpha).
- `CTopLevelWindow::OnSourceConstantAlphaUpdated(top)`.
- If `renderNow` (the bool argument, asm `test r9b, r9b`): `RenderRecursive(top)` (0x290).

### `HRESULT CWindowIconic::OnRepresentationTypeUpdated(void)` — 0x7FF72FDC570
`CIconicBitmapRegistry::RegisterIconicRepresentation(desktop+0x70, this, &t)`, then `SetRepresentationType(this, t, true)` (0x2A2). Called from the registry when the window's bitmap state changes (`WindowCanHaveIconicBitmapChanged`, `AcceptBitmap`, `BitmapReceived`, `LivePreviewBitmapReceived`, `ProcessTick`). The `RegisterIconicRepresentation` return is ignored.

### `HRESULT CWindowIconic::SetRepresentationType(IconicRepresentationType newType, bool updateNow)` — 0x7FF72FDC5CC
```
old = this+0x10; this+0x10 = newType
if (newType != old):
    if (newType == 1):                                    // entering waiting/spinner
        CBitmapSourceArray::CopyAndAddRef(this+0x20, &s_rgpBitmapPendingImages)  (0x2A9 on fail)
        t = heap_alloc(56); if (t) { CTimelineBase::CTimelineBase(t, 0.54); t->+0x28 = 0; t->+0x2C = (r8d, uninit); t->+0x30 = 0; t->vtable = CTimeline<unsigned int>::vftable }
        this+0x40 = t; if (!t) fail E_OUTOFMEMORY (0x2BB)
        CTopLevelWindow::StartIconicAnimation(top)
    elif (old == 1):
        CleanupAnimationResources()
    if (updateNow):
        OnWindowStyleUpdated(false)  (0x2C6)
        LoadCentralImage()           (0x2C7)
        UpdateSizeOrMargins(true)    (0x2C8)
        UpdateClientArea()           (0x2C9)
        RenderRecursive(top)         (0x2CC)
        RenderRecursive(canvas)      (0x2CD)
```
(Trace line numbers as printed; the pseudocode uses 697, 710..717.) The timeline `+0x2C` DWORD is `[this+0x38]` (frame count, asm-confirmed).

### `bool CWindowIconic::WasMaximized(void)` — 0x7FF72FDC75C
```
obj = clone                                              // +0x50
if ((source+0x1D2 & 4) && (owner = CWindowData::GetMDIOwner(source)) != null) obj = owner
if (GetWindowPlacement(obj->HWND /* +0x28 */, &wp)) return (wp.flags & WPF_RESTORETOMAXIMIZED) != 0
return false
```

### `void CWindowIconic::CleanupAnimationResources(void)` — 0x7FF72FDC7B8
`CTopLevelWindow::StopIconicAnimation(top)`; `CBitmapSourceArray::ReleaseContents(this+0x20, true)`; if `this+0x40` (timeline) -> Release and null.

### `HRESULT CWindowIconic::OnGlobalTimeUpdated(void)` — 0x7FF72FDC7F4
Frame advance for the spinner, called from the global tick.
```
idx = min(CTimelineBase::GetCurrentValue(this+0x40), count-1)    // count = DWORD +0x38
if (frames[idx] != image->+0xE0 (current bitmap source of CImage)) {
    LoadCentralImage()
    RenderRecursive(canvas)
}
if (CTimelineBase::IsFinished(timeline)) CTimelineBase::Restart(timeline, 0.54)
return 0
```

## Immersive windows (PORT10)

Not in the original: 10240's `CImmersiveWindowIconic` (`_UpdateSolidFill` `0x180071D14`), drawn by this class.
`HasImmersiveColor()`: not the live preview, and the source window has `WD4_IMMERSIVE_ICONIC_COLOR`
(`CIconicBitmapRegistry.md`, "Immersive windows"). Then:
- `UpdateSizeOrMargins` keeps the ideal iconic size with a bitmap (the plate is smaller than the thumbnail).
- `UpdateClientArea` fills the client area with the window's colour (`CRectangleInstruction::SetSolidFill`, opaque)
  instead of the gradient, for the bitmap too, and centres the central image (icon, spinner frame or the shell's logo).
- `OnImmersiveColorUpdated()`: the colour came alone (`CWindowList::SetIconicBitmapBackgroundColor`):
  `UpdateSizeOrMargins(true)`, `UpdateClientArea`, `RenderRecursive(canvas)` (trace ids `0x4F20` to `0x4F22`).
Windows 7's look is unchanged: no window is immersive there.

## Constants, strings, registry values, messages
- `IconicRepresentationType`: 0 icon, 1 waiting/spinner, 2 bitmap (values as used in `LoadCentralImage` switch and in the registry).
- Spinner: `CreateBitmapsFromAtlasImageStrip(HTHEME=desktop+0x328, 68, 18, 0, ...)`. Timeline period 0.54 seconds (double constant passed to `CTimelineBase`).
- Fallback icon: `IDI_APPLICATION` (`MAKEINTRESOURCE(0x7F00)`) at 32x32, loaded through COMCTL32 `LoadIconWithScaleDown`.
- Style manipulation constants: `0xFF30FFFF` (clear), `0x00CF0000` (force caption box bits), `0x01000000` (WS_MAXIMIZE), `0x20000000` (cleared, WS_MINIMIZE).
- HRESULTs: E_OUTOFMEMORY `0x8007000E`, E_INVALIDARG `0x80070057`, E_FAIL `0x80004005`, E_HANDLE `0x80070006` (CBitmapSource::Create null), `0x80070216` (ERROR_ARITHMETIC_OVERFLOW, count overflow in registry).
- Desktop manager offsets used: `+0x20` MIL channel, `+0x70` CIconicBitmapRegistry*, `+0x328` HTHEME.
- Globals: `CWindowIconic::s_rgpBitmapPendingImages` (CBitmapSourceArray, 0x7FF72FBA3C4 init / 0x7FF72FE1264 atexit dtor).
- Gradient stops (`.rdata`, read with `tools/peek.py`): `stru_7FF72FE4520` = RGBA {1.0, 1.0, 1.0, 1.0} (white, opaque); `stru_7FF72FE4530` = RGBA {0.6, 0.6, 0.6, 1.0} (grey, opaque). Linear gradient from white to grey across the content rectangle.

## Relationships
- Created by `CWindowData` (`thumbnail`) and `CTopLevelWindow` (`live preview`).
- Owned by its source `CWindowData` (`+0x138`, one reference) and by `CIconicBitmapRegistry` only through pointer use (`this[12]` = live-preview iconic; `RegisterIconicRepresentation` AddRefs it).
- Calls: `CTopLevelWindow` (Create, SetWindowData, ShowWindow, OnWindowSizeUpdated, OnClientMarginsUpdated, OnOffsetUpdated, OnWindowStyleUpdated, OnIconUpdated, OnTitleUpdated, OnSettingsUpdated, OnSourceConstantAlphaUpdated, OnColorizationUpdated, StartIconicAnimation, StopIconicAnimation); `CVisual` (AddChild, RenderRecursive, SetInsetFromParentLeft/Top, ClearInstructions, AddInstruction, SetSize via vtbl+0x38); `CImage` (Create, SetBitmapSource); `CCanvas`, `CClientArea`; `CRectangleInstruction`; `CBitmapSource` (Create from HICON); `CBitmapSourceArray` (CopyAndAddRef, ReleaseContents); `CTimelineBase`/`CTimeline<unsigned int>`; `CWindowData` (ctor, SetTitle, NotifySWROfMarginOrSizeChange, GetMDIOwner, GetWindowRestoreRect); `CIconicBitmapRegistry` (RegisterIconicRepresentation, IconicRepresentationDestroyed); `DwmGetIdealIconicThumbnailSize` (`_global.c`); `AdjustWindowRectEx`, `GetWindowPlacement`, `LoadIconWithScaleDown`, `DestroyIcon`.

## Layer 6 findings (re-implementation, `src/CWindowIconic.cpp`)
- The clone's flag bits, with the `CWindowData` names: `+0x1D0` 0x08 `WD0_DPIAWARE` (set by `UpdateCloneSize`:
  the copy is unscaled), 0x10 `WD0_NCRENDERING` (`OnWindowStyleUpdated`), 0x02 `WD0_FOREGROUND` (copied);
  `+0x1D1` 0x40 `WD1_DXCONTENT` (set in `Initialize`, so the copy is never a "simple client area"), 0x80
  `WD1_GDI_OPAQUE` (copied by `OnColorizationUpdated`), 0x04 `WD1_IN_FLIP3D` (copied).
- Clone `+0x70` is `m_hClientNode`: the handle of the `CClientArea`'s visual resource, so the frame's client area is
  the iconic content.
- `m_bBitmapFlag` (`+0x15`) is `DWM_SIT_DISPLAYFRAME` of the bitmap (`m_fDisplayFrame` in `/src`): without it a
  bitmap is shown without the caption.
- `GetWindowRectForLivePreview`: `obj+0x130` is the window's `CWindowSnapshot`; with one, `obj` becomes the
  snapshot's record and the rect its `m_rcVisual`. `obj+0x40` / `+0x48` are the scaled client margins (left, top)
  and `+0x8C` / `+0x90` the DPI scale, so the app's offset (client coordinates) is converted to window coordinates.
- The destructor's "conditional heap free" is the record's title buffer (`m_pszTitle != m_szTitleInline`), i.e.
  the inlined `CWindowData` destructor (`FreeWindowData` in `/src`).
- `UpdateClientArea` reads the image height from an uninitialized stack slot when the image has no bitmap;
  `/src` uses 0. `/src` also guards an empty spinner strip (`LoadCentralImage`, `OnGlobalTimeUpdated`), a NULL
  timeline in `OnGlobalTimeUpdated`, and a NULL frame in `CleanupAnimationResources` (Initialize failing early).
- `LoadIconWithScaleDown` exists only in comctl32 v6: the original delay-loads comctl32 and dwm.exe's manifest
  selects v6; the host test executable carries the same manifest dependency.

## Re-implementation notes
- Layout is fixed at 0x78 bytes. CBaseObject occupies +0x00..+0x0F (the refcount at +0x08). `static_assert(sizeof(CWindowIconic) == 0x78)`.
- Clone CWindowData is 536 bytes; `static_assert(sizeof(CWindowData) == 536)` in the CWindowData header.
- Ordering that matters: in `Initialize` the top-level window is created before the canvas and client area, `RegisterIconicRepresentation` runs before the first `SetRepresentationType`, and the default bitmap is applied (`SetBitmap`) before `LoadCentralImage`. `Create`'s failure path must call `IconicRepresentationDestroyed` before `Release` so the registry drops its pointers.
- `UpdateSizeOrMargins` always uses `oldRc` / `oldMargins` captured before `UpdateCloneSize`. Changing this order changes which render calls fire.
- `DwmGetIdealIconicThumbnailSize` returns BOOL (1 success, 0 failure with the 200x200 default still written). The registry uses the nonzero result to decide whether to post `WM_DWMSENDICONICTHUMBNAIL`.
- Resolved from the disassembly: the bitmap height in `UpdateClientArea` (high DWORD of the packed SIZE), and the guards of `OnColorizationUpdated` / `OnAlphaUpdated`, which are the bool argument (`dl` -> `r10b` / `r9b`). `OnSettingsUpdated`'s bool is not used in the body.

## Open questions
None open.

Resolved:
- ~~Vtable size~~ resolved: slot 1 (0x7FF72FE49B8) is zero; `CWindowIconic` has one virtual (the deleting destructor).
- ~~`+0x70` (clone)~~ resolved: it is `CWindowData::m_hClientNode`, set to the handle of the iconic's own `CClientArea` visual resource, so code that draws a window's client node (`CClientArea`, thumbnails) shows the iconic content for the clone.
- ~~`GetWindowRectForLivePreview` fields~~ resolved: `registry+0x68` is the live-preview offset (written by `CIconicBitmapRegistry::LivePreviewBitmapReceived`), and on `obj` (the source, its MDI owner or the snapshot's data) `+0x40/+0x48` are `m_margClientScaled.left/top` and `+0x8C/+0x90` `m_scaleX/Y` (`CWindowData.md`). The app's offset is in client coordinates, so it is scaled by the DPI factor and shifted by the frame width.
- ~~Timeline range~~ resolved: `SetRepresentationType` sets the timeline `+0x2C` (delta) from `[this+0x38]`, the frame count after `CopyAndAddRef` (18), so the timeline runs 0..18 and `LoadCentralImage` clamps to 17.
- ~~Bitmap height and insets~~ resolved: the bitmap height is the high DWORD of the QWORD at bitmap+0x18 (`mov r9d, [rsp+arg_10+4]`), and both insets are `(W - size)/2` with C truncation (`cdq`/`sub`/`sar 1`).
- ~~Source `+0x1D2 & 0x04`~~ resolved: `DWMWA_HAS_ICONIC_BITMAP` (`WD2_HAS_ICONIC_BITMAP`). An MDI child that supplies its own iconic bitmaps is shown in the place of its MDI frame, so `GetWindowRectForLivePreview` and `WasMaximized` look at the owner (`CWindowData::GetMDIOwner`) only for those windows.
