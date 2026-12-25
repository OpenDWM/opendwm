# Assessor

The composition assessment: decides from a description of the machine whether the DWM can be expected to compose fast enough.
`DwmpGetAssessment` (#118, `0x7FF70F62984`) builds one on the stack and calls `GetAssessmentInternal`; `dwm.exe`'s
`CDwmAppHost::DoAssessment` is the only caller (`../dwm/docs/dwm.md` §7), first with transparency, then without. Everything is
local arithmetic: no registry, no port. `src/Assessor.h`, `src/Assessor.cpp`.

No base class, no vtable. Not exported as a class; every method is private except `GetAssessmentInternal`.

## Layout (`0x20` bytes)

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | `const _DWM_ASSESSMENT_INPUT *` | `m_pInput` | The caller's input |
| `+0x08` | `double` | `m_dBandwidth` | `uBandwidth / 1000.0` |
| `+0x10` | `double` | `m_dVideoMemoryMB` | `cbVideoMemory * 2^-20` |
| `+0x18` | `double` | `m_dEffectiveWidth` | The width of a 4:3 display with the display's area (below) |

`DwmpGetAssessment` reserves `0x28` bytes of stack for it; the code uses `0x20`.

## `_DWM_ASSESSMENT_INPUT` (`0x28` bytes)

Every field is read as unsigned 32 bits (the conversions are `cvtsi2sd` from a zero-extended 64-bit register).

| Offset | Name | Use |
|---|---|---|
| `+0x00` | `cbSize` | At least `0x28` |
| `+0x04` | `dwVersion` | Must be 0; read twice (lines `0xED` and `0x115`) |
| `+0x08` | `fWithTransparency` (guess for the name) | Selects the odd drag-move polynomials; adds `2 * cx * cy` to the video memory need |
| `+0x0C` | `cDisplays` | Above 1 selects the multi-display polynomials |
| `+0x10` | `cTotalPixels` | Three desktops' worth must fit in half the video memory |
| `+0x14` | `cBytesPerPixel` | Multiplies the memory need and the drag-move cost (`dwm.exe` passes 4) |
| `+0x18`, `+0x1C` | `cxDisplay`, `cyDisplay` | The display (order does not matter: max and min are taken) |
| `+0x20` | `uBandwidth` (guess) | Divided by 1000, then in MB: the per-second budget the drag-move cost is measured against. `dwm.exe` calls it `uTier0` |
| `+0x24` | `cbVideoMemory` | Bytes of video memory. `dwm.exe`'s `uTier1` |

## Constants

| Address | Name | Value |
|---|---|---|
| `0x7FF70F6B8F8` | `c_allowedMemoryBudgetFraction` | 0.5 |
| `0x7FF70F6B900` | `c_targetFramesPerSecond` | 30.0 |
| `0x7FF70F6B908` | `c_gpuBudget` | 0.65 |
| `0x7FF70F6B910` | `c_assumedAspectRatio` | 4/3 (`1.3333333333333333`) |
| `0x7FF70F6B940` | `c_dragMovePolynomials[4]` (`QuadraticPolynomial`: `a, b, c` doubles, `a x² + b x + c`) | `{0.4594, 18.783, 196}`, `{0.4594, 1538.1, 196}`, `{0.7061, 23.377, 196}`, `{0.7061, 1922.5, 196}`, indexed by `(cDisplays > 1 ? 2 : 0) | (fWithTransparency != 0)` |
| (inline) | `IsCloseDouble`'s tolerance | `1.1920928955078125e-05` (100 × `FLT_EPSILON`) |

## Methods

| Address | Method | Behaviour |
|---|---|---|
| `0x7FF70F629F0` | `GetAssessmentInternal(_DWM_ASSESSMENT_INPUT *const, BOOL *)` | `E_INVALIDARG` with `DoStackCapture` at line `0xE3` (null result), `0xE4` (null input), `0xE8` (`cbSize < 0x28`), `0xED` (version not 0). Fills the fields; `m_dEffectiveWidth` is `max(cx, cy)` when `min * 4/3` is close to it, else `sqrt(min * max * 4/3)`. Clears `*pf`, reads the version again (line `0x115` if it changed), then `*pf = EvaluateCompositionAssessment()` |
| `0x7FF70F62AEC` | `EvaluateCompositionAssessment` | `x = m_dEffectiveWidth`; cost `= x*a*x + x*b + c`; load `= cost * cBytesPerPixel / (m_dBandwidth * 1024 * 1024) * 30`. Fails if not `0.65 >= load` (NaN fails), then if `CheckVideoMemory` or `CheckSystemMemory` fails |
| `0x7FF70F6291C` | `CheckVideoMemory` | `m_dVideoMemoryMB * 1024 * 1024 * 0.5 >= (double)(UINT32)((3 * cTotalPixels + (fWithTransparency ? 2 : 0) * cy * cx) * cBytesPerPixel)`: the pixel arithmetic wraps at 32 bits |
| `0x7FF70F62BAC` | `CheckSystemMemory` | `NtQuerySystemInformation(SystemBasicInformation, 0x40 bytes)`; false on failure or a zero page size; true when `NumberOfPhysicalPages > (PageSize + 0x1FFFFFFF) / PageSize` (64-bit), i.e. more than 512 MB |
| `0x7FF70F628F0` | `IsCloseDouble(a, b)` | `|a - b| < 1.1920928955078125e-05` |

Every comparison is a `comisd` with `jb`/`jbe`, so a NaN fails it; `/src` writes them in the forms that are false for NaN.

## Tests

`Diff_Assessment` (`tests/LocalApiTests.cpp`): the checks with ETW on and off; a grid of 12 displays × 7 video memory sizes × 7
system memory states × both transparencies × 98 bandwidths (finer below 4000), one result character per call; each field at 9 extreme
values. Identical to the original.

## Open questions

- The names of `+0x08` and `+0x20` (from `dwm.exe`, which reads them from WinSAT: `../dwm/docs/dwm.md` §7).
