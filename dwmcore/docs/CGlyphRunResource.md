# CGlyphRunResource

**Base:** `CMilSlaveResource` · **Implements:** none (its drawing goes through `IDrawingContext::DrawGlyphRun`) · **Size:** 0x78 bytes (120) (factory type 0x14, `AllocClear(120)`, `CResourceFactory.md`; ctor 0x7FF4E0F3BAC, dtor 0x7FF4E0F1E68)
**Source:** export/classes/CGlyphRunResource.c (12 functions). Commands: opcode 84 (`MILCMD_GLYPHRUN_CREATE`, header 20 bytes + data), 85 (`MILCMD_GLYPHRUN_ADDREALIZATION`, 16 bytes), 86 (`MILCMD_GLYPHRUN_REMOVEREALIZATION`). udwm: `CText.cpp` (structs `MILCMD_GLYPHRUN_CREATE` = `{Type, Handle, hGlyphCache, Reserved=1, fKnownFace}` and `MILCMD_GLYPHRUN_ADDREALIZATION` = `{Type, Handle, Reserved, FaceHandle}`).

## Purpose
A glyph run: a list of glyphs (indices, positions, advances) for one text run, referencing a glyph cache (`CMilSlaveGlyphCache`) and the faces (realisations) it needs. Drawn by `CDrawingContext::DrawGlyphRun` (instruction 114, with a brush). The run keeps its glyph data in a `CGlyphRunStorage` and the list of realised faces (realisation = a face and its scale; `AddRealization`, `RemoveRealization`). Text is created by udwm's `CText` (`CText::UpdateGlyphRun`).

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x20 | `CGlyphRunStorage` | m_storage | glyph data (indices, offsets, advances), initialised from the create command by `InitStorage(this+32, cmd, cbData+20)` |
| +0x38 | `DWORD` | m_realizationCount | (`this+56`, number of realisations; the 2-element inline array is at +0x60) |
| +0x40 | `DynArrayImpl<0>` (0x20 B) | m_realizations | realisation list (`CGlyphRunRealization` pointers, 8 bytes; inline buffer +0x60 for 2 entries) |
| +0x38 (alt) | `CMilSlaveGlyphCache*` | m_pCache | the glyph cache (`this[7]` = +0x38 in the create path: `GetResource(…, 17)`) |
| +0x78 | | (end) | sizeof 0x78 |

Note: the create path stores the cache at `this[7]` (+0x38) and the realisation count is kept in the same area as in the pseudocode; the exact union of these fields is an open question.

## Vtable
Slot 6 `IsOfType` (0x7FF4E0F1540; `t == 20`), `GetBounds(CRectF *, const CBaseMatrix *)` (0x7FF4E0D4F30), `InspectScaleQuality(double, double, double, double)` (0x7FF4E0D5034), `GetAvailableScale(float *, float *, UINT *, UINT *, UINT64 *, CGlyphRunRealization …)` (0x7FF4E0D5130), `Disable()` (0x7FF4E0F1B54).

## Methods
### 0x7FF4E0F3728 `ProcessCreate(handles, cmd, data, cbData)` (opcode 84)
1. `cache = GetResource(handles, cmd+8, 17)` (glyph cache, type 17). Missing → `0x88980403`, `DoStackCapture(…)`, error exit.
2. `InitStorage(this+0x20, cmd, cbData + 20)` (copies the glyph data from the command and the following bytes into `m_storage`; failure → error exit).
3. `m_pCache = cache` (the previous one is released first if present).
4. The `fKnownFace` flag (`cmd+16`) is stored in the storage; return 0.

### 0x7FF4E0F3C0C `ProcessAddRealization(handles, cmd)` (opcode 85)
`AddRealization(faceId = cmd+12, scale = cmd+8)` (the Reserved DWORD is the scale or quality index, see open questions). `v4 == -2003304311` (a specific "not supported/ already present" result) is tolerated; other failures → `DoStackCapture(v4, 0xAF)`.

### 0x7FF4E0F3C5C `AddRealization(UINT a, UINT b)`: appends a realisation (`CGlyphRunRealization` for face `b`, scale `a`) to the list (`DynArrayImpl<0>::AddMultipleAndSet`). Returns 0, or `-2003304311` when the realisation exists.

### 0x7FF4E14FC00 `ProcessRemoveRealization(handles, cmd)` (opcode 86): `RemoveRealization(cmd+8)` (failure → `DoStackCapture(hr, 0xCA)`).
### 0x7FF4E14FC48 `RemoveRealization(UINT id)`: removes the realisation with that id from the list (shift), decrements the count.
### 0x7FF4E0D4F30 `GetBounds(CRectF *out, const CBaseMatrix *m)`: the run's glyph bounds transformed by `m` (from the storage's glyph metrics).
### 0x7FF4E0D5130 `GetAvailableScale(float *sx, float *sy, UINT *…, UINT *…, UINT64 *…, CGlyphRunRealization *…)`: chooses the realisation (scale) closest to the requested transform (the cached realisation whose scale covers the requested one).
### 0x7FF4E0D5034 `InspectScaleQuality(double, double, double, double)`: whether the requested scale is well covered by the realisations (used to decide whether to add a realisation).
### 0x7FF4E14FC48 / 0x7FF4E0F1B54 `Disable()`: marks the run unusable (no drawing; the realisations are kept).
### 0x7FF4E0F1E68 `~CGlyphRunResource()`: releases the realisations, the storage, the cache reference, `~CMilSlaveResource()`.

## Constants
- Opcodes 84 (create), 85 (add realisation), 86 (remove realisation). udwm `MilCmdGlyphRunCreate` = 84, `MilCmdGlyphRunAddRealization` = 85.
- Glyph cache category: type 17 (0x11) exact.
- Errors: `0x88980403` (missing cache), `-2003304311` (realisation already present, tolerated on add), `DoStackCapture` at lines 0xAF, 0xCA.

## Relationships
- Uses: `CMilSlaveGlyphCache` (`CMilSlaveGlyphCache.md`, `GetBitmaps`), `CGlyphRunStorage` (group 2/4), `CGlyphRunRealization`, `DynArrayImpl<0>`.
- Used by: `CDrawingContext::DrawGlyphRun` (instruction 114 via `CMilSlaveRenderData`), udwm `CText`.

## Open questions
1. The meaning of the command's Reserved DWORD for add-realisation (`cmd+8` vs `cmd+12`): the code passes `cmd+8` as the first argument to `AddRealization` and `cmd+12` as the second; udwm's struct names the DWORD at +8 `Reserved` and the DWORD at +12 `FaceHandle`. Confirm the argument order in the asm.
2. The create command's `cbData + 20` size passed to `InitStorage` implies a 20-byte fixed header plus the glyph data; confirm the layout in `CGlyphRunStorage`.
3. Field offsets +0x38 (cache vs realisation count) overlap in the pseudocode; check the asm before implementing.
