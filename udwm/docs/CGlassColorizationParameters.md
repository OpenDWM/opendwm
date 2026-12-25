# CGlassColorizationParameters

**Base:** none (POD, no vptr) · **Implements:** none · **Size:** 0x1C bytes (7 DWORDs; from `GetEffectiveGlassColorizationParameters` which copies 0x18 bytes plus MaxPower at +0x18)
**Source:** `../shared/dll/udwm/export/classes/CGlassColorizationParameters.c` (6 functions)
**Live copy:** `CDesktopManager+0x2D0` (`this+720`). Temporaries are stack objects in `SetGlassColorizationColorResource` and in `CTopLevelWindow` (CTopLevelWindow.c:1041).

## Purpose
The colorization settings for glass: the colour, an afterglow colour, three percentage balances, the glass reflection
intensity and the opaque-blend flag. Values come from the `HKCU\Software\Microsoft\Windows\DWM` registry (see
`DwmpReadColorizationParameters` / `DwmpPersistColorizationParameters` in _global.c). The class turns a window's colour
into the effective colour for that window (`AdjustWindowColorization`), converts colours to scRGB for dwmcore, and
broadcasts a colour-change message (`Apply`).

## Field layout
| Offset | Type | Registry name | Default (ResetToDefaults) | Used by |
|--------|------|---------------|---------------------------|---------|
| +0x00 | DWORD (ARGB) | ColorizationColor | 0xFF409EFE (-12542210) | GetColor_scRGB, AdjustWindowColorization, DwmpCalculateColorizationColor |
| +0x04 | DWORD (ARGB) | ColorizationAfterglow | 0x00000000 | GetAfterglow_scRGB, DwmpCalculateColorizationColor |
| +0x08 | int (%) | ColorizationColorBalance | 27 | CGlassColorizationResources::Update (scalar 0x20); overwritten by AdjustWindowColorization as `floor(100*alpha+0.5)` |
| +0x0C | int (%) | ColorizationAfterglowBalance | 0 | Update (scalar 0x28); overwritten by AdjustWindowColorization with `100*v9` |
| +0x10 | int (%) | ColorizationBlurBalance | 73 | Update (scalar 0x30); overwritten by AdjustWindowColorization with `100*v10` |
| +0x14 | int (%) | ColorizationGlassReflectionIntensity | 50 | not sent by Update; scales the glass reflection opacity through `CDesktopManager::GetAdjustedEnvironmentMapOpacity` (`× value/50`) |
| +0x18 | int | ColorizationOpaqueBlend (also written as ColorizationMaxPowerOpaqueBlend) | 0 | Apply, GetEffective (opaque mode flag) |

## Methods
### `CGlassColorizationParameters::CGlassColorizationParameters()` — 0x7FF72FA3CE4
Calls `ResetToDefaults`. The decompile returns an uninitialised pointer; the real return is `this`.

### `void CGlassColorizationParameters::ResetToDefaults()` — 0x7FF72FA3CFC
`+0x00 = 0xFF409EFE`, `+0x04 = 0`, `+0x08 = 27`, `+0x0C = 0`, `+0x10 = 73`, `+0x14 = 50`, `+0x18 = 0`.

### `void CGlassColorizationParameters::AdjustWindowColorization(const GpCC *colour, float factor, bool opaqueMode, bool noFactor)` — 0x7FF72FA4128
Inputs: `colour` is a DWORD ARGB (the union GpCC is used as a 32-bit colour); `factor` is the frame's float (`frame+0x4E4`, index 313, passed by CTopLevelWindow); `opaqueMode` = `MaxPower != 0` (from GetEffective); `noFactor` = caller flag (0 from CTopLevelWindow:1041 and SetGlass; 1 for the call at CTopLevelWindow:7255).

1. `c = NormalizesRGBColor(colour)` (RGBA floats in [0,1]).
2. `S = NormalizesRGBColor(this+0x00)` (ColorizationColor RGB).
3. `v9 = (this[3] / 100) * (1 - c.a)`; `v10 = (this[4] / 100) * (1 - c.a)` (uses the input alpha, before premultiply).
4. `Premultiply(c)`.
5. Blend towards `S` and opaque, with weight `t = (this[2] / 100) * factor`, i.e. ColorizationColorBalance (+0x08) as a fraction, times the frame factor. Recovered from the disassembly: `xmm4 = (float)[rdi+8] / 100.0f * xmm10(factor)`. It is computed before `Premultiply` and survives the call in `xmm4`, which Hex-Rays treats as clobbered, hence the unassigned variable.
   `out.a = (1 - t) * c.a + t`, `out.rgb = (1 - t) * c.rgb + t * S.rgb`.
6. `Unpremultiply(out)`, `PacksRGBColor(out, this+0x00)`: this+0x00 becomes the new ARGB colour.
7. `if (opaqueMode) v10 = 0; else if (!noFactor) v10 = 1 - (1 - v10) * factor;`
8. `this+0x08 = floor(100*out.a + 0.5)`; `this+0x0C = floor(100*v9 + 0.5)`; `this+0x10 = floor(100*v10 + 0.5)`.

After the call the three balance fields hold the effective percentages that Update will send.

### `void CGlassColorizationParameters::GetAfterglow_scRGB(D3DCOLORVALUE *out) const` — 0x7FF72FA4644
`NormalizesRGBColor(this+0x04)` then `sRGBColorToscRGBColor` into `out`.

### `void CGlassColorizationParameters::GetColor_scRGB(D3DCOLORVALUE *out) const` — 0x7FF72FA4674
`NormalizesRGBColor(this+0x00)` then `sRGBColorToscRGBColor` into `out`.

### `void CGlassColorizationParameters::Apply(bool a2, bool a3, bool a4, bool a5)` — 0x7FF72FB79B8
Called from `CDesktopManager::ApplyColorizationParameters` (CDesktopManager.c:1403) with `a2 = (IsFeatureEnabled(0) == 0)`, `a3 = DM+0x17`, `a4`/`a5` from the caller.
1. `if (MaxPower == 0 && a2) MaxPower = 1`.
2. If `!a4`:
   a. If `a3`: `DwmRegSetDword(HKCU, L"Software\\Microsoft\\Windows\\DWM", L"ColorizationMaxPowerOpaqueBlend", MaxPower)`.
   b. If `!a5`: `DwmpPersistColorizationParameters(this)` (writes all seven registry values).
   c. `wParam = 0`; `DwmpCalculateColorizationColor(this, &wParam)` (ARGB result).
   d. `BroadcastSystemMessageW(0xB2, &recipients (= 8, BSM_APPLICATIONS), WM_DWMCOLORIZATIONCOLORCHANGED (0x0320), wParam, lParam = MaxPower)`.

`0xB2` decodes as BSF_POSTMESSAGE (0x10) | BSF_FORCEIFHUNG (0x20) | BSF_ALLOWSFW (0x80) | BSF_IGNORECURRENTTASK (0x02).

## Constants, strings, registry values, messages
- Registry key `Software\Microsoft\Windows\DWM` (HKCU). Value names: ColorizationColor, ColorizationAfterglow, ColorizationColorBalance, ColorizationAfterglowBalance, ColorizationBlurBalance, ColorizationGlassReflectionIntensity, ColorizationOpaqueBlend, ColorizationMaxPowerOpaqueBlend.
- Message 0x0320 (WM_DWMCOLORIZATIONCOLORCHANGED), broadcast flags 0xB2, recipients 8.
- Colour helpers in _global.c: `NormalizesRGBColor`, `PacksRGBColor`, `sRGBColorToscRGBColor`, `Premultiply`, `Unpremultiply`, `DwmpCalculateColorizationColor`.
- `GammaLUT_sRGB_to_scRGB` (256 floats at 0x7FF72FE33F0, read with peek.py): `LUT[i] = 255 * sRGB_to_linear(i/255)`. Entries: [0] = 0.0, [1] = 0.0774, [2] = 0.1548, [3] = 0.2322, [255] = 255.0. `sRGBColorToscRGBColor` divides the result by 255.
- Full formulas: the method sections above and `Globals.md` §7 (colour helpers).

## Relationships
- `CDesktopManager` (owner of the live copy at +0x2D0; `SetupColorization`, `ApplyColorizationParameters`, `GetEffectiveGlassColorizationParameters`, `SetGlassColorizationColorResource`).
- `CGlassColorizationResources::Update` (reads ColorBalance, AfterglowBalance, BlurBalance and both colours).
- `CTopLevelWindow` (callers of GetEffective at :1041, SetGlass at :1233 and :7255).
- Registry helpers in _global.c.

## Re-implementation notes
- Keep the struct POD with exact offsets; `static_assert(sizeof == 0x1C)` and the offsets of the seven fields.
- The field order matters for `DwmpPersistColorizationParameters` (it reads a1[0..6] in order).
- `AdjustWindowColorization` overwrites `+0x00`, `+0x08`, `+0x0C`, `+0x10` of the object it is called on (a temporary, not the live copy).
- The `ResetToDefaults` values are used whenever the registry is missing (see SetupColorization).

The balances are read as unsigned 32-bit values: every int-to-float conversion in `AdjustWindowColorization`, `DwmpCalculateColorizationColor` and `CGlassColorizationResources::Update` zero-extends the field (`mov eax, [rdi+0Ch]` then `cvtsi2ss xmm, rax`). All of their arithmetic is single precision.

## Open questions
None open.

Resolved:
1. ~~Blend weight `t` in AdjustWindowColorization~~ resolved from the disassembly: `t = ColorizationColorBalance/100 * factor`. Also from the disassembly: `1 - c.a` and the final `1 - t` use `CLivePreview::ms_opacityGlassSheet` (1.0f) as the literal 1.0.
2. ~~Is ColorizationAfterglow's alpha byte used?~~ resolved: no. udwm passes it through (`NormalizesRGBColor` keeps it in `[3]`, `sRGBColorToscRGBColor` copies `+0x0C` unchanged, and `CGlassColorizationResources::Update` sends it as the colour resource's alpha), and `DwmpCalculateColorizationColor` reads only bytes 4..6. dwmcore then drops it: `CCapturedGlassColorizationParameters::SetscRGBAfterglowColor` (dwmcore 0x7FF4E0B9EDC) scales r, g, b by the afterglow balance and stores alpha 1.0.
3. ~~Consumer of ColorizationGlassReflectionIntensity (+0x14)~~ resolved: `CDesktopManager::GetAdjustedEnvironmentMapOpacity(float o)` (0x7FF72FA8E98) returns `o * intensity / 50` from the live copy (`desk+0x2E4`). `CTopLevelWindow` uses it for the opacity of the glass reflection (environment-map) visuals (CTopLevelWindow.c:893, :2320, :4413). So 50 (the default) leaves the theme's reflection opacity unchanged, 0 hides the reflection and 100 doubles it.
4. ~~Feature 0~~ resolved: SL policy `Microsoft-Windows-DesktopWindowManager-Core-TransparencyAllowed` (see `CDesktopManager.md`). Without it the SKU (e.g. Home Basic) gets opaque frames, which is why `Apply` forces `MaxPower = 1`.
