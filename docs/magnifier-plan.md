# The magnifier on Windows 10

**Status: done.** 10240 and its slicer (§8) 2026-11-27; 19041-19045 (§9) 2026-12-18, colour filters 2026-12-22. The
unabridged log is in `../../opendwm-backups/2026-12-23-plans/`.

Addresses are 10240's unless a module says otherwise.

## 1. Goal

Windows' own `Magnify.exe`, and any other client of the Magnification API, works under OpenDWM as it does under Windows
7's DWM: full screen, lens, docked, inverted colours. Windows 7's code draws it (udwm `CFullScreenMagnifier`,
`CMagnifierControl`, `CMagnifier`; dwmcore's off-screen target) and is unchanged.

## 2. How a magnifier reaches the DWM

| Mode | Kernel → DWM | Ours |
|---|---|---|
| Full screen | SetDesktopTransform, SetDesktopColorTransform | Scale, offset and colour transform of the desktop's root visual |
| Lens, docked | Create, Destroy, colour transform, filter list, shared textures; per frame the sync capture | dwmcore renders the desktop into the client's shared textures, matched by adapter LUID and `HMONITOR` |
| Presenting the lens | none | 10240: the window's DX surface through dwmapi #100 (flag 8) and #133. 19041: FlipEx swap chains |

win32k places the cursor and applies the input transform. From build 15063 its hit tests go through the DWM, with the
magnified point (§9); the cursor's image is the DWM's to blend.

## 3. The messages

Offsets are from the message id.

| Message | 10240 id, size | Windows 7 id, size | What 10240 changed |
|---|---|---|---|
| Create | `0x5E`, 24 | `0x47`, 16 | the desktop id at `+12`; the flag moved from `+12` to `+20` |
| Destroy | `0x5F`, 20 | `0x48`, 12 | the desktop id at `+12` |
| SetWindowColorTransform | `0x60`, 120 | `0x49`, 112 | the desktop id at `+12`; the transform from `+12` to `+20` |
| SetWindowFilterList | `0x61`, 232 | `0x4A`, 232 | at most 25 windows (Windows 7: 26); the desktop id at `+224` |
| SetWindowSharedTextures, SetSlicerDestinationTextures | `0x62`, 232 | `0x4B`, 224 | at most 6 entries of 32 bytes (Windows 7: 8 of 24) from `+32`; the desktop id at `+224`; an entry's `+24` is the slicer's stereo eye |
| UpdateWindowSharedTextures, sync | `0x63`, 76; reply 44 | `0x4C`, 64; reply 40 | a BOOL at `+56`, so Windows 7's `+56` QWORD moved to `+64`; a BOOL at `+72` (slicer). The reply gained a DWORD at `+40` |
| SetDesktopColorTransform | `0x65`, 112 | `0x4E`, 104 | the desktop id at `+4` |
| SetDesktopTransform | `0x66`, 28 | `0x4F`, 20 | the desktop id at `+4` |
| SetWindowSlicer | `0x68`, 44 | none | new |

- **Texture entries** are `{handle, LUID, HMONITOR}`, dwmcore's `MAGN_ADAPTERTEXTURE`, after a header `{count, format,
  width, height}` at `+16`. The count is the client's, unclamped.
- **The sync reply:** `+4` HRESULT, `+8` a section flag, `+24` count, `+28` format, `+32` width, `+36` height. The kernel
  does not check the reply id.

## 4. Decisions

1. **The desktop id is cut**, as 10240's own udwm ignores it.
2. **Two ops of the translator, data in the rows:** `OpExcise` cuts bytes out of a payload, `OpMagnifierTextures` makes
   Windows 7's texture list and drops one with a stereo eye.
3. **The slicer** was left out at first; §8 replaced this.
4. **Nothing above the translator changes** for the ordinary messages.
5. **A filter list of 26 or more windows** loses its 26th. Accepted: `Magnify.exe` sets none.

## 5. Not known

Whether 10240's own DWM shows a desktop's magnification on the secure desktop. It does not matter here (decision 1).

## 6. Testing on a VM

The modes: `HKCU\Software\Microsoft\ScreenMagnifier` (`MagnificationMode` 1 docked, 2 full screen, 3 lens;
`Magnification`; `Invert`). The lens follows real input (`mouse_event`), not `SetCursorPos`. Magnify runs with UIAccess, so
a user's `taskkill` is refused; Win+Esc closes it.

## 7. Where the code is

`dwm/src/platform/Messages<build>.inl` and `Translate.*`; udwm `CFullScreenMagnifier`, `CMagnifierControl`, `CMagnifier`;
dwmcore `CSlaveOffScreenRenderTarget`, `CMetaBitmapRenderTarget`, `CHwSurfaceRenderTarget::CopyRectTo`; dwmapi
`DxRedirection.cpp`. The probe is `tools/win10/sliceprobe/`.

## 8. The slicer

### 8.1 What it is

A screen capture in the magnifier's pipeline. The DWM copies one rectangle of the composed screen into the next cell of
the client's textures, once per presented frame or every n-th, so the result is a filmstrip of what was shown. No program
in the binaries we have uses it.

### 8.2 How 10240 does it

`NtUserSlicerControl(hwnd, op, data, cb)`, a system call without an export and without a privilege check:

| op | data | to the DWM |
|---|---|---|
| 0, 1 | none | Create, Destroy |
| 2 | `{count ≤ 6, format, width, height}`, then 32-byte entries `{LUID, HMONITOR, shared handle, flags}` | the lens's texture list; an entry's `+24` = 2 × bit 0 of its flags, a stereo eye |
| 3 | `{left, top, right, bottom, slices, frames between}` | `0x68`, the 24 bytes at `+20` |
| 4 | written back: `+0` HRESULT, `+16` a section handle, `+24` the slices taken | the sync capture with `+72` = 1; the reply's `+40` is the slices taken |

- dwmcore copies at x = w × (i mod n), y = h × (i div n), with n = texture width ÷ w, on the GPU, into the texture of the
  display's adapter.
- New textures stop the slicer and reset the count. A display change fails a running one with
  `MILERR_DISPLAYSTATEINVALID`. A capture with the slicer flag renders nothing: it stops the slicer and replies at once.

### 8.3 Decisions

1. **Two OpenDWM kernel messages:** `0x4F000017` MagnSetWindowSlicer (`0x68` without the desktop id, 36 bytes) and
   `0x4F000018` MagnCaptureRTBits (Windows 7's capture and the slicer BOOL at `+64`; the reply is Windows 7's 40 bytes and
   the slices taken at `+40`). Every Windows 10 capture takes the second form. udwm takes both only from the kernel.
2. **A texture list with a stereo eye is dropped:** our dwmcore has no stereo.
3. **udwm** sends dwmcore `MilCmdMetaBitmapRenderTargetSetSlicer` (`0x4F43`).
4. **dwmcore** slices after the displays have presented. Unlike 10240, a failed slice is reported, and a rectangle wider
   than the texture fails with `E_INVALIDARG`.
5. **Windows 7 is unchanged:** its kernel sends neither message.

### 8.4 Steps

All done: (1) translator, (2) udwm, (3) dwmcore, (4) docs, (5) the VM, with `tools/win10/sliceprobe/`: 20 slices of its own
animated window in one texture, saved as a BMP.

### 8.5 The system call's number

It is a position in an alphabetical table, so servicing moves it: `0x144B` on RTM, `0x144C` on the VM.
`sliceprobe/svctable.py` reads the guest's own table. A wrong number reaches another function and returns FALSE without a
last error.

### 8.6 Stereo: not supported

Stereoscopic desktops run through the whole of 10240's renderer (a `StereoContext` per draw). Ours is Windows 7's, which
has none. The one visible difference: a list that asks for an eye is ignored, where 10240 takes it and leaves the texture
empty.

## 9. Builds 19041-19045

- **The messages are 10240's, one id up:** `0x5F`-`0x64`, `0x66`, `0x67`, `0x69`, in §3's layouts.
- **The lens presents through FlipEx** swap chains on child windows, which needed nothing new.
- **Colour filters** (`0x6C`, Settings and Win+Ctrl+C) become OpenDWM's `0x4F000025`. udwm keeps the filter beside the
  magnifier's own colour effect and gives the desktop their product, the filter first.
- **Dropped:** `0x6A` and `0x6B`, the "smooth edges" option, which is an edge-smoothing shader (xBR) in 19041; ours stays
  linear. `0x6D` and `0x6E`, the DWM following the cursor itself; Magnify sends its own offsets all the same.
- **Hit tests are magnified** (2026-12-24, build 209). `CSpatialProcessor::HitTest` (win32kbase `0x1C001ED18`) moves the
  point by the magnifier's input transform before it asks the DWM (`AddMagnificationOutputTransform`, win32kfull
  `0x1C010D780`), and takes the desktop's magnification out of the transform it gets back
  (`MagpRemoveTransformOutputMagFac`, `0x1C000C578`). udwm compared that point with unmagnified window rectangles, so
  under full-screen zoom input went to the wrong window. `MitHitTest` now converts it back, by the kernel's own transform
  (`NtUserMagGetContextInformation`, class 4), and puts the magnification into its answers. dwmcore's regions are
  magnified already and still get win32k's point.
- **No input transform, no magnified point:** win32k then asks with the desktop's own point, so the zoom factor alone
  does not say which one it is.
  DirectComposition content is then hit at the wrong place, under Windows' DWM just the same (`inputprobe`, 2x zoom,
  2026-12-24).
- **The text cursor** was a black box with a white I-beam on Windows 10. win32k's image of a monochrome cursor has Windows
  7's alpha inverted there, 10240 included: dwmredir picks the blend by the build (`CMilWindowContext.md`, `UpdateSprite`).
- **Tested on 19041:** Magnify full screen, its toolbar's buttons at 200-400%, a caption drag at 200%, 25 s of quick moves
  and clicks; the I-beam at 100% and 200%.
- **19041's own DWM no longer slices** (it reports 0 slices). OpenDWM keeps 10240's slicer. On the serviced guest the
  system call is `0x1503`; win32u.dll exports the stub, so read it there.
