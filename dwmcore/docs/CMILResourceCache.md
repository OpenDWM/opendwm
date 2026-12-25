# CMILResourceCache
**Base:** none (abstract; a mixin-style base, used as the secondary `IMILResourceCache` subobject of `CClientMemoryBitmap`) · **Implements:** `IMILResourceCache` (IID `{181fa62c-0133-43d4-8d5c-639c3487783f}`, `IID_IMILResourceCache` @ `0x7FF4E17AD60`); its vtable leaves the three IUnknown slots pure · **Size:** 0x38 + 4 bytes = 0x3C (fields below; a derived class sets the final size, `CClientMemoryBitmap` is the one in the file)
**Source:** export/classes/CMILResourceCache.c (9 functions)

## Purpose
A growable, index-addressed table of cacheable MIL resources (`IMILCacheableResource*`), guarded by a single interlocked "reader/writer" word. A bitmap or other object that wants to keep per-index cached state (the index is a small global number handed out by `CMILResourceCacheIndexManager`, see that doc) stores its state in the table; the table owns one reference on each stored object and drops it through the object's `CacheRelease`.

Lock semantics (the lock word is `m_lock` at `+0x38`, an `int`):
- `m_lock > 0`: that many readers are inside (`GetResource`, `SetResource` each hold one count while they run).
- `m_lock == 0`: free.
- `m_lock < 0` (bit 31, `0x80000000`): an exclusive writer holds it (table growth in `EnsureCount`, or `ReleaseResources`). The writer is acquired by `CAS(m_lock, 0x80000000, 0)` with `SleepEx(0,1)` spins.
- bit 30 (`0x40000000`) with bit 31 set: `GetResource` and `SetResource` return `E_ACCESSDENIED` instead of waiting (no code in this file sets it; see open questions).

Entries are slots holding `IMILCacheableResource*`. While `GetResource` is looking at a slot it temporarily replaces the slot with the sentinel `g_MILCacheableResourceDummy` (`CMILCacheableResourceDummy`, see that doc), so a concurrent `GetResource` on the same slot spins (`SleepEx(0,1)`) until it is released.

Threads: any thread; readers run concurrently, growth is exclusive.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CMILResourceCache::vftable` @ `0x7FF4E17ACD0` (only the IMILResourceCache slots are real) |
| +0x08 | `DynArrayImpl<0>` (0x20 bytes) | m_slots | the slot array (see below) |
| +0x08 | `IMILCacheableResource**` | m_slots.data | pointer to the slot array (initially the inline storage at +0x28) |
| +0x10 | `void*` | m_slots.inlinePtr | inline storage pointer (= `this+0x28` at construction) |
| +0x18 | `DWORD` | m_slots.inlineCap | inline capacity, 2 (set by the ctor) |
| +0x1C | `DWORD` | m_slots.capacity | number of slots allocated (`EnsureCount` compares against it) |
| +0x20 | `DWORD` | m_count | number of valid slot indices (`GetResource`/`SetResource` check index `< m_count`) |
| +0x28 | `void*[2]` | m_inline | the two inline slots (initial storage of `m_slots.data`) |
| +0x38 | `int` | m_lock | reader/writer word (see Purpose) |

The `DynArrayImpl<0>` header at +0x08..+0x28 is the same layout as in `CVisual` (`CVisual.md`): data pointer, inline pointer, inline capacity, capacity, count, one DWORD of padding. Slots are 8-byte pointers. `EnsureCount` writes new slots as zero (`memset`), so every slot starts NULL.

## Vtable
`CMILResourceCache::vftable` @ `0x7FF4E17ACD0` (as a base; the derived class supplies the rest of the IUnknown side).

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF4E174594` (`_purecall_0`) | `QueryInterface` (pure, from the derived class) |
| 1 | +0x08 | `0x7FF4E174594` | `AddRef` (pure) |
| 2 | +0x10 | `0x7FF4E174594` | `Release` (pure) |
| 3 | +0x18 | `0x7FF4E0BBCC8` | `HRESULT GetResource(ULONG index, IMILCacheableResource **out)` |
| 4 | +0x20 | `0x7FF4E0DDCC0` | `HRESULT SetResource(ULONG index, IMILCacheableResource *res)` |
| 5 | +0x28 | `0x7FF4E16C3A8` | `HRESULT GetUniquenessToken(ULONG *token)` |

The class has no virtual destructor slot (the destructor is `protected` and non-virtual in the PDB).

## Methods
### 0x7FF4E0BBCC8 `HRESULT CMILResourceCache::GetResource(ULONG index, IMILCacheableResource **out)` (slot 3)
```
n = InterlockedIncrement(&m_lock)                        // enter as reader
if (n < 0) {
    if (n & 0x40000000) return E_ACCESSDENIED (0x80070005)   // the count is not undone: dwmcore.md section 16.2
    while (m_lock < 0) SleepEx(0, 1)
}
*out = NULL
if (index < m_count) {                                   // unsigned compare with +0x20
    slots = m_slots.data;
    do {                                                 // "lock" the slot
        v = slots[index]
        if (v == &g_MILCacheableResourceDummy) { SleepEx(0,1); v = NULL }
    } while (v != CAS(&slots[index], &g_MILCacheableResourceDummy, v))   // CAS returns old value
    if (v != NULL) {
        if (v->vt[4]() == false) {                       // IsValid()
            v->vt[3]()                                   // CacheRelease: drop the cache's ref
            v = NULL
        } else {
            v->vt[0]()                                   // AddRef: the caller's reference
            *out = v
        }
    }
    // put the slot back
    old = CAS(&slots[index], v, &g_MILCacheableResourceDummy)   // exchange v in, expecting dummy
    if (old != &g_MILCacheableResourceDummy) {           // someone replaced the dummy meanwhile
        if (v != NULL) v->vt[3]()                        // drop the cache's ref to v
    }
}
InterlockedAdd(&m_lock, -1)                               // leave
return S_OK
```
Notes: `vt[4]` = `IsValid` (bool), `vt[3]` = `CacheRelease` (which is `Release` for the concrete class, see `CMILCacheableResource`), `vt[0]` = `AddRef`. The caller gets one AddRef'd reference only when the entry is valid. When the entry is invalid the cache drops its reference and the slot is left NULL. A `GetResource` for an index at or past `m_count` returns S_OK with `*out = NULL`.

### 0x7FF4E0DDCC0 `HRESULT CMILResourceCache::SetResource(ULONG index, IMILCacheableResource *res)` (slot 4)
```
hr = S_OK
n = InterlockedIncrement(&m_lock)
if (n < 0) {
    if (n & 0x40000000) return E_ACCESSDENIED
    while (m_lock < 0) SleepEx(0,1)
}
if (index >= m_count) {
    hr = EnsureCount(index + 1)                           // grows; converts our writer hold to one reader hold
    if (hr < 0) { DoStackCapture(hr, 554); goto leave }   // line 554
}
if (res != NULL) {
    hr = res->vt[2]()                                     // CacheAddRef: HRESULT
    if (hr < 0) { DoStackCapture(hr, 566); goto leave }   // line 566
}
old = InterlockedExchange64(&slots[index], res)           // reloaded after EnsureCount
if (old != NULL) old->vt[3]()                            // CacheRelease the replaced entry
leave:
InterlockedAdd(&m_lock, -1)
return hr
```
Consequence: `SetResource(i, NULL)` clears the slot (and releases the old entry) without growing past `m_count` if `i < m_count`. The old entry is released after the exchange (it may be the sentinel `CMILCacheableResourceDummy` if a `GetResource` was in flight; `CacheRelease` on the dummy is a no-op).

### 0x7FF4E0DDD64 `HRESULT CMILResourceCache::EnsureCount(UINT count)` (protected)
```
InterlockedAdd(&m_lock, -1)                              // give back our own reader count
while (CAS(&m_lock, 0x80000000, 0) != 0) SleepEx(0,1)     // exclusive
if (count > m_count) {
    n = count - m_count
    if (count <= m_capacity || (hr = DynArrayImpl<0>::Grow(&m_slots, 8, n, 1)) >= 0) {
        memset(&slots[m_count], 0, 8*n)
        m_count = count
    } else DoStackCapture(hr, 828)                         // line 0x33C
}
// convert exclusive -> one reader:
do v = m_lock while (v != CAS(&m_lock, v - 0x7FFFFFFF, v))   // 0x80000000 - 0x7FFFFFFF = 1
return hr                                                    // 0 unless Grow failed
```
After it returns the caller still holds one reader count (`m_lock == 1` if it was the only reader). `DynArrayImpl<0>::Grow(dyn, elemSize=8, additional=n, 1)` is the generic array growth (the last argument's meaning is not verified). On a grow failure the function returns the HRESULT and the caller's `SetResource` returns line 554.

### 0x7FF4E0DC998 `CMILResourceCache::CMILResourceCache(void)` (ctor, protected)
```
DynArrayImpl<0>::DynArrayImpl<0>(this+8, this+0x28, 2)    // inline storage at +0x28, 2 entries
vptr = CMILResourceCache::vftable
m_lock = 0
```

### 0x7FF4E0DC890 `CMILResourceCache::~CMILResourceCache(void)` (protected, non-virtual)
```
vptr = CMILResourceCache::vftable
while (m_count != 0) {                                   // from the top down
    --m_count
    v = m_slots.data[m_count]
    if (v != NULL) v->vt[3]()                            // CacheRelease
}
DynArrayImpl<1>::~DynArrayImpl<1>(this+8)                // frees a heap array if it was grown
```
The dtor takes no lock (the owner must be quiescent). Note that the dtor uses `DynArrayImpl<1>` while the ctor uses `DynArrayImpl<0>` (two template instances of the same dyn-array; both write the same 0x20-byte header).

### 0x7FF4E16C3B8 `HRESULT CMILResourceCache::ReleaseResources(void)` (public)
```
while (CAS(&m_lock, 0x80000000, 0) != 0) SleepEx(0,1)    // exclusive
for (i = 0; i < m_count; ++i) {                          // count is NOT reset
    if (slots[i] != NULL) {
        slots[i]->vt[3]()                                // CacheRelease
        slots[i] = NULL
    }
}
m_lock = 0                                               // plain store: releases the writer hold
return S_OK
```
Used to drop every cached resource (the table keeps its capacity and count).

### 0x7FF4E16C3A8 `HRESULT CMILResourceCache::GetUniquenessToken(ULONG *token)` (slot 5)
`*token = 0; return 1`. The return value 1 is a non-negative HRESULT (success); the token is 0, meaning this cache is not providing a uniqueness token.

### 0x7FF4E1045C0 `static HRESULT CMILResourceCache::AllocateResourceIndex(ULONG *out)`
`return CMILResourceCacheIndexManager::AllocateIndex(&g_ResourceCacheIndexManager, out)`.

### 0x7FF4E117FE8 `static HRESULT CMILResourceCache::ReleaseResourceIndex(ULONG index)`
`return CMILResourceCacheIndexManager::ReleaseIndex(&g_ResourceCacheIndexManager, index)`.

## Constants
- `IID_IMILResourceCache` @ `0x7FF4E17AD60` = `{181fa62c-0133-43d4-8d5c-639c3487783f}` (read from the binary).
- `g_MILCacheableResourceDummy` @ `0x7FF4E18D688` (`.data`, class `CMILCacheableResourceDummy`): the "slot locked" sentinel.
- Lock bits: `0x80000000` exclusive writer, `0x40000000` "refuse" flag, `0x7FFFFFFF` used to convert the writer hold to one reader hold.
- HRESULTs: `E_ACCESSDENIED` `0x80070005`, `E_OUTOFMEMORY` `0x8007000E` (from `Grow` failure path), S_OK.
- `DoStackCapture` lines: 554 (0x22A), 566 (0x236), 828 (0x33C).
- `SleepEx(0, 1)` is the back-off in every spin.

## Relationships
- Used by: `CClientMemoryBitmap` (secondary `{for CMILResourceCache}` vtable at `0x7FF4E17AD00`; `CClientMemoryBitmap` implements `IMILResourceCache` and forwards to this base) and the cacheable brush/bitmap objects through `IMILCacheableResource` (`CHwCacheablePoolBrush`, `CHwLinearGradientBrush` vtables `{for IMILCacheableResource}` at `0x7FF4E17E750` and `0x7FF4E17E720`).
- Stores `IMILCacheableResource*` objects whose `CacheAddRef`/`CacheRelease`/`IsValid` are implemented by `CMILCacheableResource` (`CacheRelease` = `Release`), `CHwCacheablePoolBrush` and `CHwLinearGradientBrush`.
- Index numbers come from `CMILResourceCacheIndexManager` (`CMILResourceCacheIndexManager.md`) and `CMILResourceIndex` (held by `CHwSurfaceRenderTargetSharedData` at `CD3DDeviceLevel1+0x18`).

## Open questions
1. Bit `0x40000000` of `m_lock`: `GetResource` and `SetResource` return `E_ACCESSDENIED` when it is set together with the writer bit, and no code in dwmcore sets it. On that early return the reader count is not decremented (confirmed in the asm: `lock xadd`, `js`, `bt eax, 1Eh`, return): a leak, fixed in `/src` (`BUG FIX (dwmcore.md section 16.2)`).
2. `GetResource` releases the cache's reference when the slot changed under it (`CAS(slot, v, dummy) != dummy` path). That path is reachable only if `SetResource` replaced the dummy between the lock and the restore, because `SetResource` uses `InterlockedExchange` and ignores the sentinel. Verify this is the intended protocol (it looks correct: the caller keeps its own AddRef).
3. Resolved: the last argument of `DynArrayImpl<0>::Grow(dyn, 8, n, 1)` is `fExact` (DynArrayImpl.md).
4. The writer starvation: `EnsureCount` spins on `CAS(m_lock, 0x80000000, 0)` while readers keep incrementing. No fairness; document, no action needed for the re-implementation.
5. The vtable slots 0-2 are pure in the base; confirm which derived class's vtable provides them for `CClientMemoryBitmap` (`0x7FF4E17AD00`).
