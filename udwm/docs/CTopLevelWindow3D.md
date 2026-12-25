# CTopLevelWindow3D

**Base:** `CVisual` (→ `CBaseObject`) · **Implements:** `ISecondaryWindowRepresentationChangedListener` (second vtable at `+0xE0`) · **Size:** 0x138 bytes (312) (from `CWindowList::ShowHide`, `CWindowList.c:1857`: `AllocClear(312)`, then `CTopLevelWindow3D::CTopLevelWindow3D`, `CWindowList.c:1861`); OpenDWM's is 0x150 (`m_pPlay` at `+0x138`, `m_rgpGutters` at `+0x140`, PORT10)
**Source:** `../shared/dll/udwm/export/classes/CTopLevelWindow3D.c` (26 functions). Vtables: primary `CTopLevelWindow3D::vftable{for CVisual}` @ `0x7FF72FE30E0`; listener `{for ISecondaryWindowRepresentationChangedListener}` @ `0x7FF72FE3238`.

## Purpose
The 3D scene wrapper that a top-level window uses while it is shown, hidden, minimised, restored or destroyed with an animation (the Aero minimise/restore/close transitions). The visual sits on the desktop root directly above the window's own `CTopLevelWindow` visual (`OnZOrderUpdated`). While an animation runs, the real window visual is hidden, and this visual draws the window's content as a `CSecondaryWindowRepresentation` (SWR) inside a perspective scene: a camera resource, a scene resource, and a per-frame 3D transform (rotation, translation, scale, opacity) computed from a `CTimelineBase` progress value. When the animation finishes, `StopAnimation` removes the scene and shows the real window again.

It is created by `CWindowList::ShowHide` (`CWindowList.c:1857`); the window's `CWindowData` holds it at qword index 37 (`+0x128`) (read at `CWindowList.c:1808`). Its lifetime is the window's: the ctor runs on creation, `~CTopLevelWindow3D` runs `ReleaseSceneObjects` and `StopAnimation`.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 .. +0xE0 | | `CVisual` base | see `CVisual.md`. Dirty bits used: 0x80 (validate SWR), 0x1000 (animation/scene step). |
| +0xE0 | `void*` | listener vptr | `ISecondaryWindowRepresentationChangedListener` vtable @ `0x7FF72FE3238`. The listener methods recover `this` with `this - 0xE0`. |
| +0xE8 | `BYTE` | m_fWindowMinimized | cached `(CWindowData.style & WS_MINIMIZE) != 0`. Updated by `OnWindowStyleUpdated`; `OnOffsetUpdated` runs only when this is 0. (Name is a guess from WS_MINIMIZE.) |
| +0xE9 | `BYTE` | m_fSceneDirty | set by `OnWindowSizeUpdated` (listener), `OnOffsetUpdated`, `ShowWindow`/`OnWindowStyleUpdated` paths; cleared at the end of a successful `UpdateScene3D`. Controls whether the camera and scene resources are re-sent. |
| +0xEC | `int` | m_offsetX | copy of `CWindowData` `+0x30` (set in `OnOffsetUpdated`); added to the SWR's relative rect. |
| +0xF0 | `int` | m_offsetY | copy of `CWindowData` `+0x34`. |
| +0xF4 | `RECT` | m_rcMinimize | the window's minimise rectangle in screen space (`GetWindowMinimizeRect`), zeroed by `StartAnimation`. Empty rect selects the fallback paths. |
| +0x108 | `CWindowData*` | m_pWindowData | the window being animated (not refcounted here). `CWindowData +0x28` = HWND; `+0x64` = style (dword); `+0x120` = `CTopLevelWindow*`; `+0x1D0`/`+0x1D3` = state bytes. |
| +0x110 | `CResource*` | m_pSceneRes | scene resource, MIL type `1`; created in `UpdateScene3DResource`; released by `ReleaseSceneObjects`. |
| +0x118 | `CResource*` | m_pCameraRes | camera resource, MIL type `3`; created in `UpdateCameraResource`; released by `ReleaseSceneObjects`. |
| +0x120 | `CSecondaryWindowRepresentation*` | m_pSWR | SWR of the window (created in `UpdateScene3D` with flags `0xB8`); released by `ReleaseSceneObjects`. |
| +0x128 | `CTimelineBase*` | m_pTimeline | animation timeline (56-byte object, vtable is the folded `CTimeline<unsigned int>::vftable` name); NULL when no animation. Released by `StopAnimation`. |
| +0x130 | `DWORD` | m_animType | animation type: 1 = show, 2 = minimise, 3 = restore, 4 = destroy (sprite); 0 = none. Read via `*((DWORD*)this+76)`. OpenDWM adds 5, a transition (PORT10, below). |
| +0x140 | `CImage*[2]` | m_rgpGutters | **OpenDWM (PORT10), not in the original**: #144's gutter beside a playing window, left and right; children of this visual, held by its collection ("PORT10: transitions", Gutters) |
| +0x138 | `TransitionPlay*` | m_pPlay | **OpenDWM (PORT10), not in the original**: type 5's play (`CTransitionScheduler.md`), from `WPF::g_pProcessHeap`, freed by `StopAnimation`; NULL while the window is held, or with another type. The original ends here (sizeof 0x138); OpenDWM's is 0x140. |

Decompiler index forms: `this+28` (qword) = +0xE0 listener; `this+29` = +0xE8; `this+33` = +0x108 (window data); `this+34/35/36` = +0x110/+0x118/+0x120; `this+37` = +0x128 (timeline); `this+59/60` = +0xEC/+0xF0 (dword); `this+76` = +0x130 (dword); byte `this+232/233` = +0xE8/+0xE9; `this+244` (bytes) = +0xF4 (RECT).

## Vtable
Primary (`{for CVisual}`) @ `0x7FF72FE30E0`:
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF72FBB598` | scalar deleting dtor (`~CTopLevelWindow3D`) |
| 1 | +0x08 | `0x7FF72FB1208` | `virtual HRESULT Initialize(MIL_CHANNEL*)` |
| 3 | +0x18 | `0x7FF72FAB668` | `virtual HRESULT ValidateVisual()` |
| 5 | +0x28 | `0x7FF72FA7CA0` | `virtual HRESULT SetParent(CVisual*)` |
| 12 | +0x60 | `0x7FF72FAB730` | `virtual HRESULT OnGlobalTimeUpdated()` (sets dirty 0x1000) |
| others | | | inherited `CVisual` |

Listener (`{for ISecondaryWindowRepresentationChangedListener}`) @ `0x7FF72FE3238`:
| Slot | Address | Method |
|------|---------|--------|
| 0 | `0x7FF72FAB650` | `virtual void OnSWRInvalidated(const SWR*)` (sets dirty 0x80 on the visual; code is COMDAT-shared with `CThumbnailVisual`'s listener slot 0) |
| 1 | `0x7FF72FAEED4` | `virtual void OnSizeChanged(const SWR*)` → `OnWindowSizeUpdated` |
| 2 | `0x7FF72FBC3D0` | `OnRootVisualChanged` — COMDAT-folded no-op (same body as `CVisual::OnMouseLeave`); this class does nothing on root change |

## Dirty-flag and state model
- `0x1000` (`ValidateVisual`): the animation/scene step. Cleared at the end of that branch.
- `0x80` (`ValidateVisual`): validate the SWR (`CSecondaryWindowRepresentation::Validate`), cleared on success.
- `m_fSceneDirty` (+0xE9): forces `UpdateCameraResource`/`UpdateScene3DResource` to resend.
- Per-frame drive: `OnGlobalTimeUpdated` (desktop global-time notification, registered in `StartAnimation`) sets 0x1000 every frame while an animation runs.

## Methods

### `CTopLevelWindow3D::CTopLevelWindow3D()` — 0x7FF72FB11D0 (ctor)
`CVisual::CVisual(this)`; `vptr = {for CVisual} vftable`; `this+0xE0 = listener vftable`.

### `virtual CTopLevelWindow3D::~CTopLevelWindow3D()` — 0x7FF72FBB5D8
Sets both vptrs; `ReleaseSceneObjects()`; `StopAnimation()`; `CVisual::~CVisual(this)`.

### `virtual HRESULT CTopLevelWindow3D::Initialize(MIL_CHANNEL* const)` — 0x7FF72FB1208 (vt[1])
`CVisual::Initialize(this, channel)` (error 0x36), then `DisableTrilinearFiltering()`, `DisableAnisotropicFiltering()`, `DisablePrefiltering()` — render-option bits `0x2|0x40|0x1` (see CVisual).

### `virtual HRESULT CTopLevelWindow3D::SetParent(CVisual* p)` — 0x7FF72FA7CA0 (vt[5])
`CVisual::SetParent(this, p)` (error 0x420). If the new parent is NULL (detach), `StopAnimation()` (error 0x425). (The decompiler lost the test variable; the detach-to-stop behaviour is inferred from the surrounding code.)

### `virtual HRESULT CTopLevelWindow3D::ValidateVisual()` — 0x7FF72FAB668 (vt[3])
```c
if (flags & 0x1000) {
  tl = m_pTimeline;
  if (!tl || tl->IsFinished()) {
    hr = StopAnimation(); if (hr<0) { MIL(0x182); return hr; }         // animation over
  } else {
    hr = CTopLevelWindow::ShowWindow(m_pWindowData->topLevel /*+0x120*/, 0); if (hr<0) MIL(0x172)...   // hide the real window
    hr = UpdateScene3D();                                               // MIL(0x174)
    if (instructionCount == 0) {                                        // +0xD8 == 0
      hr = CDrawScene3DInstruction::Create(m_pSceneRes, &inst);          // MIL(0x179)
      hr = AddInstruction(this, inst);                                   // MIL(0x17B)
      Release(inst);
    }
  }
  flags &= ~0x1000;
}
hr = CVisual::ValidateVisual(this); if (hr<0) { MIL(0x189); return hr; }
if (flags & 0x80) {
  if (m_pSWR) { hr = CSecondaryWindowRepresentation::Validate(m_pSWR); if (hr<0) { MIL(0x192); return hr; } }
  flags &= ~0x80;
}
return hr;
```

### `virtual HRESULT CTopLevelWindow3D::OnGlobalTimeUpdated()` — 0x7FF72FAB730 (vt[12])
`SetDirtyFlags(0x1000)`; return 0.

### `void CTopLevelWindow3D::OnSWRInvalidated(const SWR*)` — 0x7FF72FAB650 (listener[0])
`CVisual::SetDirtyFlags(this-0xE0, 0x80)`.

### `void CTopLevelWindow3D::OnSizeChanged(const SWR*)` — 0x7FF72FAEED4 (listener[1])
`OnWindowSizeUpdated(this-0xE0)`.

### `void CTopLevelWindow3D::OnWindowSizeUpdated()` — 0x7FF72FAEEE4
`m_fSceneDirty = 1`.

### `HRESULT CTopLevelWindow3D::OnWindowStyleUpdated()` — 0x7FF72FA1F64
```c
v3 = (window.style & 0x20000000) != 0;                   // WS_MINIMIZE
if (m_fWindowMinimized != v3) {
  m_fWindowMinimized = v3;
  if (ShouldShowTransition()) {
    if (m_fWindowMinimized) {                             // now minimised
      if ((char)window.+0x1D0 >= 0) StartAnimation(2 /*minimise*/, DURATION, mode 0);   // error 0x13A
    } else if (window.+0x1D3 & 0x40) {                    // restore without animation flag
      CTopLevelWindow::ShowWindow(window.topLevel, 1);   window.+0x1D3 &= ~0x40;          // error 0x141
    } else {
      StartAnimation(3 /*restore*/, DURATION, mode 3);                                  // error 0x147
    }
    OnZOrderUpdated(true);                                                              // error 0x14E
  } else if (desktop.+0x2A8 ->+0xE4 == 0) {                 // no animation-suppression count
    lp = desktop.livePreview (+0x2C8);
    if (!lp.+0xE0 || !window || !CLivePreview::_IsInLivePreview(lp, window))
      CTopLevelWindow::ShowWindow(window.topLevel, 1);                                   // error 0x155
  }
}
```
DURATION is the double constant at `.data` `0x7FF72FEA1F8` = `0.25` (read with `tools/peek.py`). It is used for the show, minimise and restore animations; destroy uses the literal `0.166`.
Called by `CWindowList`'s style-change handler (see open question 1).

### `bool CTopLevelWindow3D::ShouldShowTransition()` — 0x7FF72FA3338 (private)
Returns TRUE only if all of these hold (checked in this order; any failure returns FALSE):
1. `window.+0x1D0 & 0x20` == 0 and `& 0x40` == 0.
2. `desktop.+0x318 (dword 198) & 0x10` == 0 (animations not disabled).
3. `(window.style & 0xC00000) == 0xC00000` (WS_CAPTION present).
4. `(char)window.+0x68 >= 0`.
5. `window.+0x1D0 & 1` != 0 (window is shown / eligible).
6. `desktop.+0x1A` (byte) != 0 (animations enabled).
7. `desktop.+0x1C (count of running animations) < desktop.+0x378 (threshold)`, or else `m_pTimeline` exists and is not finished.
8. `desktop.+0x2A8 ->+0xE4` == 0.
9. Not (live preview active `desktop.+0x2C8 ->+0xE0` and `IsInLivePreview(lp, window)`).
10. `CDesktopManager::IsFeatureEnabled(2)` is TRUE.

### `HRESULT CTopLevelWindow3D::OnZOrderUpdated(bool force)` — 0x7FF72FA3620
If `force` or `m_animType` ∈ {1, 3, 4}: `top = window.topLevel (+0x120)`; if `top->m_pParent != NULL`: `VisualCollection::InsertRelative(&desktopRoot->m_children, this, ref = top, after = 1, notify = 1)` (error 0x118). Net effect: the 3D visual is inserted directly above the window's own visual in the desktop root's child list.

### `HRESULT CTopLevelWindow3D::ShowWindow(bool show, bool useTransition)` — 0x7FF72FAF644
- `show == TRUE`: if `useTransition && ShouldShowTransition()`: `CTopLevelWindow::ShowWindow(top, 0)` (error 0x7B); `StartAnimation(1 /*show*/, DURATION, mode 1)` (error 0x7D); `OnZOrderUpdated(false)` (error 0x7F). Else if `m_pTimeline == NULL`: unless `lp.+0xE0 && window && IsInLivePreview(lp, window)`, `CTopLevelWindow::ShowWindow(top, 1)` (error 0x85).
- `show == FALSE`: if `m_pTimeline == NULL || m_animType != 2`: `StopAnimation()` (error 0x92), then `CTopLevelWindow::ShowWindow(top, 0)` (error 0x94). (While a minimise animation runs, a hide request is ignored.)
- OpenDWM (PORT10): a cloaked window (`CWindowData+0x1D4 & 0x20`) takes the `show == FALSE` path, as 10240's
  (`0x180027A80`), and `ShouldShowTransition` returns FALSE for it (10240 `0x180027BB4`).

### `HRESULT CTopLevelWindow3D::BeginDestroySprite(bool* outNeedsDestroy)` — 0x7FF72FBAF70
Default `*out = true`. If `ShouldShowTransition()` and `window.style & 0x20000000 == 0` (not minimised): if `m_pTimeline == NULL || m_animType != 2`: `CTopLevelWindow::ShowWindow(top, 0)` (error 0xB7); `StartAnimation(4 /*destroy*/, 0.166, mode 2)` (error 0xB9); `OnZOrderUpdated(false)` (error 0xBB). Then `*out = false`. (The transition is started only when the window is not minimised; when it is, `*out` stays true and the caller destroys the sprite immediately.)

### `HRESULT CTopLevelWindow3D::StartAnimation(int type, double duration, int mode)` — 0x7FF72FAEC00
If the desktop's animation-disable bit (`desktop.+0x318 & 0x10`) is clear:
1. Trace `UdwmAnimation_Start` (ETW template, args: type, window handle at `window+0x28`), only when the provider is enabled.
2. `window.+0x1D3 &= ~0x40`.
3. If no timeline: `CTimelineBase(duration)` in a 56-byte block (AllocClear vt+0x10); `+0x28 = 0`; `+0x30 = mode`; `+0x2C = 1.0f`; vtable set; store in `m_pTimeline`. Then if `RegisterForGlobalTimeChangeNotification(this) >= 0`: `desktop.+0x1C++`. Else (timeline exists): `CTimelineBase::Restart(timeline, duration)`.
4. `SetHighSchedulerPriority(true)`.
5. `m_animType = type`; `memset(m_rcMinimize, 0, 16)`.
6. If type is 2 or 3: `GetWindowMinimizeRect(window.hwnd, &m_rcMinimize)`. If the rect is empty: if `type != 2` → `StopAnimation()` and return; else `m_animType = 4`.
7. `SetDirtyFlags(0x1000)`.
Returns S_OK; allocation failure → `E_OUTOFMEMORY` (line 0x3AA).

### `HRESULT CTopLevelWindow3D::StopAnimation()` — 0x7FF72FA33A0
1. If a timeline exists: trace `UdwmAnimation_Stop` (type, hwnd); release and null it; if `UnregisterForGlobalTimeChangeNotification(this)` → `desktop.+0x1C--`; `m_animType = 0`; `SetHighSchedulerPriority(false)`.
2. `ClearInstructions()` (error 0x3F5, return).
3. `ReleaseSceneObjects()`; `CVisual::SetOpacity(this, 1.0)`.
4. If `window.+0x1D0 & 4` (sprite): `CWindowList::QueueDestroySprite(desktop.windowList (+0x2A0), window)` (error 0x40A).
5. Else: `v = window.+0x1D0 & 1`; if `!v || !(lp.+0xE0 && window && IsInLivePreview(lp, window))`: `CTopLevelWindow::ShowWindow(top, v)` (error 0x405).

### `void CTopLevelWindow3D::ReleaseSceneObjects()` — 0x7FF72FA3430
Release and null `m_pSceneRes` (+0x110), `m_pCameraRes` (+0x118), `m_pSWR` (+0x120).

### `static void CTopLevelWindow3D::SetHighSchedulerPriority(bool)` — 0x7FF72FAAEDC
If `desktop.+0x28 (dword 10) == 2`: `MilResource_SendCommand({8, 1, flag}, 12, desktop.channel (+0x20))` (error 0x386). Opcode 8 is `MILCMD_PARTITION_SETTUNINGSCHEME` (dwmcore `Partition_SetTuningScheme`): `{8, scheme = 1, enable}`. The second DWORD is a tuning-scheme value (dwmcore accepts < 3), not a handle. Sent directly (not via `CResource`), and only when `desk+0x28` (the channel's marshal type) is 2.

### `void CTopLevelWindow3D::OnOffsetUpdated()` — 0x7FF72FB0428
If `m_fWindowMinimized == 0`: `m_offsetX = window.+0x30`; `m_offsetY = window.+0x34`; `m_fSceneDirty = 1`.

### `void CTopLevelWindow3D::GetCurrentMinRect(float progress, MilPointAndSizeF* outRect, MilPoint2D* outDelta)` — 0x7FF72FABCA0
1. `rc = SWR.GetRelativeWindowRect()` (`this+0x120`).
2. `outRect = (rc.left + m_offsetX, rc.top + m_offsetY, max(0, rc.right-rc.left), max(0, rc.bottom-rc.top))` as floats.
3. If `progress == 0` or `IsRectEmpty(m_rcMinimize)`: `outDelta = (0,0)`.
4. Else `GetFinalMinRect(&m_rcMinimize, outRect.h / outRect.w, &tmp)`, then with `p = progress`: `outDelta.X = outRect.x*(1-p) + tmp.x*p - outRect.x`, `outDelta.Y` likewise on y; `outRect.w = outRect.w*(1-p) + tmp.w*p`; `outRect.h = outRect.h*(1-p) + tmp.h*p`. (The outRect position is not changed; only the delta is returned.)

### `static void CTopLevelWindow3D::GetFinalMinRect(const RECT* r, float aspect, MilPointAndSizeF* out)` — 0x7FF72FB4614
`w = max(0, r->right - r->left)`; `ww = w * desktop.float[220] (+0x370)`; `out.w = ww`; `out.h = ww * aspect`; `out.x = r->left + ww * desktop.float[221] (+0x374)`; `out.y = r->top - out.h`.
Also called from `Flip3DWindow.c:130`.

### `HRESULT CTopLevelWindow3D::UpdateCameraResource(MIL_CHANNEL* const)` — 0x7FF72FABEC0
1. If `m_pCameraRes == NULL`: `CResource::Create(3, channel, &m_pCameraRes)` (error 0x1CB); force = true.
2. If `m_fSceneDirty || force`: build a 140-byte message (0x8C) `{123, h, view (64 bytes), projection (64 bytes), 4 zero bytes}`:
   - `view = LookAtRH(eye=(0,0,1), target=(0,0,0), up=(0,1,0))`.
   - `proj = PerspectiveRH(w=1.0, h=1.0, near=1.0, far=1000000.0)`.
   - `rc = SWR.GetRelativeWindowRect()`; `w = max(0,…)`, `h = max(0,…)`.
   - `T = Translate(-(rc.left + m_offsetX) - w/2, -(rc.top + m_offsetY) - h/2, -0.0099999998)`.
   - **`/src` (BUG FIX, `udwm.md` §16.22):** `proj = PerspectiveRH(0.5, 0.5, 0.5, 1000000.0)` and `T`'s z is 0. The
     original's window rests 0.01 behind a near plane at distance 1, so the 3D copy is drawn at 1/1.01 of its size; ours
     maps the window at rest to its exact size, 0.5 behind the near plane.
   - If `w > 0 && h > 0`: `T = T × Scale(1.0f/w, -1.0f/h, 1.0f)` (confirmed in the asm, 0x7FF72FAC034: `D2DMatrixMultiply(T, T, S)`, where D3DX order `out = a × b` means the translate is applied first).
   - `view = view × T` (`D2DMatrixMultiply(view, view, T)`).
   - `CResource::Send(m_pCameraRes, msg, 0x8C)` (error 0x215).

### `HRESULT CTopLevelWindow3D::UpdateScene3D()` — 0x7FF72FAC3DC
`m_fSceneDirty = 1`. If `m_pSWR == NULL`: `CSecondaryWindowRepresentation::Create(0xB8, listener = this+0xE0, window = m_pWindowData, &m_pSWR)` (error 0x1AF). Then `UpdateCameraResource(channel)` (0x1B2), `UpdateScene3DResource(channel)` (0x1B4), `UpdateAnimatedResources()` (0x1B6); on success `m_fSceneDirty = 0`. `channel = this->m_pChannel` (`*(this+0x10)+0x10`). (The out-pointer of `SWR::Create` is elided by the decompiler; `+0x120` is inferred.)

### `HRESULT CTopLevelWindow3D::UpdateScene3DResource(MIL_CHANNEL* const)` — 0x7FF72FAC630
1. If `m_pSceneRes == NULL`: `CResource::Create(1, channel, &m_pSceneRes)` (error 0x229); force = true.
2. If `m_fSceneDirty || force`: build a 52-byte message (0x34) `{122, h, x (double), y (double), w (double), h (double), modelHandle (int), cameraHandle (int), 0 (int)}`:
   - `rc = SWR.GetRelativeWindowRect()`; `x = rc.left + m_offsetX`, `y = rc.top + m_offsetY`; `w, h` clamped ≥ 0.
   - If `m_animType` is 2 or 3: `c = timeline progress` (`1 - c` when type 3); `GetCurrentMinRect(c, 0, &delta)`; `x += delta.X`, `y += delta.Y`.
   - `GetModel3D(m_pSWR, &model)` (error 0x24D); `modelHandle = model->+0x18`; `cameraHandle = m_pCameraRes->+0x18`.
   - `CResource::Send(m_pSceneRes, msg, 0x34)` (error 0x250); release `model`.
Note: the decompiler's `(double)` packing of the two int results into `double`-typed slots was reconstructed from the stores; re-verify the exact `x,y` float/double types in IDA.

### `HRESULT CTopLevelWindow3D::UpdateAnimatedResources()` — 0x7FF72FAC470
Let `cv` = `timeline->GetCurrentValue()` (`CTimeline<float>::GetCurrentValue`, or 0 when there is no timeline). Initial values: `pos = (0,0.5f,0)` (int/float mix), `rot = 0`, `offset = 0`, `progress = 0`, `opacity = 1.0`.
- **type 1 (show):** `rot.x = (1-cv)*-5.0`, `offset.y = (1-cv)*-0.017`, `offset.z = (1-cv)*-0.1`, `opacity = cv`.
- **type 2 (minimise) and 3 (restore):** `c = (type==2) ? 1-cv : cv`, `progress = 1-c`; `pos = (desktop float/int [213], [214], [215])` (at desktop +0x354/+0x358/+0x35C); `opacity = c * desktop[216] (+0x360)`; `rot = ((1-c)*desktop[217] (+0x364), (1-c)*desktop[218] (+0x368), (1-c)*desktop[219] (+0x36C))`.
- **type 4 (destroy):** `rot = (cv*5.0, cv*2.0, 0)`, `pos.y = ms_opacityGlassSheet (1.0f)`, `opacity = 1-cv`.
Then `CreateTransformMatrix(this, &M, &pos, &rot, &offset, progress)`; `SWR::SetTransform3D(m_pSWR, &M)` (error 0x2AE); `SWR::SetOpacity(m_pSWR, opacity)` (error 0x2AF).

### `void CTopLevelWindow3D::CreateTransformMatrix(D2DMatrix* M, const MilPoint3F* pos, const MilPoint3F* rot, const MilPoint3F* offset, float progress)` — 0x7FF72FAC804
```c
M  = Translate(-pos.x, -pos.y, -pos.z);
M  = M * RotationYawPitchRoll(rot.y*pi/180, rot.x*pi/180, rot.z*pi/180);   // yaw, pitch, roll (degrees)
M  = M * Translate(pos.x + offset.x, pos.y + offset.y, pos.z + offset.z);
GetCurrentMinRect(progress, &r, NULL);                                   // r = (x, y, w, h)
M  = M * Scale(r.w, r.h, 1.0);
M  = M * Translate(r.x, r.y, 0.0);
```
Constant `0.017453292` = pi/180.

### `HRESULT CTopLevelWindow3D::StartAnimation` — see above (0x7FF72FAEC00).

### `void CTopLevelWindow3D::ShowWindow` — see above (0x7FF72FAF644).

## Constants, strings, registry values, messages
- Animation types: 1 show, 2 minimise, 3 restore, 4 destroy (`m_animType`, +0x130); OpenDWM's 5, a transition.
- Window flags: `WS_MINIMIZE` 0x20000000, `WS_CAPTION` 0xC00000 (tests on the window style at `CWindowData+0x64`).
- `CWindowData` state bytes: `+0x1D0` bit 0x01 shown, bit 0x04 sprite, bit 0x20/0x40 transition suppression, bit 0x80 sign tested; `+0x1D3` bit 0x40 "show pending".
- Desktop fields used: `+0x20` MIL channel; `+0x28` scheduler mode (2 = high priority); `+0x1A` animations enabled; `+0x1C` running-animation count; `+0x2A0` CWindowList; `+0x2A8 ->+0xE4` animation-suppression count; `+0x2C8` CLivePreview; `+0x318` flags (0x10 = animations disabled); `+0x378` animation threshold; floats `+0x354..+0x36C` and `+0x370/+0x374` (scale constants for the transform and min rect).
- Opcodes sent by this class: `8` (`PARTITION_SETTUNINGSCHEME {8, 1, enable}`, direct send), `122` (0x7A, scene update, 52 bytes), `123` (0x7B, camera matrices, 140 bytes).
- MIL resource types: `1` (scene), `3` (camera).
- Constants: `-5.0`, `-0.017`, `-0.1`, `2.0`, `5.0`, `-0.0099999998`, `1000000.0`, `1.0` (fov/aspect/near), `0.166` (destroy duration), `0.017453292` (deg→rad), `DURATION` (`.data` 0x7FF72FEA1F8 = 0.25 double).
- ETW template events: `UdwmAnimation_Start`, `UdwmAnimation_Stop` (provider `Microsoft_Windows_Dwm_UdwmHandle`).
- Error lines as cited.

## PORT10: transitions (type 5)

Not in the original: 10240's transition storyboards (`CTransitionScheduler.md`) drawn with Windows 7's machinery. Type 5
draws the window through the scene, as the show and close animations do, its own visual hidden:
- **`HoldTransition()`**: a window a storyboard set up tracks has changed (shown, hidden, moved, or destroyed). Its own
  visual is hidden and, unless type 5 already runs, `StartAnimation(5, c_holdLimit = 1 s, 0)` starts with `m_pPlay`
  NULL: the scene draws the window at its begin rectangle and opacity (`CTransitionScheduler::GetHoldFrame`). The
  scheduler's 200 ms timeout ends a hold first.
- **`PlayTransition(pPlay)`**: the storyboard ended. The play replaces the hold (taking ownership), and the timeline
  restarts for `CTransitionScheduler::GetDuration`.
- **`ReleaseTransition()`**: `StopAnimation()`, the window shows its state.
- **`PrepareTransitionSnapshot()`**: the scheduler has just taken an exit's snapshot. The SWR is created if needed, its
  model group (`GetModel3D`) and its parts (`Validate`) are built now, so the snapshot's images get their snapshot
  command in the tag's own batch (`CSecondaryWindowRepresentation.md`, "Transition snapshots"). Trace ids
  `0x4F06`-`0x4F08`.
- **`GetTransitionFrame`**: the hold frame, or `CTransitionScheduler::Evaluate` at the timeline's offset.
  `UpdateScene3DResource` places the viewport at the frame's corner plus the SWR's relative rectangle, scaled about the
  frame's origin (a fraction of `m_rcVisual`'s size; the scale is at least 0.0001); `UpdateAnimatedResources` sets
  the frame's opacity.
- **Hooks:** `ShowWindow` holds instead when the window is in a transition or tracked; `BeginDestroySprite` holds a
  tracked window too and defers the destroy while a transition runs (`StopAnimation` queues it at the end, as for
  type 4); `OnOffsetUpdated` holds a tracked window that moves; `OnZOrderUpdated` treats type 5 as an animation.
- **`StopAnimation`** frees `m_pPlay`, and after type 5 drops the snapshot an exit target took
  (`CTransitionScheduler::ReleaseSnapshot`) unless a storyboard still holds the window. It also removes the gutters.
- **Gutters** (`m_rgpGutters`, OpenDWM 1.5, #144): `UpdateAnimatedResources` calls `UpdateTransitionGutters(frame)`
  in type 5. With a play whose `gutter` flags are set and the scheduler's gutter bitmap, one `CImage` child per side
  (left `0x10000`, right `0x8000`) shows the bitmap as high as the window's frame rectangle (`m_rcVisual`'s height times
  the frame's scale) and `MulDiv(bitmap cx, height, bitmap cy)` wide, against that rectangle's left or right edge, with
  the frame's opacity (10240's `CreateGutterAnimationComponentsForRect` `0x18008C4D4`). Without them the children go
  (`ReleaseTransitionGutters`; the collection releases each). Trace ids `0x4F09` to `0x4F0D`.
- Tests: `tests/TransitionTests.cpp`.

## Relationships
- Created by `CWindowList::ShowHide` (`CWindowList.c:1857/1861`) with the window's `CTopLevelWindow` already set up (`SetWindowData` at `CWindowList.c:1852`); the 3D visual is stored in the window's data at qword 37 (`CWindowList.c:1808` reads it back).
- Inserted into the desktop root's child list by `OnZOrderUpdated` (`CDesktopManager+0x60` root visual).
- Holds a `CSecondaryWindowRepresentation` (listener at `+0xE0`) and a `CTimelineBase` (see `CTimelineBase.md`).
- Calls `CTopLevelWindow::ShowWindow(top, bool)` to hide/show the real window, `CWindowList::QueueDestroySprite`, `CLivePreview::_IsInLivePreview`, `CDesktopManager::{Register,Unregister}ForGlobalTimeChangeNotification`, `CDesktopManager::IsFeatureEnabled`.
- `CTopLevelWindow3D::GetFinalMinRect` is also called from `Flip3DWindow.c:130`.
- Other visuals in the same group: `CThumbnailVisual` (also a listener of an SWR), `CTopLevelMesh2DVisual` (the window's frame mesh, reached through `CTopLevelWindow+0xF8`).

## Layer 6 findings (re-implementation, `src/CTopLevelWindow3D.cpp`)
These correct the text above.
- `desk+0x318 & 0x10` is `DWM_PREF_STARTUP_IN_PROGRESS` (udwm's own bit, set during startup and redirection
  shutdown), not "animations disabled": no transition starts then.
- `desk+0x1C` is `m_cWindowTransitions` (the running transitions, at most `+0x378`).
- `(char)window.+0x68 < 0` is `WS_EX_TOOLWINDOW` (bit 0x80 of the extended style): tool windows get no transition.
- `window.+0x1D3 & 0x40` is set by `CWindowList::PostActivateLivePreview` on a minimized window that Aero Peek is
  about to restore (`WD3_SKIP_RESTORE_TRANSITION` in `/src`): it is restored without the animation.
- `window.+0x1D0 & 0x80` (the minimize test) is `WD0_GHOST`: a hung window is not animated.
- The timeline is a `CTimeline<float>` from 0 to 1 (the vtable name is folded). Easing per animation: show 1
  (sqrt), minimize 0 (linear), restore 3, close 2 (quadratic).
- `MILCMD_SCENE3D` (122, 0x34 bytes): `+0x08` MilPointAndSizeD viewport, `+0x28` hModel, `+0x2C` hCamera, `+0x30`
  a third handle udwm never sets. `MILCMD_MATRIXCAMERA` (123, 0x8C): `+0x08` view matrix, `+0x48` projection
  matrix, `+0x88` a handle udwm never sets (names from dwmcore's `ProcessUpdate`, guesses).
- `ValidateVisual` leaks the Scene3D instruction when `AddInstruction` fails; `/src` releases it.
- The open question 1 caller: `CWindowList` calls `OnWindowStyleUpdated` from its style-change handler.
- Host test `CTopLevelWindow3D_Transitions` (show, minimize toward a fake taskbar button, restore, the fallbacks,
  close). On the Windows 7 VM the minimize, restore and close transitions captured at 20 ms steps match the
  original's frames.

## Re-implementation notes
- Keep `this-0xE0` back-casts for the listener; the listener vtable must be the second base subobject.
- `GetCurrentMinRect` and `GetFinalMinRect` form the minimise target; the progress lerp only changes the size and the returned delta, not the position (check the original: the position is re-applied through `CreateTransformMatrix`'s translation).
- Order inside `StartAnimation` matters: the minimise rectangle is fetched after the timeline is created, and a failed rect fetch with type 2 changes the type to 4.
- `ShowWindow` and `StopAnimation` interact: stopping shows the real window again unless the live-preview check says it is in the live-preview set (and the sprite path bypasses this).
- The camera matrix is 2×64-byte matrices followed by four zero bytes; keep the 0x8C size.
- Animation constants are float literals in the binary; take them from the DLL, not from this document.

## Open questions
None open.

Resolved:
1. ~~`OnWindowStyleUpdated`'s caller~~ resolved: `CWindowList`'s style-change handler.
2. ~~`CreateTransformMatrix` rotation order~~ confirmed (asm 0x7FF72FAC846): `YawPitchRoll(yaw = rot.y·k, pitch = rot.x·k, roll = rot.z·k)` with `k = 0.017453292` (π/180); the method description is correct.
3. ~~`UpdateCameraResource` scale~~ confirmed: `Scale(1/w, -1/h, 1)`, applied after the translate (see the method).
4. ~~Desktop float block types~~ resolved: all are `float` (every access is `movss`, 0x7FF72FB44DA..). The values come from the `CDesktopManager` ctor: `+0x354..+0x35C` = (0, 1, 0), the rotation pivot in normalized window coordinates; `+0x360` = 0.85, the opacity factor (`opacity = c·0.85`); `+0x364..+0x36C` = (5, 8, −4) degrees, the rotation at the start of the minimize (`rot = (1−c)·(5, 8, −4)`); `+0x370` = 0.6 and `+0x374` = 0.3, used by `GetFinalMinRect` (`w = max(0, rc.w)·0.6`, `h = w·aspect`, `x = rc.left + w·0.3`, `y = rc.top − h`); `+0x378` = 10 (int, see 6).
5. ~~`SetParent` detach test~~ confirmed (asm 0x7FF72FA7CB5): after `CVisual::SetParent` succeeds, `if (parent == NULL) StopAnimation()`. `rdx` survives the base call (LTCG).
6. ~~`ShouldShowTransition` condition 7~~ confirmed (asm 0x7FF72FA7B7A): `desk+0x1C` (running window-animation count) must be below `desk+0x378` (= 10). So at most 10 window transitions run at once; further windows show or hide instantly.
