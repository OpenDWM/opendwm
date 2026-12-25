# CSlaveOffScreenRenderTarget

**Base:** `CRenderTarget` (-> `CMilSlaveResource`) · **Implements:** the `CRenderTarget` command slots plus the meta-bitmap command handlers (`MILCMD_METABITMAPRENDERTARGET_*`), the `CMilSlaveResource` draw interface · **Size:** not recovered (fields used up to +0x9C; the constructor writes the fields below)
**Source:** export/classes/CSlaveOffScreenRenderTarget.c (16 functions). Summary depth for `Render` (238 lines) and `CompleteCaptureResponse` (399 lines): the flow and calls are listed; the per-branch arithmetic is an open question.

## Purpose
The **server side of the magnifier's off-screen target** (the "meta bitmap render target" as seen from the composition). The client (udwm's full-screen magnifier, `CFullScreenMagnifier`) creates it with `MILCMD_METABITMAPRENDERTARGET_CREATE` (opcode 75), gives it a root visual group (filter list, opcode 80), a transform (76), a colour transform (77), and the update parameters (`MAGN_UPDATE_TEXTURES_PARAM`, opcode 78), and asks for pixels with the capture command (opcode 74). `Render` draws the visual group into an internal `CMetaBitmapRenderTarget` (the desktop's off-screen copy, one texture per display; see that doc), and `CompleteCaptureResponse` copies the result into the reply to the client.

The "magnifier" pipeline is therefore: visual group (filters, transforms) -> render into the meta bitmap -> capture response. The desktop target is found with `CComposition::GetDesktopTargetNoAddRef`.

## Field layout (selected)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x87 | `CRenderTarget` | | base |
| +0x58 | `DynArrayImpl<0>` (0x20) | m_renderParams | `MilVisualRenderParameter` array (`AddRndrParam`, `FindRenderParameter`) (the ctor passes `(this+88, NULL, 0)`) |
| +0x78 | `CMetaBitmapRenderTarget *` | m_pMetaBitmap | created by `CreateInternal`, initialised in `ProcessUpdate` (`CMetaBitmapRenderTarget::Init`), released by `UnInit` |
| +0x80 | `DOUBLE` | m_scaleX, +0x88 `DOUBLE` m_scaleY, +0x90, +0x98 (`1.0` each) | four doubles set to 1.0 by the ctor (`0x3FF0000000000000`): the identity of the colour/transform parameters `(guess)` |
| +0x88 | `BYTE` | m_flag88 | 0 in the ctor |
| +0x98 | `DWORD` | m_flags98 | 0 in the ctor `(guess: the capture generation)` |
| +0x9C | `BYTE` | m_enabled | 1 in the ctor (the target draws) |

The constructor (`0x7FF4E144FFC`) calls `CRenderTarget(comp)`, sets the vptr, initialises the render-parameter array, sets the four `1.0` doubles, and zeroes the remaining counters.

## Vtable
`CSlaveOffScreenRenderTarget::vftable` at 0x7FF4E176770: QI (folded CMILCOMBase), AddRef (`CMilSlaveResource::AddRef`), Release (folded), deleting destructor (0x7FF4E1450AC), `ProcessSection` stub (`CFlipChain::ProcessSection`, +0x20), `SendGeometryModifiers` (no-op), `IsOfType` (+0x30, 0x7FF4E146770: TYPE_OFFSCREENRENDERTARGET 0x23), `UpdatePresentProperties` (no-op), `OnChanged` (`CMilSlaveResource`), `Render(bool *)` (+0x48, 0x7FF4E145190), `SendGeometryModifiers` (+0x50, +0x58), `ProcessSetRoot` (+0x60, `CRenderTarget`), `ProcessSetFlags` (+0x68, base E_UNEXPECTED), `ProcessInvalidate` (+0x70, 0x7FF4E145B50), `ProcessSetFlags` (+0x78..+0x90, base).

The meta-bitmap command handlers are reached through the same dispatch table (see `CRenderTarget` open question 3): `ProcessSetTransform` (76), `ProcessSetColorTransform` (77), `ProcessUpdateParams` (78), `ProcessSetFilterList` (80), `ProcessUpdate` (the meta-bitmap update, opcode 75 variant), `ProcessCreate` (75).

## Methods

### 0x7FF4E144FFC `CSlaveOffScreenRenderTarget(CComposition *)` / 0x7FF4E1450EC `~CSlaveOffScreenRenderTarget()`
Constructor as described above. Destructor: `UnRegisterNotifierInternal` on the parameter visuals, releases the render-parameter array, `CPreComputeContext::~` (the pre-compute context of the render pass), `~CRenderTarget`.

### 0x7FF4E1455F4 `CreateInternal(CSlaveHWndRenderTarget *desktopWindow)` (90 lines)
Creates the meta bitmap for the desktop: `CMetaBitmapRenderTarget::Create(...)` with the desktop's display set and the magnifier's size (the rectangle from the create command), then `CSlaveHWndRenderTarget::GetRenderInterface` for the window's render interface, and `CMetaBitmapRenderTarget::UnInit` on failure. Stores the result in `m_pMetaBitmap`.

### 0x7FF4E145A60 `ProcessCreate(CMilSlaveHandleTable *, MILCMD_METABITMAPRENDERTARGET_CREATE const *)` (59 lines, opcode 75)
`desktop = CComposition::GetDesktopTargetNoAddRef()`; `CreateInternal(desktop)`. Errors propagate to the command result.

### 0x7FF4E145790 `ProcessUpdate(CMilSlaveHandleTable *, MILCMD_METABITMAPRENDERTARGET const *)` (153 lines)
Re-initialises the meta bitmap when the size or the device changed: `CMetaBitmapRenderTarget::UnInit`, `CMetaBitmapRenderTarget::Init` with the new rectangle, and `GetRenderInterface` on the desktop window.

### 0x7FF4E145B60 `ProcessSetTransform(...)` (48 lines, opcode 76)
Looks up the transform resource (`CMilSlaveHandleTable::GetResource(h, type)`), replaces the notifier registration (`UnRegisterNotifierInternal(old)`, `RegisterNotifier(new)`) and stores it. The transform is applied to the visual group during `Render`.

### 0x7FF4E145CF8 `ProcessSetColorTransform(...)` (48 lines, opcode 77)
Same pattern for the colour transform resource.

### 0x7FF4E145BF8 `ProcessUpdateParams(CMilSlaveHandleTable *, MAGN_UPDATE_TEXTURES_PARAM const *)` (49 lines, opcode 78)
Forwards the matrix part of the parameter block to `CMilMatrixTransformDuce::ProcessUpdate` and stores the colour parameters (`m_scale*` doubles at +0x80..+0x98, `m_flags98`). `MAGN_UPDATE_TEXTURES_PARAM` is the magnifier's per-frame texture update (other group).

### 0x7FF4E146638 `ProcessSetFilterList(...)` (35 lines, opcode 80)
Replaces the render-parameter filter list (the visual group of filter effects): `GetResource`, notifier update, store.

### 0x7FF4E145D90 `AddRndrParam(MilVisualRenderParameter *)` (56 lines) and 0x7FF4E146604 `FindRenderParameter(type, UINT *index)` (24 lines)
Adds a render parameter to m_renderParams (or replaces the one of the same type) and finds one by type.

### 0x7FF4E145190 `Render(bool *changed)` (238 lines)
1. `desktop = CComposition::GetDesktopTargetNoAddRef()`; the meta bitmap is the destination.
2. `CDrawingContext::BeginFrame` on the meta bitmap's context, `CDrawingContext::DrawVisualTree` of the visual group (`CMilVisualGroupDuce::AddRenderParameters` adds the filter parameters, see `FindRenderParameter`), `EndFrame`.
3. `*changed` reports whether the visual tree had changed since the last capture.

### 0x7FF4E145F40 `CompleteCaptureResponse(IMilServerChannel *channel, UINT64 token, LONG *status)` (399 lines)
The capture reply (`MILCMD 74`): computes the stride (`HrCalcDWordAlignedScanlineStride`) and buffer size (`HrGetRequiredBufferSize`), allocates the reply buffer (`WPF::HrAlloc`), copies the meta bitmap's texture contents (`CMetaBitmapRenderTarget::GetBits` per display, through `CaptureBits`), and sends the response on the channel (`MilMessageCaptureBitsReply`).

### 0x7FF4E145E54 `CaptureResponseFailure(IMilServerChannel *, UINT64, LONG)` (47 lines)
Sends a reply with the failure status and no pixels.

### 0x7FF4E145B50 `ProcessInvalidate(...)` (12 lines, opcode 71 for the meta target) 
Marks the meta bitmap dirty; returns 0.

### 0x7FF4E146770 `IsOfType(MIL_RESOURCE_TYPE)`
`type == 0x23` (TYPE_OFFSCREENRENDERTARGET).

## Constants
| Value | Meaning |
|---|---|
| 0x23 (35) | `TYPE_OFFSCREENRENDERTARGET` (from udwm `milcore.h`) |
| 0x3FF0000000000000 | double 1.0 (initial parameter values) |
| 75, 76, 77, 78, 80 | command opcodes (create, set transform, colour transform, update params, filter list) |
| 74 | capture bits (`CompleteCaptureResponse`) |
| `MILCMD_METABITMAPRENDERTARGET_*` | command struct family (see udwm §5 for opcodes) |

## Relationships
- Base: `CRenderTarget`. Owns: `CMetaBitmapRenderTarget` (meta bitmap, see its doc), render-parameter array, `CPreComputeContext`.
- Uses: `CComposition::GetDesktopTargetNoAddRef`, `CSlaveHWndRenderTarget::GetRenderInterface`, `CDrawingContext`, `CMilVisualGroupDuce`, `CMilMatrixTransformDuce`, `CMilSlaveHandleTable`, `IMilServerChannel` (reply).
- Client: udwm's full-screen magnifier (`CFullScreenMagnifier`, see udwm docs §5 and `docs/dwmcore.md`).

## Open questions
1. The four `1.0` doubles at +0x80..+0x98 and their use in the colour transform: confirm with `ProcessUpdateParams` and `Render` (lines 65-302).
2. `Render`'s `changed` rule and the `CPreComputeContext` lifetime: read the Render listing.
3. `CompleteCaptureResponse` (399 lines): the stride and buffer alignment rules; the reply message layout (`MilMessageCaptureBitsReply`, other group).
4. Object size and allocation site (`CRenderTargetManager` or `CComposition`).

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

Fields: +0x40 colour transform, +0x48 transform (both registered), +0x50/+0x54 float offset, +0x58 `DynArray<MilVisualRenderParameter>`,
+0x78 `IMILRenderTarget *` (the `CMetaBitmapRenderTarget`), +0x88 `m_fInvalid`, +0xA8 `MAGN_UPDATE_TEXTURES_PARAM` (int x, y, four doubles),
+0xD0 `MAGN_ADAPTERTEXTURES` (0xD0 bytes), +0x1A0 `CMilVisualGroupDuce *`. `Render` swaps the root's colour transform, transform, offset and
render options for the frame. Oddities kept: the parameter pops and `RemoveRenderParameters` overwrite a failure `hr` in the cleanup;
`ProcessUpdate` returns without translating when it had to create the bitmap. Rendering needs layer 9's `CDrawingContext`.
The precompute context at +0x38 is not created here and is not deleted yet (layer 9).

## Re-implementation (layer 10)

`MAGN_UPDATE_TEXTURES_PARAM` is `{int x, y; double scaleX, scaleY, dx, dy}`, and `ProcessUpdateParams` stores `S_11 = scaleX`, `S_22 = scaleY`, `DX = dx`, `DY = dy`.
It is not "the first four values of a 3x2 matrix": the pseudocode's targets are `cmd+0x08`, `+0x20`, `+0x28`, `+0x30`. Copying in order gave a singular matrix, and every
bitmap brush in the magnifier failed with `MILERR_NONINVERTIBLEMATRIX` (line 2056 of `CHwBitmapColorSource`). `Redirection_OffscreenUpdateParams` guards it.

`Render` ran on the VM with the Magnification API (a 2x view of a window): the result matches the original's. The constructor sets all four doubles to 1.0, as the original does.

## OpenDWM: the slicer (PORT10)

10240's magnifier target has a slicer (`../../docs/magnifier-plan.md` §8; 10240 `CMagnifierRenderTarget` 0x1800ED54C,
0x1800ED280, 0x1800EE130, 0x1800EE260, 0x1800EE340): after each presented frame, a rectangle of the screen goes into the
next cell of the textures. Ours keeps it in `m_slicer` at +0x1A8 (the object grew from 0x1A8 to 0x1D0 bytes):

| Offset (in `m_slicer`) | Field | Meaning |
|---|---|---|
| +0x00 | `RECT rcSource` | in the desktop target's coordinates (the screen's) |
| +0x10 | `cSlices` | how many slices |
| +0x14 | `cFramesBetween` | presented frames let pass between two slices |
| +0x18 | `iSlice` | the next slice; only new textures reset it |
| +0x1C | `cFramesWaited` | |
| +0x20 | `HRESULT hr` | a failure stops the slicer; `StopSlicer` returns it |
| +0x24 | `bool fRunning` | |

- `ProcessSetSlicer` (OpenDWM's opcode `0x4F43`, 10240's 111): keeps the parameters and starts it.
- `Present` (the `CRenderTarget` slot +0x50, which `CRenderTargetManager::Present` calls for the off-screen targets
  after the displays present): once the frames between have passed, slice `i` goes to cell (cx × (i mod n),
  cy × (i div n)), n = texture width ÷ cx (`GetSliceCell`), through `Slice` → `CMetaBitmapRenderTarget::SliceFrom`.
  After the last slice, or a failure, it stops. It returns S_OK either way: a frame's present never fails for it.
- `StopSlicer(UINT *pcSlices)`: stops it; its HRESULT, and the slices taken. Called for the capture command's bit 1.
- `NotifyInvalidDisplaySet` (+0x58): a running slicer fails with `MILERR_DISPLAYSTATEINVALID`.
- `ProcessCreate` and `ProcessUpdate` (new textures) stop it and start the count again (`ResetSlicer`).
- Not as 10240: a slice that fails is kept as the result (10240 stops without saying why); a rectangle wider than the
  texture fails with `E_INVALIDARG` (10240's kernel never lets one through); 10240's refusal while `CComposition+0xD0`
  is set has no counterpart.

Windows 7 never sends `0x4F43`; without a running slicer `Present` returns at once. `Redirection_OffscreenSlicer` and
`Redirection_SliceCells` test it; the VM check is the magnifier plan's §8.4 step 5.
