# Accent policies on Windows 10

**Status: done** on 10240 (2026-12-11) and 19041 (2026-12-21). Open items: `open.md`. The
unabridged log is in `../../opendwm-backups/2026-12-23-plans/`.

Addresses are 10240's, 19041's from §9 on. Captures: `shared/accent10/`, `shared/accent19041/`, made with
`tools/win10/accentprobe/`.

## 1. Goal

A window with an accent policy gets the backdrop it asks for, drawn with Windows 7's machinery: the taskbar's translucent
fill, the blur behind Start and the Action Center, and the window's transparent pixels showing it. **Windows 7 is
unchanged:** its win32k accepts no accent.

**Not a goal:** an accent API for Windows 7 applications. `SetWindowCompositionAttribute` goes straight to win32k, so
OpenDWM has no place to take the call.

## 2. How an accent reaches the DWM

- **The policy** is 16 bytes: `ACCENT_POLICY {state, flags, gradient colour (0xAABBGGRR), animation id}`, window
  attribute 19.
- **win32k** checks none of the values, does nothing when the first 12 bytes are unchanged, stores the policy at `+8` of
  the window's composition info, and sends it to the DWM in the attribute message.
- **The translator** maps 19 to OpenDWM's window attribute `0x50`.
- **At DWM start** dwmredir reads each window's policy from `GetWindowCompositionInfo`
  (`Os::GetWindowCompositionInfoWin7`).
- **A get never reaches the DWM;** win32k refuses 19.
- **The alpha rule:** any non-zero state makes the window's content alpha count.

## 3. What 10240 draws

`CTopLevelWindow::UpdateAccent` (`0x1800218B0`) puts a `CAccent` at the bottom of the window's visual.

| State | 10240's udwm |
|---|---|
| 0, 4 | nothing |
| 1 | an opaque fill of the colour |
| 2 | a fill of the colour at its alpha; without flag 2, the system's glass colour whatever the application's |
| 3 | a blur of what is behind; flag 2 adds a fill of the colour at its alpha over it |

| Flag | Effect |
|---|---|
| 1 | The colour also becomes the "current accent background" |
| 2 | State 3: the tint. State 2: the application's colour |
| 4, 8 | The fill covers each monitor; with 8, not the one at the origin |
| `0x10` | Clipped to the window region |
| `0x20`, `0x40`, `0x80`, `0x100` | A border shadow on the left, top, right, bottom edge. Built only when one of the first three is set, so `0x100` alone draws nothing |
| `0x200` | Keeps the clip that dwmapi #159 `DwmpUpdateAccentBlurRect` sets ("The blur rectangle", §6). The request sets it whatever the flags |
| `0x400` | Not read. Every CoreWindow has it |
| `0x800` | No fill and no tint, and nothing is occluded |

**The border shadows** are the inactive window frame's DWMWindow parts, frame edge and drop shadow (left 32 and 33, top 47
and 48, right 34 and 35, bottom 1 and 2), the latter only with "Show shadows under windows" on.

## 4. Who sets accents on 10240

The census of the VM; win32k stores the policy whatever the DWM, so it is the shell's own.

| Window | Transparency on | Transparency off |
|---|---|---|
| Taskbar | 2, `0x13`, `0xD9000000` | 1, `0x13`, `0xFF101010` |
| Start | open: 3, `0x4C0`, 0 | 0, `0x4C0` |
| Action Center | open: 3, `0x420`, 0 | open: 1, `0x420`, 0 |
| Notification overflow | 3, `0xE0`, 0 | the same |
| Taskbar thumbnails | shown: 3, `0x200`, 0 | hidden: 0, `0x200` |
| Search | 0, `0x400` | 0, `0x400` |

No window uses state 2 without flag 2, or a tinted state 3. `EnumWindows` misses the CoreWindows, so the probe walks the
handle table.

## 5. Decisions

Decisions 1, 3 and 6 to 8 are the user's, all of 2026-12-09.

1. **Windows 7's machinery, from the application's values.**
   - State 1: an opaque fill. State 2: a fill at the colour's alpha; without flag 2, Windows 7's glass colour for the
     window's activation state.
   - State 3: Windows 7's glass over the accent's area, in the user's colorization.
   - State 3 with a tint: the tint *is* the glass colour (colour balance = its alpha, blur balance = 1 − alpha, afterglow
     0). That is exactly 10240's tint over the blur. Drawn over colorized glass instead, it would mix with the user's
     colour. The accent has its own `CGlassColorizationResources`, because the window's also colours the frame.
   - Rejected: glass for state 2 (the taskbar asked for no blur), 10240's Gaussian blur (not Windows 7's look).
2. **Transport: OpenDWM's window attribute `0x50`**, inside Windows 7's attribute message. 18 and 20 stay dropped.
3. **dwmredir keeps each window's accent in the manager**, so the context keeps the original's size.
4. **Two OpenDWM interface slots:** `IDwmWindow::GetAccentPolicy` (`+0x148`) and
   `IDwmRedirectionClient::AccentPolicyChange` (`+0x130`).
5. **What is read:** the state, the colour, flags 2 and `0x10`, and what decisions 6 and 7 add. `0x400` is ignored, as on
   10240.
6. **Border shadows: Windows 7's drop shadows of an inactive window** (parts 35, 57, 42, 2), laid out as a framed
   window's. Only with shadows on, only when `0x20`, `0x40` or `0x80` is set, and not when a region clips the accent. No
   frame-edge parts: Windows 7's are glass and would read as a window's border around a flyout.
7. **Monitors (4, 8) and `0x800`: as 10240.** With `0x800`, state 3 is the blur alone.
8. **Transitions: none.** The animation id is ignored. Every window in the census sends 0.

## 6. Steps

All done.

1. **Ground truth** (§3, §4). `accentprobe demo` sets accents through user32, so Windows' own DWM draws them whatever
   dwmapi is installed.
2. **Translator:** 19 to `0x50`.
3. **dwmredir:** the record, the alpha rule, the policy at start.
4. **udwm:** an accent canvas at the bottom of the window's content visual, only for windows with an accent
   (`udwm/docs/CTopLevelWindow.md`).
5. **On the VM:** states 1 and 2 match 10240's colours exactly. Flip3D drew client areas black until dwmredir told udwm
   `GDISurfaceChange` when only the alpha rule or the pixel format changes. The same bug hit Windows 7's blur behind
   (`dwmredir/docs/dwmredir.md` §11, item 15).
6. **Shadows, monitors, `0x800`.** Flags 4 and 8 were not seen on a VM: no window sets them.

**The blur rectangle** (2026-12-11). The taskbar thumbnails' window spans the screen's width, and explorer clips its
accent to the thumbnails with dwmapi #159, which was a stub, so the glass covered the whole width. #159 now sends
OpenDWM's `0x4F00001B` (protocol 1.3), and the translator renames 10240's `0x4000006C` to it. Unlike 10240, udwm keeps a
rectangle that arrives before the accent's state, because the two travel apart.

## 7. Not known

In `open.md`.

## 8. Where the code is

| What | Where |
|---|---|
| Attribute 19 to `0x50` | `dwm/src/platform/Messages<build>.inl`, `Translate.cpp` |
| The record, the alpha rule | `dwmredir/src/CMilWindowManager.*`, `CMilWindowContext.cpp` |
| Drawing | `udwm/src/CTopLevelWindow.cpp` (`UpdateAccent`, `UpdateAccentShadows`), `CWindowList.cpp`, `platform/Accent.*` |
| The blur rectangle | `dwmapi/src/WindowApi.cpp`, `udwm/src/CWindowList.cpp` (`UpdateAccentBlurRect`) |
| DirectComposition's acrylic | `udwm/src/CDesktopManager.cpp` (`UpdateBackdropGlass`), `dwmcore/src/CDrawingContext.cpp` (`DrawBackdropBlur`) |

## 9. Build 19041

| State | 19041 | OpenDWM |
|---|---|---|
| 0, 6 | none | none |
| 1, 2, 3 | as 10240 | as 10240 (decision 1) |
| 4 | acrylic, tinted with the colour, flag 2 or not; colour 0 draws nothing | state 3's glass without the environment map |
| 5 | the host backdrop | nothing here (§10) |

Senders: the taskbar (4, `0x13`, `0xC4000000`), the notification overflow and the Action Center (3), Settings'
`ApplicationFrameWindow` (5). Start's and Search's acrylic is DirectComposition's.

**Decisions (the user, 2026-12-18):**

1. "For now, implement acrylic in the same way state 3 is implemented. Make DComp's acrylic look the same." With flag 2
   the glass takes the policy's colour, else the window's colorization.
2. "Remove the streaks from acrylic, they are way too in your face." Neither state 4 nor DirectComposition's acrylic draws
   the environment map. State 3 keeps it.

**How:**

- `Accent::AsDrawn` (udwm) keeps state 4 from 19041 on and makes it none before.
- udwm sends dwmcore the glass of DirectComposition's acrylic (`COMPOSITION_SETBACKDROPGLASS`, `0x4F79`) after each change
  of theme or colorization.

**Differences left:** 19041's acrylic blurs far wider than Windows 7's glass and adds noise and luminosity. 19041 does
not count a state-5 window's content alpha; ours does.

## 10. Settings: the host backdrop

**A window backdrop brush** (19041's type 202) is what lies *behind the window*, not what the window drew. dwmcore's draw
walk, entering the outermost window node with such a brush in it, keeps what lies under the window in a capture layer,
which the brush's blur samples (`CMilWindowBackdropBrushDuce`, `dwmcore/docs/CDrawingContext.md`).

- Every window gets its backdrop, whatever its accent. 19041 gives one to state-5 windows only and draws black for the
  rest.
- The look is §9's: narrower blur, no noise, so Settings' pane is darker than 19041's.

**XAML popups (2026-12-21).** Settings' dropdowns use the same brush, but blur Settings' own contents, because XAML puts
a window background treatment on the popup's visual (`0x1B3`, OpenDWM's `0x4F7D`). A treated visual opens a capture of
its own, and the innermost one is sampled.

**Open (2026-12-21): the Aero title bar behind the top of Settings' sidebar.** Settings' frame extends about 31 px into
its client area. udwm draws the glass and the frame below the window node, so the capture, taken at the window node,
already has them in it. 19041's udwm puts the treatment above the frame parts, so its capture is taken before the frame
is drawn. A possible fix is for our udwm to set `VISUAL_SETWINDOWBACKGROUNDTREATMENT` above `m_pContentVisual`. Deferred.
