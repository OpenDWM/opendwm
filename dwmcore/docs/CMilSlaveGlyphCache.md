# CMilSlaveGlyphCache

**Base:** `CMilSlaveResource` · **Implements:** none (its face and run objects are the realisation) · **Size:** 0x98 bytes (152) (factory type 0x11, `AllocClear(152)`, `CResourceFactory.md`; ctor is the factory's `CMilSlaveGlyphCache` leaf, dtor 0x7FF4E119110, `Reset` 0x7FF4E119144)
**Source:** export/classes/CMilSlaveGlyphCache.c (9 functions). Commands: opcode 82 (`MILCMD_GLYPHCACHE_ADDBITMAPS`) and 83 (`MILCMD_GLYPHCACHE_REMOVEBITMAPS`), 16-byte header `MILCMD_GLYPHCACHE_BITMAPS` plus glyph records (udwm `CGlyphCache.cpp`). Templates: `TGlyphCacheSlaveRun.md`.

## Purpose
The server-side glyph cache for text: a table of **faces** (font faces, indexed by a 16-bit face id), each holding glyph bitmaps for one or more sizes (`TGlyphCacheSlaveRun<…>` runs, sized for 8, 12 and 16 glyphs per run). udwm adds glyph bitmaps to the cache (`CGlyphCache::Add`) and removes them; glyph runs (`CGlyphRunResource`, opcode 84) reference the cache and a face. Glyph bitmaps are rasterised by udwm (GDI/DirectWrite) and uploaded here as 1-bit or 8-bit coverage.

## Command layout
Opcode 82/83 header (`MILCMD_GLYPHCACHE_BITMAPS`, 16 bytes): `Type` (+0), `Handle` (the cache, +4), `FaceHandle` (+8, the face id), `GlyphCount` (+12, number of glyph records). The records follow: `GlyphCount` records of `{WORD glyphIndex, …, bitmap size/pitch}`; the bitmap data is at the end of the block, each glyph's bitmap is `((width + 7) >> 3) × height` bytes (checked against the record: `(*(v14+7)+7)>>3 ≤ *(v14+9)`). For 83 (remove) the records are glyph indices only.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x20 | `DynArrayImpl<0>` (0x20 B) | m_faceList | list of faces: the array data at +0x20, cap at +0x3C, count at +0x38 (`(this+32)` in the pseudocode; faces are `CMilSlaveGlyphCache` face objects with 8-byte pointers) |
| +0x20 (alt) | | | the pseudocode uses `this[4]` (+0x20) as the face-pointer table for `CreateFace`; the face table is the array at +0x20 with count at `this[14]` (+0x70) |
| +0x68 | `DWORD` | m_faceCapacity | `this[13]` (cap of the face-pointer array) |
| +0x70 | `DWORD` | m_faceCount | `this[14]` (number of face slots) |
| +0x90 | `QWORD` | m_faceCreateCount | `this[18]`, incremented by each `CreateFace` (used as a generation counter) |

Notes: the face table is accessed both as `this[4]` (data pointer, the object's 8-byte entries) and through the `DynArrayImpl<0>` at +0x20 (the array struct holds the data pointer at +0x20 and its count at +0x38). The two views describe the same table; the face-pointer table is indexed by face id (`this[4][faceId]`).

## Vtable
Slot 6 `IsOfType` (0x7FF4E0F1550; `t == 17`), `GetFaceFlags(uint)` (0x7FF4E0D50B0), `GetFaceSignature(uint)` (0x7FF4E0D5260), `GetBitmaps(GLYPH_BITMAP_REQUEST *)` (0x7FF4E0F2250, the lookup used by glyph runs at render time), `CreateFace(uint faceId, ushort flags)` (0x7FF4E0F3960).

## Methods
### 0x7FF4E0F3808 `ProcessAddBitmaps(handles, cmd, data, cbData)` (opcode 82)
1. `face = cmd+8`; `count = cmd+12`. `count > 0xFFFF` or `face ≥ 0x10000` or `face > m_faceCount` → `0x88980403` (line not traced), error exit.
2. If `face ≥ m_faceCount` or `m_faceList[face] == NULL`: `CreateFace(face, 0)` (failure → exit).
3. For each of the `count` records: validate the glyph record size against `cbData` (bitmap bytes, offsets), then `TGlyphCacheSlaveRun::SetBitmap(run, glyphIndex, glyphBitmap)` on the run that holds the glyph (16-, 12- or 8-glyph run by glyph id range) (failure → exit).
4. Return 0.

### 0x7FF4E0F1CC0 `ProcessRemoveBitmaps(handles, cmd, data, cbData)` (opcode 83)
1. `face = cmd+8` must be `< m_faceCount` with a non-null face (else `0x88980403`, line not traced).
2. For each glyph index in the data: `TGlyphCacheSlaveRun<16,…>::SetBitmap(run, glyph, NULL)` (clears the bitmap).
3. If the run is now empty (`run.+0x80 == 0`), free the run (`m_faceList[face] = NULL`).

### 0x7FF4E0F3960 `CreateFace(UINT faceId, USHORT flags)`
1. `++m_faceCreateCount` (`this[18]`) (generation counter).
2. Allocate the face object (`CMilSlaveGlyphCache` face, `Alloc` through `g_pProcessHeap`, line not traced); on failure `E_OUTOFMEMORY` with `DoStackCapture(hr, 0x225)`.
3. Store it in the face table at `faceId`, growing the table with `DynArrayImpl<0>::AddMultipleAndSet` if `faceId ≥ m_faceCount` (overflow → `DoStackCapture(hr, 0x22B)`).
4. Return 0 (the face is set up with `flags`; the face's `GetFaceFlags` returns them).

### 0x7FF4E0F2250 `GetBitmaps(GLYPH_BITMAP_REQUEST *req)`: for the requested glyphs of a face, returns the cached bitmaps (run lookup by glyph id); used at render time by glyph runs. Body not traced.
### 0x7FF4E0D50B0 `GetFaceFlags(faceId)` / 0x7FF4E0D5260 `GetFaceSignature(faceId)`: the face's flags and signature (a hash of the font face identity, used for cache keys).
### 0x7FF4E119144 `Reset()`: releases all faces and runs, clears the table (used when the cache is reused).
### 0x7FF4E119110 `~CMilSlaveGlyphCache()`: `Reset()`, free the table, `~CMilSlaveResource()`.

## Constants
- Opcodes 82 (add), 83 (remove). Header 16 bytes. Glyph index is a WORD.
- Run sizes: 8, 12 and 16 glyphs per run (`TGlyphCacheSlaveRun<8,CGlyphCacheSlaveRun16>`, `<12,…256>`, `<16,…4096>`).
- Type 17 (0x11) exact.
- Errors: `0x88980403` (bad face or count or record size), `E_OUTOFMEMORY` (`DoStackCapture` 0x225), `DoStackCapture` 0x22B.

## Relationships
- Runs: `TGlyphCacheSlaveRun.md` (the per-size run templates).
- Glyph runs: `CGlyphRunResource.md` (type 20; `ProcessCreate` gets the cache by handle with type 17).
- udwm: `CGlyphCache` (add/remove, `CText`).
- Factory: type 0x11.

## Open questions
1. The face object's class (the `CreateFace` allocation and its vtable) is not named here; the face holds the run list and flags (its layout is not recovered).
2. The exact record format (the glyph record size fields at offsets 7 and 9 of the record) must be transcribed from the asm before implementing.
3. The two views of the face table (`this[4]` and the `DynArrayImpl` at +0x20) need to be confirmed as one table.
