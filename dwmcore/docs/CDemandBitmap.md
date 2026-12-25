# CDemandBitmap
**Base:** `CSystemMemoryBitmap` (and so `CBitmap`) · **Implements (views):** `IMILBitmap` [+0x10, own table `CDemandBitmap::vftable{for IMILBitmap}` @ `0x7FF4E1789D0`; overrides `Lock` at slot 9], `IDWMCBitmapThis` [+0x18], `IDWMPixelFormat` [+0x20], `IWICBitmap` [+0x28, CClientMemoryBitmap's table], `IMILResourceCache` [+0x30], `CMTALock` [+0x70, own table] · **Size:** 0x128 bytes in the original (`HrCreateBitmapFromSource` allocates it); 0x130 in `/src` (the §16.4 fix adds `m_pRetired`)
**Source:** export/classes/CDemandBitmap.c (9 functions)

## Purpose
A bitmap whose pixels come from an `IMILBitmapSource` **on demand**: no pixel data is kept until a client locks a region. `Lock` finds (or fetches) a cached band of rows that covers the requested rows, merges it into a sorted list of bands, and then locks the requested sub-rectangle of that band as an ordinary `CBitmap` lock. The band cache is the object's own list of `BitmapEntry` records (rows `[top, bottom)` plus a row-major buffer), so memory use follows what has been read.

It is used for large or decoded-on-demand images (the bitmap pixels are never fully materialised). It shares `CSystemMemoryBitmap`'s size/format/palette state (filled from the source by `CBitmap::HrInitDataFromBitmapSource`).

Lifetime: the source is `AddRef`'d in `HrInit` and `Release`d in the dtor; the entry list is freed in the dtor (each entry's buffer with `GpFree`, the entry with the process heap).

## Field layout (real object)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00..+0x107 | | (CSystemMemoryBitmap / CBitmap) | width `+0xB8`, height `+0xBC`, format `+0xC8`, premult `+0xCC`, colour space `+0xD0`, stride `+0x108` (set by `HrInit`), lock state `+0xE0` |
| +0x100 | `BYTE*` | (CSystemMemoryBitmap pixel pointer) | unused by this class (stays NULL) |
| +0x110 | `IMILBitmapSource*` | m_pSource | `AddRef`'d in `HrInit`, `Release`d in dtor; NULL in ctor |
| +0x118 | `UINT` | m_bandRows | band granularity: `height / 0x60` (= height / 96), set in `HrInit`; used as the read-ahead size |
| +0x120 | `BitmapEntry*` | m_entries | head of the sorted (ascending `top`) doubly linked list of cached bands; NULL in ctor |

### BitmapEntry (0x20 bytes, from the process heap, zeroed on creation)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `BitmapEntry*` | next | next entry (higher rows) |
| +0x08 | `BitmapEntry*` | prev | previous entry; NULL for head |
| +0x10 | `LONG` | top | first row covered (inclusive) |
| +0x14 | `LONG` | bottom | one past the last row covered (exclusive) |
| +0x18 | `BYTE*` | data | `(bottom - top) * stride` bytes, allocated with `WPF::HrMalloc`/`GpMalloc`, freed with `GpFree` |

### LockState (stack, 0x18 bytes; passed to the cache functions)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `IMILBitmapSource*` | src | the source to fetch from; NULL means "do not fetch" (see Lock) |
| +0x08 | `UINT` | width | rectangle width (pixels) |
| +0x0C | `UINT` | stride | row stride (bytes) |
| +0x10 | `LONG` | top | first requested row |
| +0x14 | `LONG` | bottom | one past the last requested row |

## Vtable
- `{for CMILCOMBase}` @ `0x7FF4E177DC0`: slot 3 (+0x18) `scalar deleting destructor` `0x7FF4E165CB0`; slot 4 `CBitmap::HrFindInterface`; slot 5 (+0x28) `HrInit(IMILBitmapSource*)` = `0x7FF4E165DB0`; slot 6 (+0x30) folded no-op (`xor eax,eax`).
- `{for IMILBitmap}` @ `0x7FF4E1789D0`: all CBitmap entries except slot 9 (+0x48) `CDemandBitmap::Lock` `0x7FF4E165E54`. `CopyPixels` (+0x38) is CBitmap's, which itself calls `Lock` through the vtable, so demand loading also serves `CopyPixels`.
- `{for CMTALock}`: deleting destructor thunk (adjustor{112}).

## Methods
### 0x7FF4E165C30 `CDemandBitmap::CDemandBitmap(void)` (ctor)
`CSystemMemoryBitmap::CSystemMemoryBitmap(this)`; views to this class; `m_pSource = NULL` (+0x110); `m_entries = NULL` (+0x120); `m_bandRows = 0` (+0x118).

### 0x7FF4E165CF0 `CDemandBitmap::~CDemandBitmap(void)`
```
restore views
for (e = m_entries; e; e = next) { next = e->next; GpFree(e->data); HeapFree(e) }
if (m_pSource) m_pSource->Release()                              // +0x110
CSystemMemoryBitmap::~CSystemMemoryBitmap(this)
```

### 0x7FF4E165DB0 `HRESULT CDemandBitmap::HrInit(IMILBitmapSource *src)` (CBitmap slot 5 override)
```
if (!src) { hr = E_INVALIDARG; DoStackCapture(hr, 76); return hr }
hr = CBitmap::HrInitDataFromBitmapSource(this, src, NULL)      // DoStackCapture 81 (0x51) on failure
if (hr >= 0) hr = HrCalcDWordAlignedScanlineStride(m_width, m_format, &m_stride)   // DoStackCapture 88 (0x58)
if (hr >= 0) {
    m_pSource = src
    m_bandRows = m_height / 0x60
    src->vt[1]()                                               // AddRef
}
return hr
```
(The source is taken before the stride is computed in the decompile order; the stride result is stored in `+0x108`.)

### 0x7FF4E165E54 `HRESULT CDemandBitmap::Lock(WICRect const *rc, ULONG flags, IMILBitmapLock **out)` (IMILBitmap slot 9)
```
hr = CBitmap::HrCheckPixelRect(real, rc, &r)                    // DoStackCapture 150 (0x96) on failure
LockState ls = {
    src    = (flags & 1) || r.left != 0 || r.right != width ? m_pSource : NULL,
    width  = width (+0xB8),        // actually the source of "width" in the decompile is +0xA8 of the view = real +0xB8
    stride = m_stride (+0x108),
    top    = r.top, bottom = r.bottom,
}
hr = HrGetCacheEntry(real, &ls, &entry)                         // DoStackCapture 185 (0xB9) on failure
bpp = bits per pixel of m_format (table in CBitmap.md)
data = entry->data + (r.left * bpp) / 8 + m_stride * (r.top - entry->top)
if (((r.left * bpp) & 7) != 0)  -> CBitmap::HrLockUnaligned(real, w, h, fmt, premult, cs,
                                     (r.left*bpp)&7, r.right*bpp - r.left*bpp, m_stride, cb, data, flags, out)
                                  // DoStackCapture 255 (0xFF) on failure
else                            -> CBitmap::HrLock(real, w, h, fmt, premult, cs, m_stride, cb, data, flags, out, 0)
                                  // DoStackCapture 233 (0xE9) on failure
cb = (h ? m_stride * (h-1) + (w*bpp+7)/8 : 0)                  // as in CBitmap::HrLock callers
```
The lock refers to the entry's buffer directly; the entry is not pinned by this function (see Open questions).

### 0x7FF4E1661B0 `HRESULT CDemandBitmap::HrGetCacheEntry(LockState *ls, BitmapEntry **out)`
Returns the single entry covering `[ls.top, ls.bottom)`, fetching and inserting the missing band(s). Loop at most twice (a second insertion failing returns `E_FAIL` `0x80004005`):
```
*out = NULL
loop:
    (e_top, e_bot) = HrLookupCacheEntries(ls)                    // entries containing ls.top and ls.bottom
    if e_top && !e_bot:  v10 = e_top->bottom; v11 = min(ls.bottom + bandRows, height)
    elif e_top && e_bot && e_top == e_bot: *out = e_top; return S_OK   // fully cached
    elif e_top && e_bot:  v10 = e_top->bottom; v11 = e_bot->top
    elif e_bot && !e_top: v10 = max(ls.top - bandRows, 0); v11 = e_bot->top
    else:                 v10 = max(ls.top - bandRows, 0); v11 = min(ls.bottom + bandRows, height)
    ls2 = { ls.src, ls.width, ls.stride, v10, v11 }
    hr = HrGetDataFromSource(real, &ls2, &newEntry)               // DoStackCapture 392 (0x188) on failure
    hr = HrInsertCacheEntry(real, ls, newEntry)                  // DoStackCapture 398 (0x18E) on failure, frees newEntry
```
Notes: the read-ahead is one band (`m_bandRows`) on each side of the request, clipped to the bitmap. The `e_top`/`e_bot` lookups use `ls.top` and `ls.bottom` (`ls.bottom` is the exclusive end, so the lookup for `bottom` uses `(top, bottom]`).
(Hex-Rays lines: `v11 += this[70]` is `min(bottom + bandRows, height)`.)

### 0x7FF4E166364 `HRESULT HrLookupCacheEntries(LockState *ls, BitmapEntry **pTop, BitmapEntry **pBottom)`
Walks the list from `m_entries` (ascending): an entry is `pTop` if `top_row >= e.top && top_row < e.bottom`; it is `pBottom` if `bottom_row > e.top && bottom_row <= e.bottom`; stops early when both are found, or when `ls.bottom < e.top` (sorted list). Always returns S_OK.

### 0x7FF4E1663BC `HRESULT HrInsertCacheEntry(LockState *ls, BitmapEntry *ne)`
```
for each existing entry e in list order:       HrMergeCacheEntries(ls, e, ne)       // DoStackCapture 0x1E9 (489) on failure
for each existing entry e (sorted):            if (e.top >= ne.top && e.bottom <= ne.bottom) { unlink e; GpFree(e.data); HeapFree(e) }
insert ne into the sorted list before the first entry with e.top > ne.top
```
So a new band absorbs the overlapping existing rows (merged into `ne`) and drops entries fully inside it. The merge keeps the **existing** data for overlapping rows (`HrMergeCacheEntries` copies the existing band in full and only the non-overlapping parts of the new band).

### 0x7FF4E1664E4 `HRESULT HrMergeCacheEntries(LockState *ls, BitmapEntry *a, BitmapEntry *b)`
Two cases; `a` is the existing entry, `b` the new one (`ls.stride` = row bytes):
- If `b.top` in `(a.top, a.bottom]`: `b` grows at the top: new buffer = `a.data` (all rows of a) followed by the rows of `b` from `a.bottom` to `b.bottom`; `b.data` replaced (old freed), `b.top = a.top`. (`DoStackCapture` 586, 596, 601, 602; `E_OUTOFMEMORY` on `GpMalloc` NULL.)
- If `b.bottom` in `[a.top, a.bottom)`: `b` grows at the bottom: new buffer = rows of `b` from `b.top` to `a.top` followed by all rows of `a`; `b.bottom = a.bottom` (DoStackCapture 621, 631, 636).
Otherwise nothing changes. Size overflows are checked against `0xFFFFFFFF` (`E_ARITHMETIC_OVERFLOW`).

### 0x7FF4E166748 `HRESULT HrGetDataFromSource(LockState *ls, BitmapEntry **out)`
```
rect = {X = 0, Y = ls.top, Width = ls.width, Height = ls.bottom - ls.top}      // WICRect
cb = ls.stride * rows   (<= 0xFFFFFFFF; DoStackCapture 687 on overflow)
hr = WPF::HrMalloc(0, ls.stride, rows, &buf)
if (ls.src) hr = ls.src->vt[7](ls.src, &rect, ls.stride, cb, buf)   // CopyPixels from the source (failure capture line not read)
e = HeapAlloc(0x20); memset 0; e.data = buf; e.top = ls.top; e.bottom = ls.bottom
*out = e
```
With `ls.src == NULL` (write-only full-width lock) the buffer is not filled: the caller overwrites it.
Other DoStackCapture lines: 666 (top range), 670 (width range), 677 (bottom < top), 682 (rows range).

## Constants
- `DoStackCapture` lines: 76 (0x4C, HrInit null), 81 (0x51), 88 (0x58), 150 (0x96), 185 (0xB9), 233 (0xE9), 255 (0xFF), 283 (0x11B, lookup failure), 392 (0x188), 398 (0x18E), 489 (0x1E9), 586, 596, 601, 602, 621, 631, 636, 666, 670, 677, 682, 687.
- Band size: `height / 0x60` (96 rows).
- HRESULTs: `E_INVALIDARG` `0x80070057`; `E_OUTOFMEMORY` `0x8007000E` (`GpMalloc` NULL in merge); `E_FAIL` `0x80004005` (second insertion attempt).

## Relationships
- Derived from `CSystemMemoryBitmap`. Uses `IMILBitmapSource` (`CopyPixels`, `AddRef`, `Release`), `CBitmap::HrLock`, `CBitmap::HrLockUnaligned`, `CBitmap::HrCheckPixelRect`, `CBitmap::HrInitDataFromBitmapSource`, `HrCalcDWordAlignedScanlineStride`, `WPF::HrMalloc`, `GpMalloc`, `GpFree`, `WPF::g_pProcessHeap`.
- Callers of `HrLock` in this class: `CDemandBitmap.c:319`; `HrLockUnaligned`: `CDemandBitmap.c:250`.

## Bug fix (dwmcore.md §16.4)
`Lock` hands out a pointer into a band without pinning it, and `HrInsertCacheEntry` frees every band a new band covers.
Read locks overlap (`CBitmapLockState` counts readers), so a second `Lock` can free the band behind a first lock
(confirmed by `CDemandBitmap_OverlappingLocks`). `HrMergeCacheEntries` only frees the new band's own buffer, which no
client holds. `/src` adds `BitmapEntry *m_pRetired` (+0x128): a covered band is freed at once when no lock is
outstanding (`m_lockState` 0), otherwise kept there until a `Lock` finds the bitmap unlocked, or until destruction.

## Open questions
1. Answered: see "Bug fix" above.
2. Answered in layer 3: `LockState::width` is `m_width` (real +0xB8).
3. Answered in layer 3: the read-ahead bounds are implemented from the asm and checked by `Diff_Bitmaps`.
4. `HrGetDataFromSource` with no source (a whole-row write lock) leaves the band uninitialised; correct only when the
   client overwrites the rectangle (kept as in the original).
