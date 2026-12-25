# HwCaps

**Base:** none · **Implements:** none · **Size:** not applicable (static helper; the argument is a `CDirect3DCaps`)
**Source:** `export/classes/HwCaps.c` (1 function, 14 lines)

## Purpose
`HwCaps` is a namespace-style helper that decides whether an adapter's Direct3D caps are good enough for the **Level 1 device** (the minimum the composition engine accepts). It is called from `CD3DDeviceLevel1::TestLevel1Device`, and from the tier test of `GraphicsAccelerationTier` (`CheckTier1_0SpecificCaps`).

## Methods

### HwCaps::CheckDeviceLevel1(CDirect3DCaps const &caps) `0x7FF4E0F8BE0`
Returns `0` (S_OK) when the caps pass, else `0x80004005` (E_FAIL, `2147500037` decimal in the code). The device fails when any of these holds (indices are DWORD indices into `CDirect3DCaps`, byte offsets in brackets):
- `caps[16] != 0 && caps[17] == 0` ([+0x40 non-zero and +0x44 zero]): a required capability flag pair is set without its partner;
- `caps[18] != 0` ([+0x48 non-zero]): a disallowed capability is set;
- `caps[9] < 2` ([+0x24 < 2]);
- `caps[10] < 2` ([+0x28 < 2]).

The fields `caps[9]` and `caps[10]` are set to 8 by `CDirect3DCaps::Initialize` for feature levels 9_1 and above and to 0 below (see `CDirect3DCaps.md`), so the check rejects adapters below feature level 9_1.

## Constants
- `0x80004005` (E_FAIL) for a failed check (`2147500037`).

## Relationships
- Called by `CD3DDeviceLevel1::TestLevel1Device` (the caller then calls `CD3DRegistryDatabase::DisableAdapter` on failure) and by `CheckTier1_0SpecificCaps` (`_global.c`), which is the tier-1 callback of `GraphicsAccelerationTier::GetTier`.

## Open questions
1. The names of the flags at caps+0x40, +0x44, +0x48 are unknown (they are set to 0 by `CDirect3DCaps::Initialize`, so the check passes unless a later stage sets them). Find the writer.

## Re-implementation (layer 7a)
`src/HwCaps.h/.cpp` · tests: Device_WarpInit.

The field comments and `static_assert`s in `src/HwCaps.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

