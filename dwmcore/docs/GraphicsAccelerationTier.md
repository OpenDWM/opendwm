# GraphicsAccelerationTier

**Base:** none · **Implements:** none · **Size:** not applicable (a static function plus a table)
**Source:** `export/classes/GraphicsAccelerationTier.c` (1 function, 33 lines)

## Purpose
`GraphicsAccelerationTier::GetTier` classifies the hardware into a **graphics acceleration tier** from the adapter's Direct3D caps. The result is a DWORD that the composition engine uses to decide how much of the hardware path it may enable (group 5 and 7 consult it). The table of requirement rows is `g_rgTierRequirements` (`0x7FF4E18D6A0`).

## Tier rows
The table is a sequence of **10-DWORD rows** (40 bytes each). Each row describes one requirement and is checked in order:

| Row | Address | Fields used by the code | Requirements |
|---|---|---|---|
| 1 | `0x7FF4E18D6D0` | `+0x00` flag (1), `+0x04` minimum for caps[3] (0), `+0x08` minimum for caps[2] (0), `+0x10` callback (`CheckTier1_0SpecificCaps`, `0x7FF4E0F8D80`) | caps[3] >= 0 and caps[2] >= 0 and callback returns true |
| 2 | `0x7FF4E18D6F8` | `+0x00` flag (1), `+0x04` minimum for caps[3] (2), `+0x08` minimum for caps[2] (2), `+0x10` callback (`CheckTier2_0SpecificCaps`, `0x7FF4E0F8D9C`) | caps[3] >= 2 and caps[2] >= 2 and callback returns true |

The row stride is 40 bytes; the code walks `v6 += 10` DWORDs. `+0x00` of row `k` is the flag byte checked as `!*(BYTE*)row` (both rows have the flag set, so the first comparison is skipped in practice). The compare against the previous row's last DWORD (`row[-1]`, the first argument `this`) is also skipped in practice.

Callbacks:
- `CheckTier1_0SpecificCaps(caps)` = `HwCaps::CheckDeviceLevel1(caps) >= 0` (returns true when HwCaps passes).
- `CheckTier2_0SpecificCaps(caps)` = `caps[9] >= 4 && caps[6] != 0` (index 9 is 8 for feature level >= 9_1; index 6 is 1 after `CDirect3DCaps::Initialize`).

## Methods

### GraphicsAccelerationTier::GetTier(uint, CDirect3DCaps const &caps) `0x7FF4E0F8CEC`
`v5 = 1`. Loop while `v5 < 3`: check row `v5` (the rows above, row 1 first). If any test fails, stop with `v5` unchanged; otherwise `v5++` and move to the next row.
Return `g_rgTierRequirements[10*v5 - 10]` (the DWORD at byte offset `40*(v5-1)` of the table, i.e. the start of row `v5`):
- row 1 fails (`v5 = 1`): returns `g_rgTierRequirements[0]` = `0`;
- row 1 passes, row 2 fails (`v5 = 2`): returns `g_rgTierRequirements[10]` = `0x10000` (65536);
- both rows pass (`v5 = 3`): returns `g_rgTierRequirements[20]` = `0x20000` (131072).

So the tier is `0`, `0x10000` or `0x20000`. The first parameter (`uint`) is not used in the comparisons (its only test is skipped by the flag, see above).

## Constants
- Tier values: `0` (no acceleration), `0x10000` (tier 1: Feature Level 9_x-class hardware), `0x20000` (tier 2: Feature Level 10 with `caps[9] >= 4`).
- Row data as dumped from the binary (DWORD): row 1 at `0x7FF4E18D6D0` = `1, 0, 0, 0, <callback CheckTier1_0SpecificCaps>`; row 2 at `0x7FF4E18D6F8` = `1, 2, 2, 0, <callback CheckTier2_0SpecificCaps>`. The table entries used as results are `0` (`0x7FF4E18D6A0`), `0x10000` (`0x7FF4E18D6C8`) and `0x20000` (`0x7FF4E18D6F0`).

## Relationships
- Uses `CDirect3DCaps` (`CDirect3DCaps.md`) and `HwCaps::CheckDeviceLevel1` (`HwCaps.md`).
- The device stores its own tier (`CD3DDeviceLevel1+0x1218`: 2, 4 or 5), which is a different enumeration (see `CD3DDeviceLevel1.md`); the caller of `GetTier` is not in this group (group 5/7 display code). Identify it.

## Open questions
1. Who calls `GetTier` and what they do with `0`, `0x10000` and `0x20000` (group 5 composition/desktop code).
2. Row fields `+0x04`, `+0x08` were compared against caps[3] and caps[2]; the DWORD `1` at row offset `+0x00` for both rows is the flag. Confirm the meaning of the trailing DWORDs of the rows (not referenced here).

## Re-implementation (layer 7a)
`src/GraphicsAccelerationTier.h/.cpp` · tests: Device_WarpInit (tier 2).

The field comments and `static_assert`s in `src/GraphicsAccelerationTier.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- `g_rgTierRequirements` (`0x7FF4E18D6A0`) has 40-byte rows: tier, minimum video memory (30 MB / 120 MB), an ignore flag, the minimum pixel and vertex shader versions and a check callback (`CheckTier1_0SpecificCaps` `0x7FF4E0F8D80`, `CheckTier2_0SpecificCaps` `0x7FF4E0F8D9C`).
