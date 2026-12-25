# CHwBitmapCache
**Base:** `CMILCacheableResource` (its `IMILCacheableResource` view at +0x50, the object is stored in a bitmap's `CMILResourceCache` slot, see below) and `CD3DResource`-side fields (`{for CD3DResource}` view at +0x00 per `vtables.txt`) · **Implements:** `IMILCacheableResource` (`CacheAddRef`, `CacheRelease`, `IsValid`), the `CD3DResource` device-resource protocol (`ReleaseD3DResources`) · **Size:** at least 0x1E0 bytes (fields to +0x1C8+8; the last-used source sits at +0x1C8, the cache parameters copy at +0x1D0..+0x21F). Contained nested classes: `CacheEntryList` (0x18+ bytes, own section below) and `FormatCacheEntry` (0x150 = 336 bytes, own section).
**Source:** export/classes/CHwBitmapCache.c (17 functions), CHwBitmapCache__CacheEntryList.c (5), CHwBitmapCache__FormatCacheEntry.c (4)

**Coverage note:** the lookup and choice logic (`RetrieveFromBitmapSource`, `GetBitmapColorSource`, `ChooseBitmapColorSource`, `CacheEntryList::GetSetBitmapColorSource`, `FormatCacheEntry::GetSetBitmapColorSource`) was read. The shared device-bitmap paths (`GetSharedHandle`, `CreateSharedColorSource`, `CreateColorSourceForTexture`, `TryForDeviceBitmapColorSource`, `TryForLastUsedBitmapColorSource`, `TryForDeviceBitmapOrLastUsedBitmapColorSource`, `KeepOnlyFullValidRealizations`) and `GetCache` / `CHwBitmapCache` ctor/dtor were only located, not read in full.

## Purpose
The **realization cache** of one bitmap on one device. A `CBitmap` keeps a `CMILResourceCache` (`CBitmap+0x30`, see `CMILResourceCache.md`): slot = the device's cache index (`CD3DDeviceLevel1+0x18`, the `CMILResourceIndex` value). Each slot holds one `CHwBitmapCache`, which remembers the `CHwBitmapColorSource` objects (realized textures of this bitmap) keyed by:
1. the **format key** (`CacheParameters.format`, a DXGI format, first DWORD) → a `FormatCacheEntry`;
2. inside a format, the **size/layout key** (`CacheSizeLayoutParameters`, the 0x3C bytes at `CacheParameters+12`) → a record in the `CacheEntryList`, which holds the `CHwBitmapColorSource`.

A request (`GetBitmapColorSource`) returns the source whose key matches (reusing its realization if still valid) or creates a new `CHwBitmapColorSource` and stores it. The last source used is kept (`+0x1C8`) to speed up the next request with the same parameters (the parameters are copied to `+0x1D0`).

## Field layout (as used)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (`CD3DResource` view) | `CHwBitmapCache::vftable{for CD3DResource}` |
| +0x50 | `void*` | vptr (IMILCacheableResource view) | `CHwBitmapCache::vftable{for IMILCacheableResource}` @ `0x7FF4E17B0B8`-family (`CacheAddRef`, `CacheRelease`, `IsValid`), the object is found by `GetResource` at `view - 80` |
| +0x58 | `CD3DDeviceLevel1*` | m_pDevice | device (ctor argument; `CHwBitmapColorSource::Create` uses it) |
| +0x60 | `CBitmap*` | m_pBitmap | the bitmap (`CHwBitmapColorSource::Create` argument) |
| +0x68 | `IMILBitmapSource*` | m_pSourceKey | the source last used for `ChooseBitmapColorSource`; a change resets the format entries (`FormatCacheEntry` at +0x70 is recreated) |
| +0x70 | `FormatCacheEntry` (0x150 bytes) | m_format | the per-format cache (see section); its inner `CacheEntryList` is at `+0x80` |
| +0x1C8 | `CHwBitmapColorSource*` | m_pLastSource | the last source returned by `ChooseBitmapColorSource`; `Release`d when replaced (vt[1]) |
| +0x1D0..+0x21F | `CacheContextParameters`-copy (0x50 bytes) | m_lastParams | copy of the parameters of the last source (`memcpy` in `ChooseBitmapColorSource`) |
| +0x3D8 (DWORD index 126) | `UINT` | m_lastSerial | copy of the request's serial (`a4+40`) when the last source is reused |

## Vtable
- `CHwBitmapCache::vftable{for CD3DResource}` (`0x7FF4E176348`), `{for CMILCacheableResource}` (`0x7FF4E17B0B8`), `{for CMTALock}`-style view not used.
- The `IMILCacheableResource` slots: `CacheAddRef` (returns 0 / `S_OK` after an AddRef), `CacheRelease` (= Release), `IsValid` (the cached source is valid).

## Methods (read)
### 0x7FF4E0BFA1C `HRESULT RetrieveFromBitmapSource(IMILBitmapSource *src, CD3DDeviceLevel1 const *device, CBitmap **outBitmap, CHwBitmapCache **outCache)` (static)
```
*outCache = *outBitmap = NULL
hr = src->QueryInterface(IID_IDWMCBitmapThis, &v)            // is the source one of our CBitmap family?
if (hr >= 0 && v) { hr = v->vt[3](v, outBitmap) (GetDWMCBitmapNoRef); Release(v) }   // DoStackCapture 0x1E1 (481) on failure
if (hr < 0 || !*outBitmap)  res_view = src->QI(IID_IMILResourceCache)   // a source that is not a CBitmap: uses its own cache view
else                        res_view = bitmap + 0x30                       // the CMILResourceCache of the bitmap
if (res_view) {
    hr = res_view->vt[3](res_view, device->m_cacheIndex (+0x18), &v)      // GetResource(index, &cacheObj)
    *outCache = v ? v - 80 : NULL                                           // CHwBitmapCache from its IMILCacheableResource view
}
```
Returns the device's cache object for the source's bitmap (NULL when the source has no cache index, `device+0x18 == -1`: `E_FAIL`-style `0x88980xxx` from the decompile's `-2147467259`).

### 0x7FF4E0C4B50 `HRESULT GetBitmapColorSource(device, src, bitmap, CacheParameters &cp, CacheContextParameters const &ctx, CHwBitmapCache *cache, CHwBitmapColorSource **out, CHwBitmapColorSource **reuse, IMILResourceCache *resCache)`
```
if (cache) { cache->AddRef() }                                                  // use the caller's cache
else hr = GetCache(device, bitmap, resCache, /*create*/ 0, &cache)               // DoStackCapture 0xE6 (230)
if (hr >= 0) hr = ChooseBitmapColorSource(cache, src, cp, ctx, out, reuse)        // DoStackCapture 0xEF (239) on failure
else { *reuse = NULL; hr = CHwBitmapColorSource::Create(device, bitmap, cp, 0, out) // no cache: fresh source; DoStackCapture 0xF9 (249) }
cache->Release()
```

### 0x7FF4E0C4BF0 `HRESULT ChooseBitmapColorSource(IMILBitmapSource *src, CacheParameters &cp, CacheContextParameters const &ctx, CHwBitmapColorSource **out, CHwBitmapColorSource **reuse)`
```
*out = *reuse = NULL
if (m_pSourceKey != src) {                                                       // a different source: reset the formats
    m_format.~FormatCacheEntry(); m_format.FormatCacheEntry()                    // (+0x70)
    m_pSourceKey = src
}
m_format.GetSetBitmapColorSource(&cp, out, reuse)                               // find or prepare the record
if (m_pDeviceList (+0x1C0) != NULL) AddDeviceBitmapColorSourcesToReusableList(reuse)   // device bitmaps: collect the reusable list
if (!*out) {                                                                    // no matching realization: create one
    keepMipmaps = (*reuse && (*reuse)->flag56 & 0x20)
    hr = CHwBitmapColorSource::Create(device (+0x58), bitmap (+0x60), cp, keepMipmaps, out)   // DoStackCapture 0x3C1 (961) on failure
    m_format.GetSetBitmapColorSource(&cp, out, NULL)                             // store the new record
}
if (m_pLastSource == *out) m_lastSerial = ctx.serial (+0x28 of ctx)              // same source as last time: just update
else {
    release old m_pLastSource; if (!cp.flag12 || DoesUseMipMapping(cp.mode)) {    // only remember sources that can be reused
        m_pLastSource = *out (AddRef); memcpy(m_lastParams, &cp, 0x50)
    } else m_pLastSource = NULL
}
```
(The decompile's `v15` is the `flag56 & 0x20` (keep-mipmap) bit of the reusable source.)

### 0x7FF4E0C5298 `TryForLastUsedBitmapColorSource(...)`, 0x7FF4E0C11C0 `TryForDeviceBitmapOrLastUsedBitmapColorSource(...)`, 0x7FF4E0F4B54 `TryForDeviceBitmapColorSource(...)`
Lookup helpers (not read in full): the first tries the device-level bitmap source if `m_pDeviceList` exists, otherwise the last used source when `ctx` matches `m_lastParams` (identity of the parameters and the source serial).
**OpenDWM** (D7c): a device-bitmap source chosen by `TryForDeviceBitmapColorSource` takes the primitive's wrap mode
(`CHwDeviceBitmapColorSource::SetWrapModeForUse`); one that cannot wrap as asked is passed over, and the bitmap gets a
realization of its own.

### Other entries (located, not read)
- `GetCache(device, bitmap, resCache, create, &out)` 0x7FF4E0DDB08: fetches or creates the `CHwBitmapCache` for the device index in the bitmap's resource cache (`GetResource`; `SetResource` a new one if absent).
- Constructor `CHwBitmapCache(CBitmap*, CD3DDeviceLevel1*)` 0x7FF4E0DDC10; destructor 0x7FF4E0DE26C; `ReleaseD3DResources` 0x7FF4E0DE340.
- `CreateColorSourceForTexture` 0x7FF4E0EE0CC, `GetSharedHandle` 0x7FF4E10F2C4, `LookupDeviceBCSInfoById` 0x7FF4E10F2EC, `CreateSharedColorSource` 0x7FF4E10F4FC, `CreateColorSourceForSharedTexture` 0x7FF4E15B96C: the device-bitmap (`CHwDeviceBitmapColorSource`) sharing paths (see `CHwDeviceBitmapColorSource.md`).
- `KeepOnlyFullValidRealizations` 0x7FF4E1165F0 (drops partial realizations, forwarded to both nested lists).
- `AddDeviceBitmapColorSourcesToReusableList` 0x7FF4E15B920.

## CacheEntryList (nested class, `CHwBitmapCache::CacheEntryList`)
A dynamic array (`DynArrayImpl<1>`) of records of **72 bytes** (`0x48`), one per cached size/layout:
| Offset in record | Type | Name | Notes |
|--------|------|------|-------|
| +0x00..+0x3B | `CacheSizeLayoutParameters` (0x3C bytes) | key | copied from `CacheParameters+12` (`memcpy 0x3C`) |
| +0x40 | `CHwBitmapColorSource*` | source | the realized source for this key (`IsValid` decides reuse) |

Array header at `this+0x00` (data), `this+0x18` count (DWORD index 6). Methods:
- `CheckSizeLayoutMatch(record, key)` returns `2` for an exact match of the size/layout key, `1` for a partial match (same layout, different size: the source can be reused after realloc/scale), `0` otherwise.
- `GetSetBitmapColorSource(cp, out, reuse)`: scans the records; an exact record with a valid source (`IsValid`) → returns it in `*out` (copying the realization serial fields `cp+52` and `cp+64` into the source) and removes the record when it becomes a reusable partial; a partial match → reuse candidate; no match → inserts a new record (`AddMultiple(0x48)`, `memcpy 0x3C`), storing `*out` in it.
- Ctor 0x7FF4E0DC80C, dtor 0x7FF4E0DE2F8, `KeepOnlyFullValidRealizations` 0x7FF4E116638 (not read).

## FormatCacheEntry (nested class, `CHwBitmapCache::FormatCacheEntry`)
A binary-search-like chain (heap block of **336 bytes**, 0x150) keyed by the DXGI format (`DWORD` at +0x00). Its `+0x08` links to the next `FormatCacheEntry` for a different format; `+0x10` is the `CacheEntryList` for that format.
- `GetSetBitmapColorSource(cp, out, reuse)`: walks the chain; if the key `cp.format` equals the entry's key, forwards to its `CacheEntryList` (`+0x10`); if the entry's key is 0, it adopts the format; otherwise it allocates the next entry (336 bytes, `FormatCacheEntry::FormatCacheEntry`) and continues.
- Ctor 0x7FF4E0DC7E0, dtor 0x7FF4E0DE2C8, `KeepOnlyFullValidRealizations` 0x7FF4E1165FC (not read).

## Constants
- `IID_IDWMCBitmapThis` `{a6c2852a-805a-481b-9ded-e1215c7fbda2}` @ `0x7FF4E17AD80`; `IID_IMILResourceCache` `{181fa62c-0133-43d4-8d5c-639c3487783f}` @ `0x7FF4E17AD60`.
- Cache index: device `+0x18` (`-1` = not realized on this device).
- Record sizes: `CacheEntryList` record 72 bytes (`0x48`), `FormatCacheEntry` 336 bytes (`0x150`), key `CacheSizeLayoutParameters` 60 bytes (`0x3C`), `CacheParameters` 80 bytes (`0x50`).
- `DoStackCapture` lines: 230 (0xE6), 239 (0xEF), 249 (0xF9), 481 (0x1E1), 961 (0x3C1).
- `E_FAIL`-style `0x80004005` and `-2147467259` (`0x80004005`) for "no cache index".

## Relationships
- Attached to `CBitmap` through its `CMILResourceCache` (`CBitmap.md`, `+0x30`), and to the device through the cache index (`CMILResourceIndex.md`, `CD3DDeviceLevel1+0x18`).
- Creates and stores `CHwBitmapColorSource` (`CHwBitmapColorSource.md`) and `CHwDeviceBitmapColorSource` (`CHwDeviceBitmapColorSource.md`).
- Used by `CHwBitmapColorSource::DeriveFromBitmapAndContext` (`RetrieveFromBitmapSource`, `GetBitmapColorSource`) and by `CHwBitmapBrush`.

## Open questions
1. `CacheParameters` vs `CacheSizeLayoutParameters` field layout: the key is 0x3C bytes from `cp+12`, the ctx copy 0x50 bytes; the exact field names (format at +0, flags at +4, mode at +8, size at +0x2C/+0x38, display at +0x44) are from the usage in `ChooseBitmapColorSource` and `CHwBitmapColorSource::Create`; verify with `CHwBitmapColorSource::CacheContextParameters` (nested section in `CHwBitmapColorSource.md`).
2. The `+0x1C0` device-list pointer and `+0x3D8` serial are used by the shared-device-bitmap paths; their owners are in the not-read functions above.
3. Eviction: no eviction of realizations is visible in the functions read (records are replaced only by matching keys, and `KeepOnlyFullValidRealizations` filters); the bitmap cache is bounded by the bitmap's lifetime. Check `GetCache` and `KeepOnlyFullValidRealizations` callers for the frame-based cleanup.

## Re-implementation (layer 7b)
`src/CHwBitmapCache.h/.cpp`.

- 0x220 bytes: `CD3DResource` and `CMILCacheableResource` (+0x50), device +0x58, bitmap +0x60, the cached source +0x68, the format cache entries from +0x70 (nested `FormatCacheEntry` 0x150, `CacheEntryList` 0x140), the device-bitmap sources +0x1C0, the last used source +0x1C8, the context +0x1D0. `IsValid` through the cacheable interface is the adjustor thunk 0x7FF4E0C1240.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
