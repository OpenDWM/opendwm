# TGlyphCacheSlaveRun (template family `TGlyphCacheSlaveRun<N, CGlyphCacheSlaveRunM>`)

**Base:** `CGlyphCacheSlaveRun…` (the bitmap storage of one run, `N` glyphs per run) · **Implements:** none · **Size:** not recovered from the ctor (the run object is allocated by the face; the `N = 8/12/16` instantiations differ in their storage class: `CGlyphCacheSlaveRun16`, `…256`, `…4096`)
**Source:** export/classes/TGlyphCacheSlaveRun.c (4 functions: `SetBitmap` for N = 16, 12 and 8, and the destructor for N = 12). Owner: `CMilSlaveGlyphCache.md`.

## Purpose
A run is the unit of glyph storage in the server-side glyph cache: a fixed-size block of glyph bitmap slots covering `N` consecutive glyph ids (the instantiations are 8, 12 and 16 glyphs per run, with bitmap-table classes of 16, 256 and 4096 entries). The cache uses the run index `glyphId / N` to find it. Each slot holds a `GlyphBitmap` (coverage bitmap plus metrics); `SetBitmap` stores or clears one slot and keeps the run's count of occupied slots up to date.

## Methods
### `SetBitmap(UINT glyphIndex, const GlyphBitmap *bitmap)` (`TGlyphCacheSlaveRun<16,CGlyphCacheSlaveRun4096>::SetBitmap` 0x7FF4E0F17C0; `<12,…256>` 0x7FF4E0F1880; `<8,…16>` 0x7FF4E0F1930)
1. `slot = glyphIndex mod N` (the pseudocode uses the run-local index).
2. If `bitmap != NULL`: store the bitmap in the slot (the storage class copies or takes the glyph coverage data); the count of occupied slots (`+0x80` in the 12-run layout, DWORD) is incremented if the slot was empty.
3. If `bitmap == NULL` (remove): the slot is cleared, the count decremented if it was occupied.
4. Returns `HRESULT` (0 on success; allocation failures of the storage class propagate with `DoStackCapture`).
The three instantiations differ only in the slot count and the storage class.

### `~TGlyphCacheSlaveRun<12,CGlyphCacheSlaveRun256>()` (0x7FF4E0F1A70): releases the slot storage and the run object.

## Constants
- Glyphs per run: 8, 12, 16.
- Storage classes: `CGlyphCacheSlaveRun16`, `CGlyphCacheSlaveRun256`, `CGlyphCacheSlaveRun4096` (the bitmap tables; their layouts are in the glyph cache classes, not in this group).
- Occupied count at `+0x80` (run layout; see open questions).

## Relationships
- Owner: `CMilSlaveGlyphCache` (`ProcessAddBitmaps` / `ProcessRemoveBitmaps` call `SetBitmap` with the run chosen by glyph id).
- Read by: `CMilSlaveGlyphCache::GetBitmaps` (glyph runs at render time).
- Realisation: `GlyphBitmap` (group 2/4).

## Open questions
1. The run object's size and the exact offsets of the slot table and the occupied counter (`+0x80` used in the remove path) were not mapped; the run classes are not in this group.
2. The rule for picking the run size for a glyph index (the cache chooses the run class by range) is in `CMilSlaveGlyphCache`; confirm there.
