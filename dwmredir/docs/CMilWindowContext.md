# CMilWindowContext

The shadow of one window (HWND), of one win32k sprite (HSPRITE), or of both. It is `IDwmWindow` to udwm. 149 functions in the original, the largest class, written across layers 5 to 9: this document grows with them. Section by layer, and `STUB (layer n)` in `src/CMilWindowContext.cpp` marks what is still to come. Layer 6 added sprite content, clips, the channel getters and the DX tree as far as a bound swap chain reaches it. Layer 7 added the
shared surface ring's window side, layer 8 the other DX paths: blt updates, hosting, present parameters, timing, frame durations and
logical surfaces.

## Bases and object

456 bytes, from `WPF::g_pProcessHeap`, zeroed. `IDwmWindow` at `+0` (vtable `0x7FF71997710`, 40 slots), `CMILRefCountBase` at `+8` (vtable `0x7FF71997850`), count at `+0x10`. `Create` returns it with one reference. The manager's tables hold one each, the parent's child array one.

## Fields

Every offset here has a `static_assert` in `CMilWindowContextLayout`, or sits between two that do.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x18` | `DWORD` | `m_dwFlags` | Below |
| `+0x20` | pointer | `m_pParent` | No reference: the reference is the parent's array |
| `+0x28` | `DynArray` | `m_rgChildren` | Count at `+0x40`. A reference each |
| `+0x48` | `RECT` | `m_rcWindow` | |
| `+0x58` | `RECT` | `m_rcClient` | What was given, clipped to the window |
| `+0x68` | `MARGINS` | `m_marginsContent` | `rcContent` inside `rcWindow`, from `0x40000014`. Note `MARGINS` order: left, right, top, bottom |
| `+0x78` | `int` | `m_iBorderThickness` | |
| `+0x7C`, `+0x80`, `+0x84`, `+0x88` | `DWORD` | Style, ex style, class style, ex style 2 | Indices `GWL_STYLE`, `GWL_EXSTYLE`, `-26` (`GCL_STYLE`), `0xF0000000`. PORT10: ex style 2 is also set at creation from OpenDWM's ChildCreate `0x4F000023` (`SetCreateWindowAttributes`; 0 from Windows 7's `0x40000010`). udwm reads its `0x400000`, an immersive window |
| `+0x8C`, `+0x90`, `+0x94` | handle | GDI sprite bitmap, DX image, flip-model surface | `dwmredir.md` §6 |
| `+0x98`, `+0x9C` | `DXGI_FORMAT` | GDI surface format, DX format | |
| `+0xA0` | `UINT` | `m_uSpriteFlags` | `_DWMREDIR_SPRITEFLAGS` |
| `+0xA4` | 12 bytes | `_SpriteCachedAttributes` | `+0xA4` bit 0 colour key; `+0xAA` constant alpha; `+0xAB` `AlphaFormat`; `+0xAC` colour key |
| `+0xB0` | handle | Logical surface image | |
| `+0xB8`, `+0xC0` | handles | `m_hwnd`, `m_hSprite` | The identity |
| `+0xC8` | `HLSURF` | `m_hSurface` | The logical surface the GDI sprite bitmap names. Written only by an `UpdateSprite` with flag `0x10` |
| `+0xD0` | `UINT` | `m_uRedirectionStyle` | `_HLSURF_REDIRECTIONSTYLE`: 2 sets `DeviceBitmap`, 0 clears it and `IgnoreAlphaChannel` (`SetRedirectionStyle`) |
| `+0xD4`, `+0xD8` | `UINT` | `m_cxSurface`, `m_cySurface` | The surface size. `CreateSurface` makes the window rectangle this size |
| `+0xE0` | pointer | `m_pManager` | Always `g_windowManager` |
| `+0xE8`, `+0xEC`, `+0xF0` | handles | Sprite clip, DX clip, DX transform | `+0xF0` is the translate transform `RefreshTransform` makes for a DX child |
| `+0xF4`, `+0xF8` | `UINT` | `m_cxDx`, `m_cyDx` | The size the DX image at `+0x90` was made for (`DxRecreateSurface`) |
| `+0xFC`, `+0x100` | handles | Window node, a further one `(guess)` | |
| `+0x108` | pointer | `m_pDxHost` | The top-level window whose node a DX child's node is inserted under (`DxConnectChild`). No reference |
| `+0x110` | `DynArray` | `m_rgDxChildren` | The DX children whose nodes hang under this one's. Count at `+0x128`. No references |
| `+0x130` | `RECT` | `m_rcPreviousDxImage` | The window rectangle when `+0x140` was handed out. Written by `UpdateSharedSurface`, read by nothing |
| `+0x140` | handle | Previous DX image | The surface last updated, shown while the next fills. A reference |
| `+0x144` | `RECT` | `m_rcOutstanding` | The window rectangle when `+0x164` was handed out: an update's dirty rectangle is clipped to its size |
| `+0x154` | 16 bytes | | Never written |
| `+0x164` | handle | `m_hOutstandingSurface` | The DX image handed out to the client, with a reference of its own |
| `+0x168` | `DWORD` | `m_dwOutstandingThread` | **The thread id**, not the pid, of the client that asked: the second of the two ids dwmapi's messages carry. Only it may update or ask again |
| `+0x170` | `MARGINS` | `m_marginsGlass` | All `0x7FFFFFFF` for "the whole window" |
| `+0x180` | `BOOL` | `m_fBlurBehind` | |
| `+0x184` | `FLIP3DRENDERPOLICY` | `m_flip3dPolicyProperty` | **PROTOCOL 1.2, padding in the original**: the window's Flip3D policy property, our dwmapi's (below, "Attributes") |
| `+0x188` | `HRGN` | `m_hrgnBlurBehind` | Owned |
| `+0x190` | 24 bytes | `WINDOW_COMPOSITION_INFO` | win32k's. Flags below, `+0x194` NC rendering policy, `+0x198` Flip3D policy (always the default after Windows 7, where `+8` of win32k's info is the accent policy: `platform/Os.h`). `dwmredir.md` §9 said 32 bytes, from what the tape records: the client data at `+0x1A8` limits it to 24 |
| `+0x1A8` | pointer | `m_pClientData` | udwm's. Non-null at the destructor means `DestroySprite` is sent then |
| `+0x1B0` | `DWM_PRESENT_PARAMETERS*` | Present parameters | A heap copy of the last ones with `fQueue` set (`SetPresentParametersInternal`); null otherwise. `SetFrameDuration` writes its `cRefreshesPerFrame` |
| `+0x1B8` | pointer | `CDxSharedHandleManager` | |
| `+0x1C0`, `+0x1C1` | `bool` | Playing video, recreate manager | `+0x1C0`: a share with flag 2 (video) told the manager, once. `+0x1C1`: the ring's flip chain is no longer the DX image, so `EnsureSharedHandleManager` makes a new one. Layer 8: also set, or cleared, by the flip chain's answer to present parameters (`0x08980004` sets it) |
| `+0x1C4` | `UINT` | `m_uDxClipMode` | Why the DX clip is polled (`DxClipMode`). `HasDxClip` and `IsDxClipRgnPollingRequired` test it against 1. 1: a bound swap chain, queued present parameters, hosted content (`0x80000005` flag 1); 2: a logical surface (`BindLogicalSurface`), which the clip does not test, as the flag `0x80000` covers it. 0: none. Each of the four writers overwrites it, so for example present parameters not queued end the polling a swap chain asked for |

### `m_dwFlags`

| Bit | Name | Set by |
|---|---|---|
| `0x01` | `Visible` | `CreateSprite` from flag bit 0, `ShowSprite`. Cleared by `DestroySprite` |
| `0x02` | `DxConnected` `(guess)` | `ConnectDxRedirectionResource`, `DxValidateSubtree` and `DxResizeMove`, just before `DxConnectChild`; cleared when a DX child becomes top-level. Read only by `UpdateSharedSurface`: a window without it tells udwm its DX content changed |
| `0x04` | `HasSpriteClip` | `RefreshSpriteClip`: the clip is win32k's own, an empty region that `DirtySprite` updates with the visible region. Only for sprite flag 8 |
| `0x08` | `DpiAware` | The constructor, then `+0x30` of `ChildCreate`. It was read as "is-visible-like" in layer 0: `IsDpiAware` reads it |
| `0x10` | `Foreground` | `CreateSprite` (`MINIWINDOWINFO+40`), `NotifyActivationChange` |
| `0x20` | `NcStyle` | `WS_CAPTION` in full, or `WS_THICKFRAME` |
| `0x40` | `NcRendering` | `EnableNcRendering`, `NotifyCreateWindow` |
| `0x80` | `DxChild` | `DxConnectChild`; cleared by `DxDisconnectChild` |
| `0x100` | `IgnoreAlphaChannel` | `UpdateIgnoreAlphaChannel` |
| `0x200` | `ClipFromWindow` `(guess)` | `RefreshSpriteClip`: set when the window's own region gave a clip. `WindowNode_SetSpriteClip`'s last argument is its inverse |
| `0x400` | `ForceIconicInternal` | **Set by nothing in this binary.** `SetForceIconicRepresentationInternal` only clears it |
| `0x800` | `SharedSurfaceInvalid` | The manager, on device loss |
| `0x1000` | `FlipModelSurface` | `DxBindSwapChain` with a swap chain, or (ours, PORT10) `DxBindCompositionSurface` with a surface; cleared by an unbind |
| `0x2000` | `DeviceBitmap` | `SetRedirectionStyle`: style 2 |
| `0x4000` | `NeedsContextualizedOpacity` | `UpdateSprite`, from bit 24 of the cached attributes, for a sprite with no window only |
| `0x8000` | `Desktop` | A null parent in `ChildCreate` |
| `0x10000` | `HasSprite` | `UpdateSpriteHandle` |
| `0x20000` | `HasDxContent` | `ConnectDxRedirectionResource`, and `GetSharedSurfaceHandle` before it tries, so a refused share sets it too |
| `0x40000` | `Win32Window` | `CreateWin32` |
| `0x80000` | `LogicalSurface` | A logical surface is bound: set by `BindLogicalSurface` (with clip mode 2), cleared by `UnBindLogicalSurface` and by a failed bind. With it, `DxCreateClip` takes the region from `DwmGetDxRgn(hwnd, 32)`, `HasDxClip` and the clip's polling are on |
| `0x100000` | `NcRenderingTold` | Ours: the window was sent `WM_DWMNCRENDERINGCHANGED`. Read by `SetNcRenderingPolicy` (`dwmredir.md` §11, item 16) |

### `WINDOW_COMPOSITION_INFO::dwFlags`

`0x01` NC rendering exiled (attribute 12), `0x02` allow NC paint (4), `0x04` non-client RTL (6), `0x08` force iconic (7), `0x10` excluded from live preview (14), `0x20` has iconic bitmap (10), `0x40` transitions disabled (3), `0x80` video overlay active (15), `0x100` force active appearance (16), `0x200` disallow peek (17).

## Vtable

`IDwmWindow`, in `src/dwmredir.h`. All 40 slots are real. The four that take a channel are in "Channel getters" below. The rest are plain field reads, apart from:

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF71982CA4` | `GetContentRect` | The window, inset by `GetClientMargins` |
| `0x7FF71981CC8` | `GetClientMargins` | `m_marginsContent` if NC rendering and not allow NC paint, else zero |
| `0x7FF71984A90` | `GetClientGlassMargins` | `m_marginsGlass`. With allow NC paint, plus the content margins; a negative sum becomes `0x7FFFFFFF` |
| `0x7FF71984388` | `IsGDIContentOpaque` | No colour key, no `AC_SRC_ALPHA`, alpha 255 |
| `0x7FF71982D94` | `ShouldForceIconicRepresentation` | Attribute 7, or the unset `0x400`, or video overlay |
| `0x7FF71984BB0` | `GetSourceModifications` | 2 and the colour key; else 1 if alpha is ignored; else 0. The colour key output is untouched in the last two |
| `0x7FF7198CEE4` | `IsRenderForCapture` | A window, or `+0xA7` bit 0 clear |
| `0x7FF7198CEB8` | `GetContextualizedOpacity` | 1.0 for a window, 0.0 for a bare sprite |
| `0x7FF71988320` | `HasDXContent` | `0x20000`, or any DX child. PORT10 (D2h): or DirectComposition content, the window's targets or windows connected under its node (`dwmredir.md`, "Targets on child windows") |
| `0x7FF71982CFC` | `IsVisible` | `Visible`. OpenDWM (PORT10): and not on a desktop that is not shown (`CMilWindowManager::DesktopSwitch`). A cloaked window stays visible, as on 10240 |
| OpenDWM | `IsCloaked` (`+0x140`) | **PORT10, not in the original** (10240 `0x1800062C0`): the window is cloaked. The manager keeps the state (`m_rgCloaked`: the context has the original's 456 bytes) |
| OpenDWM | `GetAccentPolicy` (`+0x148`) | **PORT10, not in the original** (10240 `0x18000EBB0`): the window's accent policy, all 16 bytes, all zero for none. The manager keeps it (`CMilWindowManager::GetAccentPolicy`) |

### OpenDWM: cloaked windows (PORT10)
Not in the original. dwm.exe's translator turns the build's cloak attribute into `c_uOpenDwmAttributeCloaked`
(`0x4F`, a 4-byte BOOL in Windows 7's attribute message). `SetWindowAttribute` passes it to `SetCloaked`, which, on a
change, keeps the state in the manager and tells the client `CloakChange(this)` (OpenDWM's slot after Windows 7's, as
10240's `0x1800075B0` does through its own slot; 10240 also validates a child layered window's subtree, which this stack
does not have), then makes the window's DirectComposition targets' clips again (`RefreshDCompTargetClipAndCommit`), as
10240's validation does. A window's state before its first cloak message (or after a DWM restart) comes from 10240's
composition-info flags `0x400 | 0x800` in `NotifyCreateWindow` (`platform/Os.h`), before the client hears of the window,
as 10240's folds `0x800` into its `0x400` there. Windows 7 never sends the attribute, so its udwm never hears
`CloakChange`. Host test: `Port10_Cloaked` (`tests/DesktopSwitch.inc`).

### OpenDWM: accent policies (PORT10)
Not in the original (`../../docs/accent-plan.md`). dwm.exe's translator turns the build's accent attribute (10240: 19)
into `c_uOpenDwmAttributeAccentPolicy` (`0x50`, a 16-byte `ACCENT_POLICY` in Windows 7's attribute message).
`SetWindowAttribute` takes it with 16 bytes only (another size is `0x80070018` with no trace, as for any attribute; line
4711 on failure) and passes it to `SetAccentPolicy`, as 10240's `0x180007748`:
- the first 12 bytes unchanged (an animation id alone): nothing, and the new id is not kept;
- otherwise the manager keeps all 16 bytes (`CMilWindowManager::SetAccentPolicy`) and the client hears
  `AccentPolicyChange(this)` (OpenDWM's slot `+0x130`; line `0x14CF`), then `UpdatePixelFormatAndIgnoreAlpha` (10240
  `0x180008854`; line `0x14D0`): a new pixel format recreates a GDI sprite's surface (`0xF6A`), a new alpha rule alone
  refreshes the node (`0xF6E`), as `WinUpdateBlurBehindWindowRequest` does inline. 10240's then tells the client
  `AlphaChange`, which this stack's udwm reads only the constant alpha from; ours does not.
- after either, a context with a sprite and a GDI bitmap tells the client `GDISurfaceChange`, which `WinUpdateBlurBehindWindowRequest`
  does not. udwm reads the bitmap (`GetGDISurface`) and the alpha rule (`GetSourceModifications`) only then. Without it, its
  copies stayed the old ones: the recreate places the new bitmap on the node itself (`SetGDISpriteImage` forced), and the
  node's refresh is dwmredir's. Flip3D's client brush and the window's snapshots draw udwm's copies, so a window that took an
  accent after it was shown showed its transparent pixels opaque black in Flip3D (`../../docs/accent-plan.md` step 5).
  `WinUpdateBlurBehindWindowRequest` does the same since 2026-12-09 (`dwmredir.md` §11, item 15).

`HasAccent` (any non-zero state, 4 included, as 10240's) counts in the alpha rule as blur behind does: the format is
`B8G8R8A8` and alpha is not ignored (10240 `UpdatePixelFormat` `0x18000ACAC`, `UpdateIgnoreAlphaChannel`
`0x18000AC50`). A window's policy before its first accent message (or after a DWM restart) comes from 10240's
composition info `+8..+0x17` in `NotifyCreateWindow` (`platform/Os.h`), before any sprite. Windows 7 never sends the
attribute and its info has no accent, so nothing changes there. Host test: `Port10_AccentPolicy`
(`tests/AccentPolicy.inc`).

### OpenDWM: a window's DPI and layered child windows (PORT10)
Not in the original (`../../docs/dpi-plan.md`). dwm.exe's translator turns the build's sprite DPI message into OpenDWM's
`0x4F000026`; the manager keeps the `WINDOW_DPI` per context (`SetDpi`, `FindDpi`), and the client hears
`DpiChange(this)` (slot `+0x138`). Windows 7 sends none: scale 0 means the session's.

**Rectangles.** win32k's messages carry a window's rectangles in the window's own coordinates. `ReadWindowRect` and
`ReadClientRect` read user32's the same way: `Os::ReadWindowRect` calls it in the window's DPI awareness context (1607 and
later; 19041's `GetChildOffset` 0x180008520 does so), and a GDI-scaled window's are multiplied as win32k multiplies its
messages'. Before 1607 pixels are assumed and converted (`ScreenToWindowCoordinates`). Pixels cannot be assumed on 19041:
there user32 gives the DWM's process an unaware child of an aware window in the child's own coordinates.

**Layered children.** From Windows 8 a child window can have a sprite: one the application made layered, one of another DPI
awareness than its parent (flag 4), the windows of a UWP frame. `IsLayeredChild` finds them. Their node hangs under their
visual ancestor's node, as a DirectComposition child's does (`ConnectChild`), so they show in everything that shows the
ancestor (thumbnails, crops, Flip3D, Peek):
- the node gets the GDI bitmap, the constant alpha (`Visual_SetAlpha`), the offset in the ancestor and, at another scale
  than the ancestor's, a scale transform with linear smoothing (19041's `UpdateChildWindowDpiTransformAndOptions`
  0x18001402C). The compositing mode and the smoothing are one command, so `Visual_SetCompositingMode` always sends both;
- udwm does not have the node meanwhile (`ForceDisconnectClientNode`; `GetClientNode` gives 0);
- it is clipped to its ancestor: `GetClipRegion` asks win32k for the region with the siblings' clip (flags 2 and 8, and 0x20
  for GDI-scaled windows from 19041 on; 10240 rejects 0x20). The region comes in the window's own coordinates;
- a cloaked one is disconnected (19041's `SetCloaked` 0x1800098C8);
- one that becomes a top-level window goes back to udwm: offset 0, alpha 1, then `DXContentChange`, in which udwm asks for the
  node again and makes its client area anew, then `GDISurfaceChange`.
Host tests: `Port10_LayeredChild`, `WindowDpi` (`tests/WindowDpi.inc`); in the VM `dpiprobe -child`.

## Lifecycle

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF7198254C` | `Create` | Zeroed allocation, line `0xAB2` |
| `0x7FF71982890` | `CreateWin32` | With an HWND, `m_hwnd` and `0x40000` |
| `0x7FF719825A0` | Constructor | `0x08` set, one reference, `ResetSpriteAttributes`. The asserts on `m_hwnd` and `m_hsprite` cannot fire, as the memory is zeroed |
| `0x7FF71983520` | Destructor | `NotifyDestroy` if client data remains, `ReleaseResources`, children lose their parent and a reference, the present parameters. The arrays are destroyed in the reverse order of their offsets |
| `0x7FF71981BE8` | `ResetSpriteAttributes` | Alpha back to 255 |
| `0x7FF71982FC0` | `UpdateSpriteHandle` | Handle, `0x10000`, event 9, and `WindowNode_UpdateSpriteHandle` if there is a node. No commit |
| `0x7FF71984F04` | `EnsureWindowRootNode` | `WindowNode_Create` with the marshal's cross-machine answer, sprite clip for a window with none, DX clip, `RefreshNodeProperties`, commit. **On failure from the node's creation on, it releases the node** |
| `0x7FF719834A0` | `DetachWindowNode` | Opcode, commit. The handle stays: `ReleaseResources` needs it |
| `0x7FF71982410` | `ResetSpriteObjects` | Releases the GDI bitmap and the sprite clip. Nothing at all if neither is set, with no commit |
| `0x7FF719835D4` | `ReleaseResources` | `dwmredir.md` §6. Stops at the first failure |

## Tree

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF71982070` | `InsertChild(child, sibling, fAtEnd)` | With a sibling: before it if `fAtEnd`, else after it. A sibling that is not a child: `E_HANDLE` code `0x80070006`, no trace. With none: the end or the start |
| `0x7FF71981DF4` | `RemoveChild` | Shifts down. **The child loses its parent and a reference even if the array did not hold it**, and only `E_FAIL` says so |
| `0x7FF71981424` | `FindTopLevelAncestor` | The ancestor whose parent is a desktop, this one included. Null if the chain ends elsewhere. So a desktop itself is not linked |
| `0x7FF71981404` | `VerifyLinked` | That it is not null |

`IsChildOfDesktop` and `ComputeNcRendering` here are not functions of the original: each is inlined there at four or more sites.

## Non-client rendering

`ComputeNcRendering`: false if a sprite exists without sprite flag 2; if the window is not a child of a desktop; if exiled; if the policy is `DISABLED`. Otherwise true for `ENABLED`, and for `USEWINDOWSTYLE` by `NcStyle`.

`SetNcRenderingPolicy` is different: a non-zero policy goes straight to `policy == ENABLED`, with none of those conditions, and 0 computes them. Ours also tells a window with a frame, once, that it is off when the policy was ahead of the window's creation (`dwmredir.md` §11, item 16). `OnStyleChanged` only recomputes under policy 0. `EnableNcRendering(f, fNotifyStyle)` does nothing when unchanged. Otherwise: flag, `NotifyClientRectChange`, then `PostMessage(WM_DWMNCRENDERINGCHANGED)`, and `OnStyleChanged` if asked. `UpdateNcRenderingState`, from `ChildLink` and the exile attribute, takes the value from win32k instead: `IsNCRenderingEnabled`, attribute 1 of `GetWindowCompositionAttribute`.

## Notifications

Each `Notify*` passes `this`. Order in `NotifyCreateSprite`: `CreateSprite`, `OnStyleChanged`, `NotifyClientRectChange`, and `NotifyProtectionChange(true)` with flag `0x80`.

`NotifyCreateWindow` reads `GetWindowCompositionInfo` over the 24 bytes (PROTOCOL 1.2: and the Flip3D policy property, below), derives `NcStyle` and `NcRendering`, and tells the client only if the context has a sprite, which a new window never has. **So client slot 0 is dead code here,** which is why no tape has it.

`NotifyClientRectChange`: `ClientMarginsChange`, then `UpdateSurfaceOffsets`, which is `MoveSize` for a sprite, or `WindowNode_SetBounds` for a node with none (its result is lost, as the next step overwrites it), then the margins of each image.

`NotifyShow` has no check line. PORT10: then a window with DirectComposition targets makes their clips again
(`RefreshDCompTargetClipAndCommit`), as 10240's `NotifyShowSprite` (0x180007410) validates the window's subtree; nothing on
Windows 7. `NotifyOwnerChange` on the manager checks the client's failure and returns the lookup's.

`NotifyStyleChange(index, value)`: a change of `WS_MINIMIZE` clears the force-iconic bit first, `0xF0000000` writes ex style 2, class style notifies `StyleChange` directly, and an unknown index is `E_INVALIDARG` at `0x13FA`.

`NotifyGhostChange(source)`, on the ghost: `GhostChange`, the source's glass, and if it has blur behind, its blur, with the region copied by `CombineRgn`. `CreateRectRgn` is not checked.

## Attributes

`SetWindowAttribute` reads `+0x10` attribute, `+0x14` size, `+0x18` value. An attribute it does not know is `E_NOTIMPL` at line 4707, whatever the size. Known ones with a size other than 4 return `0x80070018` with no trace. Numbers: 2 NC policy, 3 transitions, 4 allow NC paint, 6 RTL, 7 force iconic, 8 Flip3D, 10 iconic bitmap, 12 exiled, 14 live preview, 15 video overlay, 16 active appearance, 17 disallow peek. PORT10, OpenDWM's: `0x4F` cloaked, `0x50` accent policy, which takes 16 bytes instead of 4 (below).

`SetFlip3DPolicy` compares with "is it not default", so setting 2 over 2 notifies again, and setting 1 over 1 does not. `SetExcludedFromLivePreview` fires its event even when nothing changed. `SetVideoOverlayActive` notifies `ForceIconicRepresentationChange`, as it feeds that getter.

**The Flip3D policy property (PROTOCOL 1.2, not in the original).** Our dwmapi keeps `DWMWA_FLIP3D_POLICY` in a property of the window on every build (`../../docs/flip3d-policy-10240.md` §8). `GetFlip3DWindowPolicy` (`0x7FF71982E1C`) answers the property (`+0x184`) when it is not the default, else win32k's attribute (`+0x198`, which on Windows 7 Windows' own 32-bit dwmapi may still set through attribute 8). The context reads the property with `GetPropW` (integer atom `0x4F01`) in `NotifyCreateWindow`, and again in `RefreshFlip3DPolicyProperty` when the manager is told (`0x4F00001A`), which tells the client `Flip3DWindowPolicyChange` only if the merged policy changed (line `0x12EA`, as `SetFlip3DPolicy`'s). Test: `Protocol_12_Flip3DPolicy` (`tests/Flip3DPolicy.inc`).

`WinUpdateExtendFrameIntoClientAreaRequest`: any negative margin means all `0x7FFFFFFF`. `WinUpdateBlurBehindWindowRequest` owns the region from then on, and leaves a commit to the next message.

## Pixel format

`ChooseSurfacePixelFormat`: `B8G8R8A8` if the blend is `AC_SRC_ALPHA`, or blur behind, or **no** colour key (PORT10: or an accent, `HasAccent`), and else `B8G8R8X8`. `dwmredir.md` §7 had the last one the wrong way round. `UpdateIgnoreAlphaChannel`: alpha is ignored unless one of those three holds (PORT10: or an accent), with the colour key this time the other way, as the asm has it (`0x7FF71983ED8` tests `& 1` as true). They are not the same test.

## Sprite content (layer 6)

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF719840AC` | `UpdateSprite(flags*, info*, attributes*, hlsurf, style, cx, cy)` | Below |
| `0x7FF7198599C` | `RecreateSurface(channel, fNew)` | `SetRedirectionStyle`, `UpdatePixelFormat`, `UpdateIgnoreAlphaChannel`, `CreateSurface(format, !fNew)`. Not new: `NotifyDirty` flags 6 on the bitmap. Then `RefreshSpriteClip` for a window with no win32k clip, `RefreshDxClip`, `RefreshNodeProperties` |
| `0x7FF71985A68` | `CreateSurface(channel, format, fSetImage)` | Ours first (PORT10, `../../docs/dcomp-plan.md` D2f): a window without a redirection bitmap (`WS_EX_NOREDIRECTIONBITMAP`) that has a surface handle keeps its rectangles and only ensures its node (`EnsureWindowRootNode`), which holds its DirectComposition targets; Windows 7 has no such window, and hosted mode gives none a handle. Otherwise the original: the window rectangle takes the surface's size and the client is reclipped, **before** the size is tested: an empty surface still changes the rectangles. Then `EnsureWindowRootNode`, `GdiSpriteBitmap_Create` with the client margins, the handle swapped in, `NotifyClientRectChange` (its result dropped), `SetGDISpriteImage(true, fSetImage)`, and the old bitmap released. A failed `SetGDISpriteImage` is traced, then overwritten by the release's result |
| (ours) | `AttachDCompTarget(fTopmost, hTarget)`, `DetachDCompTarget(fTopmost)` | PORT10 (`dwmredir.md`, "OpenDWM's DirectComposition hwnd targets"): ensure the node, send `WINDOWNODE_ATTACHDCOMPTARGET` with the handle (dwmcore closes it; a failure before the send closes it here) and commit; the detach sends `WINDOWNODE_DETACHDCOMPTARGET` when there is a node. Trace lines 40031-40043, OpenDWM's |
| (ours) | `CalcVisualAncestor()`, `CountConnectedWindows()`, `ConnectChild(pChannel)`, `DisconnectChild(pChannel)`, `DisconnectSubtree(pChannel)`, `RefreshChildOffset(pChannel, ancestor)`, `RefreshChildPlacement(pChannel, ancestor)`, `ValidateDCompChild(pChannel)`, `CloneConnectedWindows(pChannel, ancestor, hClone, pIndex)` | PORT10 (`dwmredir.md`, "Targets on child windows"; `../../docs/dcomp-plan.md` D2h): 10240's `CalcVisualAncestor` 0x180009328, `NotifySubtreeLink` 0x180006040's count, `ConnectChild` 0x180009C04, `DisconnectChild` 0x180009B34, `UnlinkSubtree` 0x180014674, `RefreshChildOffset` 0x18000A2EC with the node's bounds, and `ValidateSubtree` 0x180009500's connection, which `DxValidateSubtree` runs first for every window; `GetClientNodeClone` 0x180007D90's loop over the connected windows (`CloneConnectedWindows`, then the clone's offset). The connection and the targets' attach and detach tell udwm of the content (`NotifyDXContentChange`). `AttachDCompTarget` validates the window's subtree once linked; `DetachDCompTarget` drops a child window's node that holds nothing more; `ReleaseResources` lets go of the ancestor's node and of the windows hung under its own. Trace lines 40044, 40101-40161, 40181-40183 |
| (ours) | `RefreshDCompTargetClip(pChannel)`, `SendDCompTargetClip(pChannel, fTopmost)`, `RefreshDCompTargetClipAndCommit()` | PORT10 (10240's `CWindowContext::RefreshHwndTargetClip` 0x18000A4B0 and `CreateHwndTargetClip` 0x180009DB0; `../../docs/dcomp-plan.md` D2g): for a window with a node that the manager lists with targets (`FindDCompWindow`) and whose top-level window is not being destroyed (`IsDestroyingTopLevelAncestor`, as 10240's `RefreshHwndTargetClip`: a closing window's hide would empty the clips, which udwm's close animation draws through, `../../dwmcore/docs/CWindowNode.md` `CopyDCompTargets`), each target's clip, sent as `WINDOWNODE_SETDCOMPTARGETCLIP` `{fTopmost, fClip}` with its `RGNDATA`: the visible region of the client area as win32k computes it (`GetWindowRgnEx` flags `0x13`: client area, visible region, not mirrored, window coordinates; `| 4` without the child windows for the bottom target of a `WS_CLIPCHILDREN` window, `| 8` without the siblings of a `WS_CLIPSIBLINGS` one), moved to the client area's origin (`OffsetRgn` by `m_rcWindow - m_rcClient`); when win32k gives none, `GetWindowVisibleRegion`'s (screen coordinates, moved by `-m_rcClient`); with neither, an empty clip. An empty region of a hung window's ghost (`GhostWindowFromHungWindow` of the top-level ancestor) leaves the clip as it was, as `DxCreateClip` does. Made again where 10240 makes it: on attach, in `DxValidateSubtree` (a connected child window's in `RefreshChildPlacement`), on a show (`NotifyShow`) and a cloak change (`SetCloaked`), the last two through `RefreshDCompTargetClipAndCommit` on the window's own channel; and ours also at the end of `RefreshSpriteClip` (region changes) and after a child node's `WindowNode_SetBounds`. `UpdateSprite` validates the subtree of a window with connected windows when it moves or sizes, as 10240's does. Nothing on Windows 7 (no window has targets). Trace lines 40034, 40071-40077, 40162, 40163 |
| `0x7FF71984D50` | `SetGDISpriteImage(channel, fNotify, fForce)` | With no sprite, or forced: `WindowNode_SetSpriteImage`. Otherwise `GDISurfaceChange` if `fNotify`: a sprite's image is udwm's to place, through `GetGDISurface` |
| `0x7FF71985890` | `SetRedirectionStyle(style)` | 0 clears `DeviceBitmap` and `IgnoreAlphaChannel`, else `DeviceBitmap` is `style == 2` |
| `0x7FF7198C890` | `DirtySprite(flags, token)` | `dwmredir.md` §7: remote and write-to-screen only. Nothing without a node. `WaitForPendingWriteToScreenUpdates` unless write-to-screen. Marshal type 2: `NotifyDirty` on the bitmap. 3: `DwmHLSurfGetDirtyRgn` for the regions asked by flags 1 and 2, then opcode 47 (`MILCMD_WINDOWNODE_ADDDIRTYREGION`, 12 bytes) with the rectangles appended, and the visible region into the win32k clip if `HasSpriteClip`. Any other type: the regions are fetched and thrown away. Then the write-to-screen id, and a commit. The rectangle count is sign-extended before the overflow test (`0xD92`), and a failed append is only traced |

**`UpdateSprite`, in order.** It is the one place where every concern meets, so the order is the contract:

1. `GetChannel`; `WaitForPendingWriteToScreenUpdates` unless the **old** flags have `0x20`.
2. With flag `0x10` (new surface): `HLSURF`, style and size stored. Flag `0x10` is cleared in the caller's copy, and the flags stored.
3. With window info: `NotifyStyleChange` for `GWL_STYLE` then `GWL_EXSTYLE`, each a `StyleChange` to udwm. The window rectangle if it differs. The client rectangle through `UpdateClientRect` if either changed.
4. Cached attributes. Without bit 1 (a blend is meant) the alpha **in the caller's buffer** becomes 255 first. Then: alpha changed; colour key toggled; key changed (toggled, or on with a new value); and for a sprite with no window, bit 24 toggled sets `NeedsContextualizedOpacity` from it. The 12 bytes are stored.
5. `UpdatePixelFormat`, `UpdateIgnoreAlphaChannel`. `AlphaChange` if the alpha changed or the key toggled, then `ParametrizedRenderingChange`.
6. `RecreateSurface` for a new surface, or a new format with a bitmap, or a colour key turned on with a bitmap.
7. Each flag that changed: `0x80` `NotifyProtectionChange`; `0x08` `RefreshSpriteClip` and `RefreshDxClip`; `0x02` `EnableNcRendering(ComputeNcRendering(), true)`; `0x40` (a monochrome cursor that inverts) compositing mode 8 or 0 on the node, PORT10: 9 instead of 8 from build 10240, whose cursor image has the alpha inverted (`GetSpriteCompositingMode`); `0x20` compose-once.
8. `RefreshNodeProperties` if the key changed and no recreate happened, or the clips were refreshed, or the ignore-alpha bit changed. **Its result is not looked at.** `GDISurfaceChange` in the first case.
9. `UpdateSurfaceOffsets` if the rectangles moved or a recreate happened, and there is a node; PORT10: then, for a window
   with connected DirectComposition windows under its node, `DxValidateSubtree`, as 10240's `UpdateSprite` (0x1800089A0)
   validates the subtree of a window with connected windows (its `+0x128` count): they follow it, and its targets' clips
   are made again (nothing on Windows 7). A commit.

`CMilWindowManager::UpdateSprite` has no check line: an unknown sprite fails silently.

## Clips (layer 6)

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF71984E48` | `RefreshSpriteClip` | With no node the clip goes. Otherwise, for sprite flag 8 on a sprite, on a local channel or write-to-screen: an empty clip that `DirtySprite` fills, and `HasSpriteClip`. Otherwise the window's region (`GetClipRegion`), with `ClipFromWindow` if there is one. A new handle releases the old and says `ClipChange` |
| `0x7FF71985058` | `GetClipRegion` | `GetWindowRgnEx(hwnd, rgn, 1)`. `ERROR`: no clip. `NULLREGION`, or data with no rectangles: an empty clip. One rectangle equal to the window at the origin: no clip. Otherwise a path geometry. A failed `CreateRectRgn` goes through `CheckGUIHandleQuota` when it left no last error |
| `0x7FF719861A0` | `CreateEmptyClipRegion` | `CreateOrUpdateGeometryFromRegionData` over a header with no rectangles |
| `0x7FF71984590` | `RefreshSpriteClipAndNodeProperties` | |
| `0x7FF71984500` | `UpdateChildClipRgn` | From `0x40000016`: for a window with no win32k clip, a context with no sprite, or a remote channel. Commits |

## Channel getters (layer 6)

`GetClientNode`, `GetClipGeometry` and `GetGDISurface` duplicate a handle onto the caller's channel and commit dwmredir's own. The last two answer 0, with no channel call, when there is nothing to give. On the tapes udwm calls `GetClientNode` and `GetClipGeometry` inside `CreateSprite`, `GetClipGeometry` inside `ClipChange` and `GetGDISurface` inside `GDISurfaceChange`, and the fake client of `tests/WindowTests.cpp` does the same.

**`GetClientNodeClone`** (`0x7FF7198CA80`, from udwm's other thread for flip 3D and peek, `dwmredir.md` §3) builds a second node: a new `WindowNode_Create` with no sprite or window, each DX child's own clone inserted at its index, then **`m_hNode` points at the clone while `RefreshNodeProperties(false)` fills it**, then bounds, `CopyCompositorOwnedResources` from the real node, and the DX transform. On dwmredir's own channel the clone's handle is returned as it is; on another it is duplicated and the own one released. A window with a sprite clip first gets an empty clip on its real node, and the clone gets the real clip, as `RefreshNodeProperties` reads `m_hSpriteClip`. At the end `m_hSpriteClip` is the empty clip and `ClipChange` is said. So the window hides behind an empty clip while its clone shows, until the next `RefreshSpriteClip`, and the old clip's handle is no longer held by anything here: `dwmredir.md` §11, item 12. A failed release of the clone loops back through all of that, `ClipChange` included. PORT10 (D2h): after the DX children, the clones of the windows connected under the node (`CloneConnectedWindows`, bottom to top), and after the DX transform a connected window's offset (`RefreshChildOffset`), as 10240's `GetClientNodeClone` (0x180007D90) does; the node's targets come with `CopyCompositorOwnedResources` (dwmcore's `CWindowNode::CopyDCompTargets`). Trace lines 40182, 40183.

## The DX tree, as far as a swap chain reaches it (layer 6)

win32k binds a swap chain at every start (`0x4000003F`, `dwmredir.md` §7), so these run in GDI sessions and are on the tapes, and they came forward from layer 7.

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF719891F0` | `DxBindSwapChain(h)` | `EnsureWindowRootNode`. With a handle: `DxFlipModelSurface_Create`, `FlipModelSurface`, clip mode 1, `ConnectDxRedirectionResource`. Then `WindowNode_SetDxFlipModelSurface`, the old surface released, the new kept. Unbinding clears the flag and the mode |
| (ours) | `DxBindCompositionSurface(hSurface)` | PORT10 (`dwmredir.md`, "FlipEx swap chains"; 10240's `CWindowContext::DxBindSwapChain` 0x18000C2BC): `DxBindSwapChain`'s steps with a composition surface in place of a flip-model surface: `EnsureWindowRootNode`; with a handle `FlipModelSurface`, clip mode 1, `ConnectDxRedirectionResource`; then `WINDOWNODE_SETCOMPOSITIONSURFACE` with the handle (dwmcore closes it; a failure before the send closes it here, trace 40202) and a commit (40203). Unbinding clears the flag and the mode. The manager's lookup failure closes the handle too (40205) |
| `0x7FF719890D0` | `ConnectDxRedirectionResource` | The first time: `HasDxContent`, `DxUpdateRects`, then for a top-level window `DXContentChange`, for a linked child `DxConnectChild` and `RefreshTransform`. Always: `RefreshDxClip`, and `RefreshNodeProperties` if it changed |
| `0x7FF71981460` | `DxValidateSubtree` | For a window with DX content: `DxUpdateRects`, `UpdateSurfaceOffsets`; a DX child whose top-level ancestor changed is disconnected (and if it became top-level, its transform goes first); a child not connected is connected; `RefreshDxClip`, `RefreshNodeProperties` if it changed, `RefreshTransform`, `WindowNode_NotifyVisRgnUpdate`. Then every child, recursively. PORT10, first: a window with DirectComposition targets is connected and placed (`ValidateDCompChild`, D2h), and one not connected makes its targets' clips again (`RefreshDCompTargetClip`), as 10240's `ValidateSubtree` (0x180009500) does; nothing on Windows 7 |
| `0x7FF719888D4` | `DxConnectChild` | Under the top-level ancestor: `EnsureWindowRootNode` on it, `ForceDisconnectClientNode` to udwm, `Visual_InsertChildAt(top, this, 0)`, this added to the top's `m_rgDxChildren` (the inlined `DynArray::Add`, lines `0xB0`, `0xBB`), `DxChild`, `m_pDxHost`, `DXContentChange` on the top |
| `0x7FF71988A48` | `DxDisconnectChild` | The reverse. A child missing from the host's array is the last error, or `0x88980003`, at `0x94B` |
| `0x7FF71984C08` | `RefreshDxClip(channel, &fChanged)` | When polling is required (flip-model surface, present parameters, `LogicalSurface` or clip mode 1) and the top-level ancestor is not being destroyed: `DxCreateClip`, kept if it is a new handle. Otherwise the clip goes |
| `0x7FF71988CA8` | `DxCreateClip` | `GetWindowVisibleRegion`. None: an empty clip. An empty region on a ghosted top-level: no change. Otherwise moved to the content's origin (window rectangle from user32 plus the client margins) and made a geometry. With `LogicalSurface`, `DwmGetDxRgn(hwnd, 32)` replaces the region first, moved by the window rectangle from `GetWindowRect`, **which the original does not initialise**: after a failed `GetWindowRect` it moves by what the stack held (`0x7FF7198E9B4`). Ours starts it at 0 |
| `0x7FF71988E20` | `GetWindowVisibleRegion` | `GetDC`. A sprite without flag 2: the window region, or the window rectangle when it has none. Otherwise `GetRandomRgn(SYSRGN)`. Its own expected list, `0x80070578` |
| `0x7FF71988278` | `DxUpdateRects` | The client rectangle from user32, mapped to the screen. With no sprite the window rectangle too, and `NotifyClientRectChange` |
| `0x7FF71988380` | `RefreshTransform` | For a DX child with a node: a translate transform by `GetDxOffset` (none for a zero offset) on its node, replacing the old |
| `0x7FF71988550` | `GetDxOffset` | The child's content origin minus the host's, from `GetWindowRect` and the client margins of each |
| `0x7FF71984C74`, `0x7FF71988C50` | `IsDxClipRgnPollingRequired`, `IsDestroyingTopLevelAncestor` | The latter is `!IsWindow || IsWindowInDestroy` on the top-level ancestor |
| `0x7FF7198535C` | `DxClientGlassUpdated` | With DX content, and present parameters or no glass and no blur: `InvalidateRect(hwnd, null, FALSE)` if the DX format has alpha |
| `0x7FF71986770` | `ValidateDxSharedSurface` | `InvalidateRect(hwnd, null, TRUE)` and the flag cleared, after a device loss |


## The shared surface ring, window side (layer 7)

The client's D3D runtime asks for a surface by `0x80000001` and says it rendered by `0x80000003`, both through dwmapi
(`CMilWindowManager.md`). The window keeps a DX image (`+0x90`, a flip chain of its size), one surface outstanding (`+0x164`, the same image
with a reference of its own, and the thread that has it), the image last shown (`+0x140`), and the ring (`CDxSharedHandleManager.md`).

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF7198A8D8` | `GetSharedSurfaceHandle(pid, tid, luid, monitor, flags, &format, &h, &update)` | `GetChannel` (`0x3CC`), `ReadyForDx` (`0x3CF`), **`HasDxContent`**, `InternalGetSharedSurfaceHandle` (`0x3E1`), commit (`0x3E3`). List `0x7FF71997C38` |
| `0x7FF7198A6CC` | `ReadyForDx` | A cross-machine channel: `0x88980092` (`0x1FC`). Not linked, or the desktop: `0x88982F0C` (`0x20B`). List `0x7FF71998DC8` |
| `0x7FF7198A9CC` | `InternalGetSharedSurfaceHandle` | Flag 2 (video), once: `+0x1C0` and the manager's `PlayingVideo(true)`. `DxResizeMove` (`0x345`). An outstanding surface held by another thread: `0x88980095` (`0x356`); by this one, given back (`0x35A`). No DX image: `E_PENDING` (`0x362`). A ring for another flip chain: `+0x1C1`. Shared flags: 8 from flag 8, `0x80000000` with a monitor. `EnsureSharedHandleManager` (`0x384`), `GetSharedHandle(..., flags & 1 as "wait")` (`0x391`). Then the outputs, and `AddRefResource` of the image: **its failure is not looked at**, and then nothing is recorded as outstanding though the client has the surface (`dwmredir.md` §11, item 1); otherwise the image, the thread and the window rectangle are |
| `0x7FF7198A71C` | `EnsureSharedHandleManager(channel, &format, flags)` | No DX image: with `HasDxContent`, `DxResizeMove` (`0x168F`); still none: `E_PENDING` (`0x1695`). A ring marked for recreation or for another flip chain is destroyed (`0x169F`). None: `CDxSharedHandleManager::Create(flags, &rcWindow, image, node)` (`0x16A8`). List `0x7FF71998DD0`. The no-image branch is only reachable from layer 8's callers, which pass no format |
| `0x7FF7198A7A4` | `DxResizeMove(channel, &format)` | `GetWindowRect` (its failure leaves an empty rectangle), `DxUpdateRects`, `ChooseBltModelSurfacePixelFormat`. No image, a new size or a new format: `DxRecreateSurface` (`0x241`); for a window not under the desktop `DxConnected`, `DxConnectChild` (`0x246`), `RefreshTransform` (`0x247`); commit (`0x24A`). Then for a window not under the desktop with a node, made again or moved (left or top): `GetContentRect` and `WindowNode_SetBounds`, whose result is returned unchecked |
| `0x7FF7198A8B0` | `ChooseBltModelSurfacePixelFormat` | `B8G8R8A8` for a top-level window without present parameters with blur behind or any positive glass margin; else `B8G8R8X8` |
| `0x7FF7198B4FC` | `DxRecreateSurface(channel, cx, cy, format)` | ETW `RedirDxResize` (old and new size and format). With an image: with present parameters, the timing's `cRefreshNextPresented` as the new start (layer 8); release (`0xFB6`) and the outstanding surface given back, result not looked at. The size is kept; zero in either stops here. `GetClientMargins`, `EnsureWindowRootNode` (`0xFC4`), `FlipChain_Create(format, cx, cy, margins)` (`0xFCB`); with present parameters `fQueue` negated and `SetPresentParametersInternal` (`0xFD3`, layer 8); a new format: kept and `WindowNode_SetDxAlpha(HasAlphaChannel)` (`0xFDC`); `RefreshDxClip(channel, null)` (`0xFDF`), `RefreshNodeProperties(true)` (`0xFE1`) |
| `0x7FF7198A2E0` | `UpdateSharedSurface(pid, tid, update, flags, &rcDirty)` | Only with a surface outstanding and from its thread: `GetChannel` (`0x3FF`). If the ring's update count is the one given: the dirty rectangle clipped to the outstanding rectangle's size; non-empty: `MarkSharedHandleBltPending(..., flags & 8, pid, present parameters' refreshes per frame or -1)` (`0x426`), the previous image released (`0x42D`), the outstanding surface becomes the previous image. Either way a ring for an image that is no longer current is marked. Then the outstanding surface given back (`0x445`), `RefreshNodeProperties(true)` (`0x44B`), commit (`0x44D`). Last, **for any update**: a window without `DxConnected` says `DXContentChange` (`0x455`) |
| `0x7FF7198374C` | `DestroySharedHandleManager(channel)` | No ring: the recreate flag cleared. Else, with no channel given, `GetChannel` (`0x165A`); the outstanding surface given back (`0x165D`); `Destroy` (`0x165E`); the pointer and the flag cleared. With no channel given, a commit retried for ever (`0x1666`). **Both callers pass a channel** (`ReleaseResources`, `EnsureSharedHandleManager`) and have given the outstanding surface back first, so `0x165A`, `0x165D`, `0x1666` and the commit loop are dead. A failed `Destroy` keeps the pointer to a freed ring in the original: item 13, fixed here |

## The other DX paths (layer 8)

The messages are dwmapi's (`CMilWindowManager.md` has the manager's side): `0x80000004` blt update, `0x80000005` hosting,
`0x8000000C` timing, `0x8000000D` present parameters, `0x8000000F` and `0x80000010` frame durations; and win32k's `0x40000043`..`45`,
logical surfaces. On the VM the blt updates come from the magnifier (`WC_MAGNIFIER`), the hosting message from `../dwmcore`'s
`dwmscene`, the rest from `dwmdx` (`plan.md`, layer 8). Lists: `0x7FF71998DE8` (`0x8000000A`, `0x88982F0C`, `0x88980092`, `0x88980094`) for
the timing, `0x7FF71998DC8` for present parameters, none for the rest.

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF7199374C` | `GetCompositionTimingInfo(&info)` | `ForceVistaBlt` on the top-level ancestor, if any. `GetChannel` (`0x15E6`), `EnsureSharedHandleManager(channel, null, 0x80000000)` (`0x15EA`): **a timing query makes a ring**, and a DX image first if the window has DX content and none. Then the ring's `GetCompositionTimingInfo` with the stored present parameters (`0x15EE`) |
| `0x7FF7199395C` | `ForceVistaBlt` | `DwmHLsurfSetPresentFlags(+0xC8, 1)` (gdi32 ordinal 1001) when there is a logical surface handle. Two arguments; the original leaves `r8` as it was, which the tape spec ignores |
| `0x7FF71993818` | `ModifyFrameDuration(fRelative, duration)` | Only with `HasDxContent`, stored parameters without a source rate, and an image last shown (`+0x140`); else `S_OK`. `GetChannel` (`0x1609`), `EnsureSharedHandleManager(.., 0x80000000)` (`0x160D`), `FlipChain_ModifyFrameDuration(+0x140, fRelative, duration)` (`0x1612`): the image last shown, not the current one; the ring's `ModifyFrameDuration`; commit (`0x1618`). Null lists |
| `0x7FF7199392C` | `SetFrameDuration(duration)` | Under the same conditions, the stored parameters' `cRefreshesPerFrame` = duration. Always `S_OK` |
| `0x7FF71993008` | `SetPresentParametersInternal(channel, &parameters)` | **`HasDxContent` set.** With a DX image: `FlushDxUpdates` on the node if any (`0x614`), `FlipChain_SetPresentParameters` (`0x619`, a sync command that may rewrite `cBuffer`), and `+0x1C1` = (its answer is `0x08980004`). The stored copy freed and the clip mode 0; queued (`fQueue` nonzero): a new copy (`HrAlloc`, `0x62B`) and clip mode 1. `RefreshDxClip` (`0x634`), and if it changed `RefreshNodeProperties(true)` (`0x638`). The result is the last step's, so `0x08980004` is not returned |
| `0x7FF71993170` | `SetPresentParameters(&parameters)` | Not queued, with none stored: nothing. Else `GetChannel` (`0x65A`), `ReadyForDx` (`0x65D`), the internal form (`0x65F`) |
| `0x7FF719929F4` | `UpdateRedirBltSurface(pid, tid, luid, monitor, surface, token, flags, &rcDirty)` | With flag `0x20` only: `GetChannel` (`0x472`); the duration from the stored parameters without a source rate, else -1; the dirty rectangle clipped to the size of `+0x144` (the window when a surface was last handed out); not empty: the ring's `UpdateRedirBltSurfaceValid(channel, +0x90, luid, surface, token, flags & 0x68, rect, pid, duration)` (`0x494`). A commit even for an empty rectangle (`0x497`). Then for any update, a window without `DxConnected` says `DXContentChange` (`0x49F`). The thread id and the monitor are not read. **The ring is not checked**: item 14, fixed |
| `0x7FF71992B88` | `SetContentHostingInformation(flags)` | `GetChannel` (`0x4B9`). Clip mode = flag 1, only if that changes it: then `RefreshDxClip` (`0x4C1`), `RefreshNodeProperties(true)` if changed (`0x4C5`), commit (`0x4C8`). Mode 2 counts as a change either way |
| `0x7FF71992C58` | `BindLogicalSurface(hlsurf)` | `GetChannel` (`0x509`), `EnsureWindowRootNode` (`0x50F`). A surface: the client margins (`IDwmWindow` slot 11), `ChooseSurfacePixelFormat`, `UpdateIgnoreAlphaChannel`, `DxRedirectedSurface_Create(surface, format, margins)` (`0x536`), flag `0x80000` and clip mode 2, `ConnectDxRedirectionResource` (`0x545`). Null: no image. Then `WindowNode_SetLogicalSurfaceImage(node, image)` (`0x54A`), the old image released (`0x54E`), the new one kept in `+0xB0`. **On any failure after the image exists** (including the node already showing it, and the old one's release failing) the new image is released and the mode and flag cleared; a null surface leaves both as they were |
| `0x7FF71992E04` | `UnBindLogicalSurface` | Only with flag `0x80000`: `GetChannel` (`0x56C`), mode 0, flags `0x80000` and `HasDxContent` cleared; linked: `DxDisconnectChild` (`0x57C`); `RefreshTransform` (`0x57F`), `SetLogicalSurfaceImage(node, 0)` (`0x583`), the image released (`0x587`), commit (`0x58C`) |
| `0x7FF71992F20` | `LogicalSurfaceUpdateClip` | `GetChannel` (`0x59B`), `RefreshDxClip` (`0x59D`), `WindowNode_SetDxClip(node, +0xEC)` **whether it changed or not** (`0x5A1`), then the same for each DX child, recursively, results not looked at (each child commits), then a commit (`0x5A8`) |

`DxRecreateSurface` (layer 7) now runs its layer 8 branch: with stored parameters, the timing's `cRefreshNextPresented` becomes the new
`cRefreshStart`, and the new flip chain gets the parameters with `fQueue` negated (nonzero stays nonzero), through
`SetPresentParametersInternal`, whose `0x08980004` marks the ring for recreation.

## Differences kept, and one not

- `GetVideoMemory` adds what the client wrote. The original leaves that uninitialised when the client fails, and the inert clients do fail. Here it starts at 0. Nothing can depend on a stack value.
- `UpdateSurfaceOffsets` retries its commit for ever: `dwmredir.md` §11, item 10. Fixed.
- **Not kept:** `DestroySharedHandleManager` drops the ring's pointer when `Destroy` fails, as `Destroy` has freed it: `dwmredir.md` §11,
  item 13. The original keeps it, and frees it again at the window's next release.
- **Not kept (layer 8):** `UpdateRedirBltSurface` calls the ring only when there is one: item 14. The ring's timing sums only the frames it
  has: item 2.
- `DxCreateClip`'s rectangle for `DwmGetDxRgn` starts at 0, where the original reads the stack after a failed `GetWindowRect`.

## Tests

`tests/WindowTests.cpp`, on our side with fake imports and a fake client: OpenDWM's own messages and attributes (the `Port10_*` tests) and item 15 (`tests/BlurBehind.inc`). Until 2026-12-09 the host tests compared this class with the original; those comparisons found nothing during the Windows 10 port and were removed (`../../CLAUDE.md`, "Internals are not pinned"). `plan.md` records what they covered.

Check lines of this class that the comparisons never reached, and why: `0x1DC`, `0x12D`, `0x1000`, `0x1535`: `GetChannel` fails only before the first node exists. `0x1AD`: `RefreshDxClip` fails only when polling, and no context with a reason to poll lacks a node until layer 8's present parameters. `0x9D`, `0xA6`, `0xD9`, `0xF5`, `0x16C0`: the shared surface; layer 7 reaches them (`Seq7_*`). Layer 7's unreachable lines: `0x3CC`, `0x3FF` (the manager refuses with no own channel, and `GetChannel` cannot fail once it exists), `0x1FC` (the manager refuses a cross-machine channel first), `0x168F`, `0x1695` (layer 8's callers), `0x165A`, `0x165D`, `0x1666` (dead, above). `0x13E1`, `0x1382`: bit `0x400`, which nothing sets. `0x11B9`: dead. Layer 8's unreachable lines: `0x15E6`, `0x65A`, `0x1609` (the manager refuses with no own channel, and `GetChannel` cannot fail once it exists), `0x56C` (a bound logical surface means the channel exists). Layer 6's own lines are all reached, `0xEFC` only by two failures in one history (`Seq6_FailurePairs`), as `CreateSprite` builds the node first.

## Open questions

- What sets `0x400` and `0xC0`-range info bits at run time: only `GetWindowCompositionInfo` could, for the info bits. Nothing can set `0x400`.
- What win32k really writes through `GetWindowCompositionInfo`: 24 bytes by the layout here. A 32-byte write would clear the client data, which is null at that moment, so no behaviour shows it.
