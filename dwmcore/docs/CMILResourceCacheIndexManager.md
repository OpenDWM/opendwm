# CMILResourceCacheIndexManager
**Base:** none · **Implements:** none · **Size:** 0x40+ bytes of `.data` for the single global `g_ResourceCacheIndexManager` (0x7FF4E189280): a `CRITICAL_SECTION` at +0x00, the init flag at +0x28, the `RTL_BITMAP` at +0x30, the bitmap buffer at +0x40
**Source:** export/classes/CMILResourceCacheIndexManager.c (4 functions)

## Purpose
Process-wide allocator for the small integer "cache indices" used by `CMILResourceCache` and by the per-device resources that cache objects (`CMILResourceIndex`, `CHwSurfaceRenderTargetSharedData`). It is a 32-bit bitmap (`RtlInitializeBitMap` with 32 bits), protected by a critical section. Bit 0 is reserved at construction (`RtlSetBits(bit 0)`), so the usable indices are 1 to 31. The object is a singleton with no instance state of its own: every method works on the global `g_ResourceCacheIndexManager`, and the `this` argument is ignored.

Lifetime: constructed and destroyed from the module's global init and fini (`_global.c:9442` and `_global.c:22455`).

Threads: any thread; serialised by the critical section.

## Field layout (global `g_ResourceCacheIndexManager` @ `0x7FF4E189280`)
| Offset (from 0x7FF4E189280) | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `CRITICAL_SECTION` (40 bytes) | cs | initialized by `CCriticalSection::Init` (`0x7FF4E0FA5A0`) |
| +0x28 | `BYTE` | initialized | `byte_7FF4E1892A8`; set to 1 by `CCriticalSection::Init` on success (it is the `CCriticalSection` flag byte), cleared to 0 by the ctor before the init. `AllocateIndex` returns E_FAIL while it is 0. |
| +0x30 | `RTL_BITMAP` (16 bytes) | bitmap | `unk_7FF4E1892B0`: `SizeOfBitMap` (= 32) at +0x30, `Buffer` pointer (= `&dword_7FF4E1892C0`) at +0x38 |
| +0x40 | `DWORD` | bitmapBits | `dword_7FF4E1892C0`: the 32-bit bitmap storage, zero at start, bit 0 set by the ctor |

## Vtable
None (no virtual methods; `CMILResourceCacheIndexManager` is a plain class).

## Methods
### 0x7FF4E10B570 `CMILResourceCacheIndexManager::CMILResourceCacheIndexManager(void)`
```
initialized = 0                                          // byte_7FF4E1892A8
if (CCriticalSection::Init(&g_ResourceCacheIndexManager) >= 0) {     // sets initialized = 1
    dword_7FF4E1892C0 = 0
    RtlInitializeBitMap(&bitmap, &dword_7FF4E1892C0, 32)
    RtlSetBits(&bitmap, 0, 1)                            // reserve index 0
}
return &g_ResourceCacheIndexManager
```
If `CCriticalSection::Init` fails, the bitmap is not initialised and the flag stays 0, so every `AllocateIndex` fails with E_FAIL.

### 0x7FF4E1045D4 `HRESULT CMILResourceCacheIndexManager::AllocateIndex(ULONG *out)`
```
hr = 0
if (!initialized) return E_FAIL                          // 0x80004005 (no lock taken)
EnterCriticalSection(&cs)
idx = RtlFindClearBitsAndSet(&bitmap, 1)                  // first clear bit, sets it; 0xFFFFFFFF if none
*out = idx
if (idx == 0xFFFFFFFF) hr = E_OUTOFMEMORY                 // 0x8007000E
LeaveCriticalSection(&cs)
return hr
```
Note that `*out` is written even on failure (with 0xFFFFFFFF), and `out` is not written at all when the manager is not initialised.

### 0x7FF4E117FFC `HRESULT CMILResourceCacheIndexManager::ReleaseIndex(ULONG index)`
```
EnterCriticalSection(&cs)
RtlClearBits(&bitmap, index, 1)
LeaveCriticalSection(&cs)
return 0
```
No range check on `index` (an index >= 32 would be out of the bitmap). It does not check the initialised flag either. It always returns S_OK.

### 0x7FF4E16C370 `CMILResourceCacheIndexManager::~CMILResourceCacheIndexManager(void)`
```
if (initialized) { DeleteCriticalSection(&cs); initialized = 0 }
```
The bitmap is not cleared.

## Constants
- `g_ResourceCacheIndexManager` @ `0x7FF4E189280` (`.data`), `byte_7FF4E1892A8` (flag), `unk_7FF4E1892B0` (RTL_BITMAP), `dword_7FF4E1892C0` (bits).
- Bitmap width 32 bits (the `RtlInitializeBitMap` size argument `0x20`). Index 0 reserved; valid indices 1..31.
- HRESULTs: `E_FAIL` `0x80004005` (not initialised), `E_OUTOFMEMORY` `0x8007000E` (exhausted; the name is what the code uses, it means "no free index").
- Imports used: `RtlInitializeBitMap`, `RtlSetBits`, `RtlFindClearBitsAndSet`, `RtlClearBits` (ntdll), `EnterCriticalSection`, `LeaveCriticalSection`, `DeleteCriticalSection` (kernel32).

## Relationships
- Called through the static wrappers of `CMILResourceCache` (`AllocateResourceIndex` `0x7FF4E1045C0`, `ReleaseResourceIndex` `0x7FF4E117FE8`) and through `CMILResourceIndex::AcquireIndex` (`0x7FF4E1045B8`, which calls `AllocateResourceIndex` with the index slot as the output).
- `CCriticalSection::Init` (`CCriticalSection.c`) provides the critical section and the initialised flag.
- Global init/fini: `_global.c:9442` (ctor), `_global.c:22455` (dtor).

## Open questions
1. Capacity: 31 indices for the whole process. This is the hard limit on simultaneous cacheable-resource users (each `CD3DDeviceLevel1` / `CHwSurfaceRenderTargetSharedData` takes one). Check how many are in use in a normal session (the number of `AcquireIndex` successes); a second device would consume a second index. Report if it can run out in practice.
2. `AllocateIndex` writes `*out = 0xFFFFFFFF` when exhausted, but the callers (`CMILResourceIndex::AcquireIndex`) ignore the result, so the owner keeps its initial -1. Fine as is; noted for the re-implementation.
3. `ReleaseIndex` is not guarded by the initialised flag. If the global dtor runs before a `CMILResourceIndex` dtor, `RtlClearBits` runs on a deleted critical section. Check the order of global fini if it matters.
