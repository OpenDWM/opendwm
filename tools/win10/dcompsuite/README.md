# dcompsuite

A Win32 DirectComposition client that shows every feature of Windows 10 10240's DirectComposition API, one labelled
cell each, on eleven pages. It runs the same under any DWM, so two runs can be compared pixel for pixel: OpenDWM's
against Windows' own (`docs/dcomp-plan.md` §10, "dcompsuite"). A test tool, not a module of OpenDWM: its own CMake
project, the static CRT (no runtime to install in a VM), built apart from the superbuild.

```
cmake -S tools/win10/dcompsuite -B build/dcompsuite -A x64
cmake --build build/dcompsuite --config Release      ->  build/dcompsuite/Release/dcompsuite.exe
```

## The pages

| # | Page | What it covers |
|---|---|---|
| 1 | Surfaces | formats (BGRA, RGBA, FP16), alpha modes, partial and repeated updates, atlases, Direct2D drawing, `Scroll`, `SuspendDraw`, large and virtual surfaces (`Resize`, `Trim`), `SetContent` |
| 2 | Sources | swap chains for composition (alpha modes, presents, `Present1` dirty rectangles, surface handles), surface factories (WARP, Direct2D), `CreateSurfaceFromHwnd`, dwmapi #147's shared thumbnail visual, Windows 8's device, a second device |
| 3 | Visual tree | offsets, order, removal, depth, 400 visuals, transform parents, composite, interpolation, border, opacity and backface modes |
| 4 | 2D transforms | translate, scale, rotate, skew, matrix (and its elements), groups, nesting, a transform with a clip |
| 5 | 3D transforms | effect groups' 3D transforms, perspective, nesting, 3D with opacity, clips, children and swap chains |
| 6 | Clips, opacity | rectangle clips, rounded corners, nested and turned clips, effect-group opacity |
| 7 | Animation | cubic and sinusoidal segments, repeats, ends, begin times, every kind of animatable property; triggers and scalars through 10240's private device interface (`IDCompositionDesktopDevicePartner3`; on build 10240 only, they fail elsewhere) |
| 8 | Filter effects | `IDCompositionDevice3`'s effects: blur, brightness, colour matrix, shadow, hue, saturation, turbulence, transfers, arithmetic composite, affine transform, chains |
| 9 | Blend modes | all 26, the card under a turned and toned copy of itself |
| 10 | Composite modes | all 13 and the arithmetic composite, the card and a diamond of it; `SOURCE_IN` with a larger source, an explicit destination and the inputs swapped |
| 11 | Targets, debug | topmost and non-topmost targets, a GDI child window, heat maps, redraw regions, debug counters, the device's own calls |

Each cell has an id (`surface.atlas`, `t3d.back`), a title, what it should show, and its result: `built`, `FAILED`
with the failing call, `dynamic` for a cell that moves while shown, and notes (a call's result, a time). `--list f`
writes them all.

## Running it

```
dcompsuite [--page N] [--still] [--seconds S] [--layout f.json] [--capture f.bmp] [--delay ms]
           [--capture-all dir] [--at x,y] [--list f.txt] [--cells id,id,...]
```

`--still` makes a screenshot after 3 s deterministic but for the dynamic cells (animations at rest, swap chains
presenting once). `--layout` writes the page's cells with their canvases in screen coordinates, results and notes, and the page's
commit result: what the comparison reads. `--capture-all dir` steps through every page and captures each through GDI (fine on Windows' DWM; in
the VM use `vm_suite.ps1`, which captures the VM's screen). `--cells` builds only the cells named, to find one that
disturbs its page. Keys: Left/Right, PageUp/PageDown, 1-9, 0 and - for the pages, F5 rebuilds, Esc quits. The window
has no frame: a click on a tab shows its page, and the two buttons at the tab row's right end minimize and close it.

## In a VM

```
powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\dcompsuite\vm_suite.ps1' -Name opendwm"
powershell -ExecutionPolicy Bypass -Command "& 'tools\win10\dcompsuite\vm_suite.ps1' -Name genuine -Dwmapi C:\Windows\System32\dwmapi.dll.orig"
python -I tools\win10\dcompsuite\report.py shared\dcompsuite\genuine shared\dcompsuite\opendwm -o report.html --labels "Windows 10240,OpenDWM"
```

`vm_suite.ps1` uses the 10240 VM, or the LTSC 2021 one with `-Vm 19041`. It copies the exe to `C:\Users\Public\dsuite\<Name>\`, runs each page in the logged-on user's session and
captures the screen once it is still: `shared\dcompsuite\<Name>\page-NN.png`, `page-NN.json` and `run.txt` (the guest's
DWM before and after, the failed cells). It tests whichever DWM runs; switch with `dwmswitch` (elevated, in the guest).
For Windows' own DWM pass `-Dwmapi`: Windows' `dwmapi.dll` is copied beside the exe, so the suite never pairs OpenDWM's
dwmapi with Windows' DWM (the root `AGENTS.md`, "No mixed stacks"; dwmapi is not a KnownDLL on 10240).

`report.py` cuts each cell's canvas (16 pixels around it) from both screens and rates it: **same** (at most 0.2% of
the pixels differ by more than 24 in a channel, mean under 2), **close** (at most 3%: edges, rounding), **differs**,
**dynamic** (shown, not compared) or **build** (built in one run only). The report is one HTML file with both crops
and their difference for every cell, filterable by rating; the summary goes to stdout. Needs Pillow and numpy.
Windows 10 19045's own DWM draws `fx.scaled` in some runs and leaves it empty in others (cause unknown).
