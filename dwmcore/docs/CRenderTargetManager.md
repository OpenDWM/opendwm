# CRenderTargetManager

**Base:** `CMILRefCountBase` · **Implements:** none (its own COM-style refcount) · **Size:** 0x40 bytes (`CMILRefCountBase` + vptr + `DynArrayImpl<1>` at +0x18, counters at +0x38 and +0x3C, composition pointer at +0x10); the scalar deleting destructor is 0x7FF4E11A084
**Source:** export/classes/CRenderTargetManager.c (19 functions)

## Purpose
The **render-target list of one composition**: every server-side render target (`CRenderTarget`, mostly `CSlaveHWndRenderTarget` windows, and the desktop target among them) is registered here by `AddRenderTarget` and removed by `RemoveRenderTarget`. The manager is the single place where the composition's frame drives its targets:
- `Render` renders each target (`CSlaveHWndRenderTarget::Render`, vtable +0x48), accumulating a "something changed" flag, and counts consecutive render failures;
- `Present` presents every HWND target (vtable +0x50) that has the HWND type (`IsOfType(0x18)`);
- `AdvanceFrame`, `WaitForVBlank`, `CheckDeviceState`, `ForceNewDisplayState`, `DestroyReleasedVideoMemoryResources`, `TryReleaseNonResidentVideoMemoryResources` fan out to the targets;
- `ReleaseTargetsForDisplayChange` and `NotifyInvalidDisplaySet` are the display-change hooks called by `CComposition` (see its doc), which call each target's `ReleaseTargetForDisplayChange` (+0x90) and `NotifyInvalidDisplaySet` (+0x58).

`GetDesktopRenderTarget` returns the first HWND target whose creation flags have `0x10` (full screen) set (AddRef'd), used by `CMilGdiSpriteBitmap::ProcessUnmapSection` and the capture code.

Created by `CRenderTargetManager::Create(CComposition *, CRenderTargetManager **)` (0x7FF4E1012B0) at composition start; destroyed with the composition (`~CRenderTargetManager` releases all targets first).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x0F | `CMILRefCountBase` | | refcount |
| +0x10 | `CComposition *` | m_pComposition | `this[2]`; used to report render and present status (`NotifyRenderStatus`, `ProcessRenderingStatus`, `RenderingStatusFromHr`) |
| +0x18 | `DynArrayImpl<1>` (0x20 bytes) | m_targets | `CRenderTarget *` array: data +0x18, inline +0x20, inline capacity 8 (ctor arg), capacity +0x2C, count +0x30 (`this[12]`) |
| +0x38 | `DWORD` | m_renderFailures | consecutive `Render` failures with a negative aggregate result (`this[14]`; the ctor zeroes it) |
| +0x3C | `DWORD` | m_renderFailureNotified | number of failures reported (`this[15]`); `NotifyRenderStatus` is called when it reaches 5 |

## Vtable
`CRenderTargetManager::vftable` at 0x7FF4E1756E8: AddRef/Release (`CMILRefCountBase`, 0x7FF4E0B103C / 0x7FF4E0B1050), scalar deleting destructor (0x7FF4E11A084).

## Methods

### 0x7FF4E1012B0 `static Create(CComposition *comp, CRenderTargetManager **out)`
`new` (0x40 bytes, from the process heap, error line 416-ish), constructor, and returns the object (refcount 1).

### 0x7FF4E101320 `CRenderTargetManager(CComposition *comp)`
`CMILRefCountBase`; vptr; `DynArrayImpl<1>(this+0x18, NULL, 0, NULL, 8)`; both counters zeroed; `m_pComposition = comp`.

### 0x7FF4E102414 `AddRenderTarget(CRenderTarget *target)` (89 lines)
Appends the target to m_targets (`DynArrayImpl::AddMultipleAndSet`; overflow and failure lines in the listing). The array keeps targets in insertion order; the function does not AddRef (the composition owns the target). Returns the HRESULT.

### 0x7FF4E11945C `RemoveRenderTarget(CRenderTarget *target)` (61 lines)
Removes the entry and compacts the array; if the removed target was the last one with rendering errors, `ProcessRenderingStatus` is notified (`CComposition::ProcessRenderingStatus`).

### 0x7FF4E11A0F8 `ReleaseTargets()` (24 lines)
Releases every target and empties the array (`ProcessRenderingStatus` notified). Called by the destructor.

### 0x7FF4E11A0C4 `~CRenderTargetManager()`
`ReleaseTargets()`, `DynArrayImpl<1>::~`, `CMILRefCountBase::~`.

### 0x7FF4E0C1878 `Render(bool *dirty)` (89 lines)
For `i = 0 .. count-1` (in array order):
1. `target->Render(&changed)` (vtable +0x48), with `changed` initialised to 0. Errors `DoStackCapture(hr, 193)`.
2. `hr2 = HandleRenderErrors(hr)`; if `hr2 < 0` the loop stops with `DoStackCapture(hr2, 202)`.
3. `anyError = anyError || (hr < 0)`; `*dirty |= changed`.
After the loop, when the composition's failure counter is below 5 and the aggregate is an error: count the failure, and on the 5th `CComposition::NotifyRenderStatus(comp, hr)` (line 224 on failure). Returns S_OK when no target stopped the loop.

### 0x7FF4E0C1B80 `HandleRenderErrors(HRESULT hr)`
If `hr < 0`: `ProcessRenderingStatus(RenderingStatusFromHr(hr))`. Then: E_OUTOFMEMORY (`0x8007000E`) and the generic `IsOOM` case are returned unchanged; device-lost (`0x88980006`, `0x8898008D`) is **suppressed** (returns 0); anything else calls `MilUnexpectedError(hr, L"intermediate rendering error")` and returns the code.

### 0x7FF4E0C2B4C `Present()` (45 lines)
For each target with `IsOfType(0x18)` (HWND target): `hr = target->Present()` (vtable +0x50; line 443 `DoStackCapture`), `HandlePresentErrors(hr)`; stops on the first error (line 444). Returns the last HRESULT.
PORT10 (OpenDWM): when no HWND target failed, it then calls `Present` on each off-screen (magnifier) target, whose result
it ignores: a running slicer takes its slice of the frame just presented (`CSlaveOffScreenRenderTarget.md`, "the
slicer"; 10240 presents every target). Without one it returns at once, so Windows 7's frame is unchanged.

### 0x7FF4E0C32A0 `HandlePresentErrors(HRESULT hr)` (21 lines)
Like `HandleRenderErrors`: notifies the composition with `RenderingStatusFromHr`, returns 0 for device-lost codes.

### 0x7FF4E0C3560 `AdvanceFrame()` (29 lines)
`AdvanceFrame(frame)` on every HWND target (`CSlaveHWndRenderTarget::AdvanceFrame`, which forwards to the desktop RT).

### 0x7FF4E0B34D0 `WaitForVBlank()` (47 lines)
Calls `WaitForVBlank` on the HWND targets until one returns a usable result (the first one that is visible). Returns S_OK or the error.

### 0x7FF4E0B1B80 `CheckDeviceState()` and 0x7FF4E0B1734 `ForceNewDisplayState()`
Call `CSlaveHWndRenderTarget::CheckDeviceState` (33 lines) and `ForceNewDisplayState` (29 lines) on every target.

### 0x7FF4E0FD928 `ReleaseTargetsForDisplayChange()` (22 lines)
For every target: `ReleaseTargetForDisplayChange()` (vtable +0x90, `CSlaveHWndRenderTarget` 0x7FF4E0FD978, which drops the desktop RT's swap chain). Returns 0.

### 0x7FF4E11AA8C `NotifyInvalidDisplaySet()` (29 lines)
For every target: `NotifyInvalidDisplaySet()` (vtable +0x58, `CSlaveHWndRenderTarget` 0x7FF4E11AB54: drop resources, rebuild the desktop target on the next frame). Returns S_OK.

### 0x7FF4E0F7154 `DestroyReleasedVideoMemoryResources()`, 0x7FF4E1172A4 `TryReleaseNonResidentVideoMemoryResources()`
Forward to each target (`CSlaveHWndRenderTarget` versions) for video-memory trimming.

### 0x7FF4E0B3A44 `GetDesktopRenderTarget()` (32 lines)
Returns the first target with `IsOfType(0x18)` and `(creationFlags & 0x10) != 0` (`CSlaveHWndRenderTarget +0x74`), AddRef'd; NULL when none. Falls back to NULL (not the last one).

## Constants
| Value | Meaning |
|---|---|
| 0x18 (24) | `TYPE_HWNDRENDERTARGET` (`IsOfType` used to pick window targets) |
| 0x10 | `MilRTInitialization` full-screen flag (`GetDesktopRenderTarget`) |
| 5 | consecutive render failures before `NotifyRenderStatus` |
| 0x88980006, 0x8898008D | device-lost codes suppressed by `HandleRenderErrors` / `HandlePresentErrors` |
| 0x8007000E | `E_OUTOFMEMORY` (passed through) |
| 8 | initial inline capacity of m_targets |
| Stack-capture lines | 193 (Render), 202, 224, 443, 444, 416-ish (Create) |

## Relationships
- Owned by: `CComposition` (`this+0xB0`, the `CRenderTargetManager *` the composition keeps; see its doc).
- Owns (by reference): every `CRenderTarget` (`CSlaveHWndRenderTarget`, `CSlaveOffScreenRenderTarget`, `CWindowRenderTarget`).
- Uses: `CComposition::NotifyRenderStatus`, `ProcessRenderingStatus`, `RenderingStatusFromHr`, `MilUnexpectedError`, `IsOOM`.
- Called by: `CComposition` (frame: `Render`, `Present`, `WaitForVBlank`, `AdvanceFrame`; display change: `ReleaseTargetsForDisplayChange`, `NotifyInvalidDisplaySet`), `CSlaveHWndRenderTarget`/`CWindowRenderTarget` registration in `ProcessCreate`.

## Open questions
1. `Create`'s allocation size: 0x40 bytes is from the ctor layout (fields up to +0x3C); confirm from the call site at 0x7FF4E1012B0.
2. `Render`'s returned value when a target fails but later ones succeed: the loop continues only for device-lost codes; check the asm for the exact comparison (`HandleRenderErrors` returns 0 for those).
3. `DynArrayImpl<1>` vs `<0>`: the same layout as the other lists; the element size (8, pointer) is passed in the calls.

## OpenDWM: no display is no failure

`IsFailedFrame(hrRender, cDisplays)` decides whether a failed target counts towards the five that call
`NotifyRenderStatus`. `MILERR_DISPLAYSTATEINVALID` with no displays in the current set does not count: that is a
session composing before it has a display (`../../docs/rdp-plan.md` I4; 19041's RdpIdd adds its monitor only once
the session's DWM composes). Windows 7 counted it, and five such frames told dwm.exe that rendering had failed, which
turned composition off. Any other failure, and that code with displays, still counts. Host test
`Indirect_NoDisplayIsNoRenderFailure`.
