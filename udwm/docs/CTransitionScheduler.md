# CTransitionScheduler

**PORT10: not in the original.** Windows 7's uDWM has no transition storyboards. This class plays 10240's, decided
2026-12-11 (D1 of `../../docs/dwmapi-stubs-plan.md` §3.2: play all of them). Source:
`src/CTransitionScheduler.{h,cpp}`, `src/platform/TransitionTheme.{h,cpp}`. Addresses are 10240's udwm (image base
`0x180000000`) unless a module is named.

**Base:** none · **Size:** a plain heap object (`WPF::g_pProcessHeap`), owned by `CDesktopManager::m_pTransitions`
(`+0x380`), made in `CDesktopManager::Initialize` after the window list, deleted by the destructor.

## Purpose

10240's shell animates its own windows with storyboards: the Action Center and other charm-like windows (86, 87), the
taskbar's show and hide (15, 17), flyouts and light-dismiss overlays (4, 5, 18, 19), Task View's desktop switch (95),
Start's search pane (77, 80), the screenshot dim (67, 84), twinui's launches, switches and arrangements (56 to 59, 68,
69, 76). The protocol:

1. A process **tags** a window with a transition target (dwmapi #139/#141/#180 → user32
   `SetWindowCompositionTransition` → win32k's `0x4000002B`, 96 bytes → our translator → OpenDWM's kernel message
   `0x4F00001E` → `CWindowList::WindowTransitionChange` → `WindowTransition`).
2. It **begins** a storyboard by number (dwmapi #138/#145/#148 → OpenDWM 1.4's `0x4F00001C` → `BeginTransition`).
3. It shows, hides, cloaks, uncloaks or moves the windows.
4. It **ends** the storyboard (#140 → `0x4F00001D` → `EndTransition`). Every tagged window of one of the storyboard's
   targets animates from where and how it was at step 2 to where and how it is now, with the theme's transforms for
   that storyboard and the target's group.

Ordinary windows are never tagged: their open, close and minimize animations stay Windows 7's (`CTopLevelWindow3D`
types 1 to 4). Windows 7 has no storyboards: its uxtheme lacks the animation functions, so `BeginTransition` always
returns `E_INVALIDARG` there and nothing a Windows 7 user sees changes.

## 10240's design, and ours

10240 (`CAnimationScheduler` `0x18000C1BC`/`0x18000C080`/`0x18000C710`, a `CStoryboard` subclass per storyboard,
`CWindowPropertyTracker`, `CAnimatedTransitionVisual`, `CAnimationEngine`) keeps a window's changes off the screen
while a storyboard is set up, then plays the theme's transforms on a visual per window, from snapshots where needed.

Ours is made of Windows 7's parts:
- **While a storyboard is set up**, the windows it tracks are *held*: `CTopLevelWindow3D`'s animation type 5
  (`AnimationTransition`) hides the window's own visual and draws it through the scene at its begin rectangle and
  opacity (`IsHeld`, `GetHoldFrame`).
- **At the end**, the same animation plays a `TransitionPlay` (begin and end rectangles and opacities, the theme's
  group) for its length (`GetDuration`), each frame from `Evaluate`.
- **A window leaving** (an exit target) is snapshotted when tagged (`CWindowData::SnapshotWindow`), so the scene can draw
  it after it is hidden or destroyed; a destroy waits for the transition (`CTopLevelWindow3D::BeginDestroySprite`).
- **Snapshots** are drawn as they were when taken: the 3D window's cached images of the snapshot get OpenDWM's
  `MilCmdCachedVisualImageSnapshot` (`0x4F4F`), which renders them at once in dwmcore and keeps them
  (`CSecondaryWindowRepresentation.md`, "Transition snapshots"). The 3D window builds them as the snapshot is taken
  (`CTopLevelWindow3D::PrepareTransitionSnapshot`), in the tag's own batch, which dwmcore processes in the kernel's order,
  before the application's later batches (`../../dwmcore/docs/CCrossThreadComposition.md`, "The kernel's order"). So the
  image holds the content the window had at the tag. The Action Center needs it: ShellExperienceHost empties its tree
  within about 15 ms of the close's begin, and a live image slid out empty (2026-12-11, `../../docs/win10-plan.md` §6).
  10240 does the same
  (`CTransitionWindowSnapshot::_EnsureCVIResource` 0x1800112F8 sends 0x9A, dwmcore `CCachedVisualImage::Snapshot`).

## State

Per scheduler:

| Field | Meaning |
|---|---|
| `m_rgSlots[10]` | the storyboards set up: id (0: free), GUID, `GetTickCount` at the begin. 10 is 10240's limit |
| `m_hAnimations`, `m_hTiming` | the theme's `Animations` and `TimingFunction` classes, opened at the first begin, closed by `CloseTheme` (`CDesktopManager::UnloadTheme`) |
| `m_fThemeRead` | the classes were opened (or failed to) |
| `m_pGutterBitmap` | #144's gutter bitmap (target `0x16`), the latest; released with the scheduler (`GetGutterBitmap`) |

Per window (`CWindowData.md`):

| Field | Meaning |
|---|---|
| `+0x234 m_transitionTarget` | the target in the low 12 bits (`0xFFF` none) and win32k's flags (`TRANSITION_*`) |
| `+0x238 m_rgTransitionRects[5]` | the target's rectangles; `[1]` is the begin rectangle under `0x1000000`, `[3]` the end one under `0x800000` (10240's `+588`, `+620`; `CSlide::_SlideWindow` `0x1800938A8`) |
| `+0x288 m_rcTransitionBegin`, `+0x29A` `WDT_BEGIN_SHOWN` | `m_rcVisual` and shown-ness before the first change while a storyboard is set up (`WDT_BEGIN_RECORDED`) |
| `+0x298 m_transitionTracking` | bit *i*: slot *i* tracks the window. Non-zero: held |
| `+0x29A` `WDT_SNAPSHOT` | the scheduler took `m_pSnapshot` for an exit target and drops it when the transition is over |

*Shown* means visible, not cloaked and not being destroyed (`WD0_SPRITE_DESTROY_PENDING`).

## Methods

### `HRESULT BeginTransition(int storyboard, const GUID &guid)`
10240's `CWindowList::StartTransition` (`0x18002BCF8`) and `CAnimationScheduler::OnBeginTransitionRequestFromStoryboard`
(`0x18000C1BC`). First the timeouts (`CheckTimeouts`). Then:
- an id `CStoryboardFactory::Create` (`0x180010EF4`) does not make → `E_INVALIDARG`;
- the same id and GUID set up already → `S_OK` (it continues);
- not enabled (`IsEnabled`: 10240's uxtheme functions bound, animations on (`m_bMinAnimateEnabled`, 10240's
  `CStoryboard::IsEnabled` `0x18000FC58`), not starting up, `DwmFeatureAnimatedTransitions`), no `Animations` class,
  or ten set up → `E_INVALIDARG`;
- else a slot, and every window of one of the storyboard's targets is tracked from now. The desktop switch (95) tracks
  every window.

### `void WindowTransition(CWindowData*, DWORD target, const RECT rects[5])`
10240's `CAnimationScheduler::OnWindowTransitionTargetChanged` (`0x18000C710`). The target replaces the window's (a
previous `0x2000000` stays), with its rectangles. An exit target (`0x20000000`) without `0x80000` snapshots a visible
window (`WDT_SNAPSHOT`, `0x4000000`). Each storyboard set up with that target tracks the window from now; one that
already changed since the begin is held at once.

### `void OnWindowChanging(CWindowData*)`
From `CWindowList` before a visibility change (`ShowHide`), a move (`OnPositionChange`), a cloak change (`CloakChange`)
and a sprite destroy (`DestroySprite`): while any storyboard is set up, the window's first begin state is recorded.

### `void EndTransition(int storyboard)`
10240's `CWindowList::EndTransition` (`0x18002BC64`), `CAnimationScheduler::OnEndTransitionRequestFromStoryboard`
(`0x18000C080`) and `CStoryboard::OnEndTransitionRequest`. The oldest slot of that id is freed. Each window, bottom to
top:
- **matched** if its target is one of the storyboard's and it is visible, or not leaving, or snapshotted (95: if the
  slot tracked it): `PlayWindow`, then its target goes back to none (`0x2000000` kept) unless sticky (`0x40000000`);
- untracked from the slot: a held window no longer tracked by any slot shows what it is.

CTDBN (67), when it matched a window, abandons CHidePopup's (19) storyboard (`CTDBN::_WindowEnumCallback`
`0x180097210`). The begin states go when no storyboard is set up.

### `void PlayWindow(CWindowData*, int storyboard, UINT stagger[16])` (private)
Nothing for a window without a `CTopLevelWindow3D`, with transitions force-disabled (`WD0_TRANSITIONS_DISABLED`), or
during Flip3D. The target's row gives a rule and the theme's group (0: none). The rule gives the rectangles and
opacities, and may decide the window does not play (it then shows its state at once):

| Rule | 10240 | Begin → end |
|---|---|---|
| Fade in / out | `CFade::_FadeWindow` `0x1800012D4` | only if the visibility changed that way; opacity 0 → 1, or 0.99 → 0.01 |
| Slide in, horizontal | `CSlideIn::_WindowEnumCallback` `0x18003C510`, `CSlide::_SlideWindowHorizontally` `0x18003C034` | from beyond the monitor's nearer side to the window's rectangle; plays if it became shown, or (0x2A) is visible |
| Slide in, vertical | `CSlide::_SlideWindowVertically` `0x180093AA8` | from beyond the nearer edge, top or bottom; 8: if it became shown; 0x45: always |
| Slide out | the same | from the begin rectangle out past the nearer side |
| Move | `CSlide::_SlideWindow` `0x1800938A8` | from the begin rectangle to the current one; `CSlideOutLong`'s 0x46 only with a begin or end rectangle given |
| Popup | `CFlyoutPopup::_WindowEnumCallback` `0x1800048B0`, `GetPopupOffsetForTarget` `0x180004C10` | shown: from an offset (0xC/0xD: ±40 px horizontally, 0xE/0xF: ±40 px vertically, 0x4D to 0x50: ±80 px, at 96 DPI), opacity 0 → 1; hidden: to the opposite offset, 1 → 0 |
| Cross-fade in / out | `CCrossFade`, `CSSCrossFade` | opacity 0 → 1, or 1 → 0 |
| Desktop switch | `CVirtualDesktopSwitch::_WindowEnumCallback` `0x180097290` | a window that became shown comes from one monitor width away, one that became hidden leaves by it; leftwards for 0x4B, rightwards when any window has 0x4C |
| Generic | (see Differences) | a move, with opacity 0 or 1 by the visibility at the begin and now |

The target's begin and end rectangles (`[1]`, `[3]`) then override the rule's. The theme's group for the played
storyboard (`GetGroup`) completes the play; with the group's stagger flag, its *n*-th window waits
`min(n × stagger, cap)` ms. `CTopLevelWindow3D::PlayTransition` takes the play.

The targets (10240's `StoryboardInfo`; groups from each storyboard's `GetPVLTarget`, data in
`shared/transitions10/storyboards10240.txt`):

| Storyboard | Targets → group, rule |
|---|---|
| 3 CReposition | 0x2C → 1 generic |
| 4 CFadeIn, 85 CListFadeIn | 0x19 → 1 fade in |
| 5 CFadeOut | 0x1A, 0x1B → 1 fade out (its callback skips 0x1C) |
| 14 CSlideIn, 16 CSlideOut | 0x18 → 1 slide in / out, horizontal |
| 15 CSlideInLong | 8 → 1 slide in vertical; 0x45 → 1 vertical always; 0xB, 0x46, 0 → 1 move |
| 17 CSlideOutLong | 8, 0x45 → 1 slide out vertical; 0xB, 0 → 1 move; 0x46 → 1 move with rectangles |
| 18 CShowPopup, 19 CHidePopup | 0xC to 0x10 → 1 popup |
| 34 CCrossFade | 0x12 → 2 out; 0x13 → 1 in |
| 56 CLauncherLaunch, 57 CLauncherDismiss | 0x4D to 0x51 → 7 popup, 0x52 → 8 popup; 2, 3, 9, 0x16, 0x2B → generic |
| 58, 59, 64, 68, 69, 71 to 73, 76, 79 | generic, with each target's group |
| 65 CNoAnimation | none (begins and ends; nothing plays) |
| 67 CTDBN | 0x1B → 1 fade in |
| 70 CAppLaunchSwitch | plays as 59 |
| 77 CSSCrossFade | 0x13, 0x3D, 0x3E, 0x40 in; 0x12, 0x3F, 0x41 out |
| 80 CDialogSwitch | 0x3C → 1 move |
| 84 CScreenshotFadeOut | 0x43 → 1 fade out |
| 86 CSlideInCharm | 0x2A → 1 slide in horizontal; 0 → 1 move |
| 87 CSlideOutCharm | 0x2A → 1 slide out horizontal; 0 → none |
| 95 CVirtualDesktopSwitch | 0x4B, 0x4C, and every window → 1 desktop switch |

### `HRESULT TransitionBitmap(DWORD target, UINT cx, UINT cy, const void *pvBits, ULONGLONG cbBits)`

OpenDWM 1.5's `0x4F000020` (`CWindowList::TransitionBitmap`; 10240's `CTransitionVisualController::RegisterTransitionBitmap`
`0x18008CC68`), #144 `DwmpTransitionBitmap`. Target `0x16`: the pixels (PBGRA, `cx` by `cy`, `E_INVALIDARG` if `cbBits` is
short) become a `CBitmapSource` that replaces `m_pGutterBitmap` (trace `0x4F10`). Any other target: `S_OK`, not kept:
10240 keeps one per window for its launch and arrangement storyboards' bitmap visuals, which the generic rule here does
not have, and no caller on the VM sends one.

`PlayWindow` copies the window's gutter flags (`TRANSITION_GUTTER_LEFT` `0x10000`, `TRANSITION_GUTTER_RIGHT` `0x8000`)
into the play (`TransitionPlay::gutter`); `CTopLevelWindow3D` draws the gutter beside the window while it plays.

### `void CheckTimeouts()` and `Abandon` (private)
10240's `CStoryboard::OnStoryboardTimeout` (`0x180091B14`) and `CStoryboard::Abandon` (`0x180090410`): a storyboard set
up for longer than 200 ms (`CStoryboard::GetTimeout` `0x18000F940`) is freed and its windows show what they are. Called
at every message and from `CDesktopManager::UpdateGlobalTime` (a held window is an animation, so the clock ticks).

### `static double Evaluate(const TransitionPlay&, double ms, TransitionFrame*)` and `GetDuration`
10240's `CAnimationEngine` transforms as `CAnimatedTransitionVisual` applies them. The frame starts at the begin
rectangle's corner, scale 1 about the middle, opacity 1. After the group's stagger, each transform moves its property
from its start for its duration along its timing function; a later transform of the same kind takes over once it
starts:
- **Translate (0):** with the caller's values (flag 1), begin corner → end corner; else the end corner plus the
  initial value (flag 2) → the end corner plus the value.
- **Scale (1):** with the caller's values, the begin size over the end size → 1; else 1 → the value; an initial value
  replaces the start, an origin (flag 4) the fixed point.
- **Opacity (2):** the initial value, else the play's begin opacity → with the caller's values the play's end opacity,
  else the value.
- **Clip (3)** and 10240's undocumented kinds 258 and 260 (56 bytes) are not drawn.

`GetDuration` is the latest transform's end plus the stagger. `EvaluateBezier`: a cubic Bezier from (0, 0) to (1, 1)
by bisection; a missing timing function is linear.

## The theme (`platform/TransitionTheme`)

10240's uxtheme reads the storyboards from the `Animations` class: the part is the storyboard, the state the target
group (`shared/transitions10/animations10240.txt`). `GetGroup` reads `TAP_TRANSFORMCOUNT`, `TAP_FLAGS` (1: stagger),
`TAP_STAGGERDELAY` and `TAP_STAGGERDELAYCAP` with `GetThemeAnimationProperty`, each transform (`TA_TRANSFORM` and its
2D or opacity part, at most 8) with `GetThemeAnimationTransform`, and its timing function (`TA_CUBIC_BEZIER`) from the
`TimingFunction` class with `GetThemeTimingFunction`. The three functions are bound by name, 10240 and later
(`Bindings.inl`); the classes come from the session's theme (`OpenThemeData(NULL, ...)`), not from the `DWMWindow`
theme file. Examples: 86 group 1 is one translation by the caller's values, 550 ms, timing function 4
(0.1, 0.9, 0.2, 1); 5 group 1 an opacity to 0 over 167 ms, linear.

## Differences from 10240

- **#144** (`DwmpTransitionBitmap`): only the gutter (target `0x16`) is drawn, beside each window with a gutter flag,
  following the window's frame. 10240 animates each gutter on its own between the begin and end rectangles' sides and
  shares one between neighbours (`_FakeGutterAlreadyExists`); here each window draws its own. Per-window bitmaps (other
  targets) are accepted and dropped.
- **Blur-behind** parts of a transition, **clips** and the kinds 258/260 are skipped.
- **The desktop switch** slides the windows whose visibility changed. 10240 slides snapshots of the whole monitors.
- **The generic rule** stands in for the arrangement, launch, switch, resize, panel and reposition storyboards (3, 56
  to 59, 64, 68, 69, 71 to 73, 76, 79), whose 10240 callbacks (`GetSpecialTargetInfo` flags) are not reproduced.
- **70** plays as 59; 10240 picks 58 or 59 by the immersive state (`0x180091660`) (guess that 59 fits OpenDWM's
  desktop).
- **10240's flag `0x100000`** (visibility by style) is ignored, and so is the z-order 10240 gives windows within a
  storyboard.
- **87's target 0** has no group in the theme: owned windows do not follow the charm's slide out.
- **No animation clocks:** the begin's reply has `GUID_NULL` for the clock.
- A held window waits at most 1 s (`c_holdLimit`); the 200 ms timeout releases it first.

## Tests

`tests/TransitionTests.cpp`, a fake theme through the binding slots with 10240's values for 86, 87 and 5:
`CTransitionScheduler_Bezier`, `_Evaluate` (the transforms), `_Windows7` (refused), `_Storyboards` (unknown ids, reuse,
the limit, the timeout, animations off), `_SlideIn` (the Action Center: tag, begin, uncloak, end; held unseen, then
from the monitor's edge along the 550 ms curve, then shown; the target from the kernel only), `_Timeout` (a held window
shows at 200 ms; an untracked one at once), `_FadeOutAndDestroy` (the snapshot, the deferred destroy, the fade from
0.99), `_SnapshotKept` (the snapshot's images get `0x4F4F` once each, after their size, in the tag's own batch, before the window
hides; none before the tag), `_Gutter` (#144's refusals, only target `0x16` kept, the gutter left of the sliding window,
as high as it, the bitmap's aspect, gone with the play). dwmcore's `Redirection_CachedVisualImageSnapshot` checks the command's side,
`Scheduler_OrderedBatches` and `Platform_10240_OrderedBatches` its batch's order.

## Open questions

- Whether 10240's `Animations` class is readable from our dwm.exe's process on every session (checked on the VM:
  see `../../docs/win10-plan.md` §6).
- The exact meaning of the `GetSpecialTargetInfo` flags of the arrangement storyboards.
