# CDisplayManager

**Base:** none · **Implements:** none (static singleton `g_DisplayManager`) · **Size:** the object is the global `g_DisplayManager` at 0x7FF4E189060: a `CRITICAL_SECTION` (0x28 bytes, 0x060..0x087) plus the statics listed under Field layout
**Source:** export/classes/CDisplayManager.c (10 functions)

## Purpose
Process-wide owner of the **current display configuration**. It holds the `CDisplaySet` describing every attached display (adapter, output, mode, gamma), the `CDXGIEnumeration` used to enumerate adapters, and a use counter. Composition code asks it for the current set (`GetCurrentDisplaySet`), and once per frame asks it whether the set is still valid and, if not, rebuilds it (`UpdateDisplayState`, called from `CComposition`). The render-target layer reads the set when creating desktop render targets (`CDesktopRenderTarget::Create`) and when a window target looks up its display (`CSlaveHWndRenderTarget`).

Threading: `g_DisplayManager` is guarded by its own critical section (`EnterCriticalSection(&g_DisplayManager)`). Rebuilding happens on the composition (render) thread; callers take a reference through `GetCurrentDisplaySet` (which AddRefs the set) and `CDisplaySet::Release` drops it.

## Field layout (globals, all `.data`)
| Address | Type | Name | Notes |
|---|---|---|---|
| 0x7FF4E189060 | `CRITICAL_SECTION` (0x28) | g_DisplayManager | `CCriticalSection::Init` in `Init`; used by every function that touches the statics |
| 0x7FF4E189088 | `BYTE` | byte_7FF4E189088 | set to 0 by the constructor; no reader found in this class |
| 0x7FF4E189090 | `CDisplaySet *` | g_pCurrentDisplaySet (`qword_7FF4E189090`) | the current set (owned reference; AddRef'd when published) |
| 0x7FF4E189098 | `CDXGIEnumeration *` | g_pDXGIEnumeration (`qword_7FF4E189098`) | created through `CD3DModuleLoader::CreateD3DObjects(&qword_7FF4E189098)` inside `DeriveCurrentDisplaySet` when it is NULL; released by `CheckInUse` when unused |
| 0x7FF4E1890A0 | `int` | dword_7FF4E1890A0 | last `UpdateDisplayState` status: >= 0 OK, < 0 the failing HRESULT; compared to decide whether to report |
| 0x7FF4E1890A4 | `LONG` | dword_7FF4E1890A4 | use count (`IncrementUseRef` / `DecrementUseRef`); the enumeration is released when it drops to 0 and no set is in use |
| 0x7FF4E1890A8 | `DWORD` | dword_7FF4E1890A8 | display update request counter: incremented by `ScheduleUpdate` (`lock add`). A set stores a copy in +0x08 and is stale when they differ (`IsUpToDate`). |
| 0x7FF4E1890AC | `DWORD` | dword_7FF4E1890AC | second generation counter; a set stores a copy in +0x10 and compares it in `IsUpToDate`. Writer not identified in this class `(guess: adapter/config change path)`. |

Generation values (`uniqueness`) come from `CD3DModuleLoader::GetDisplayUniqueness()` and `GetAdaptersUniqueness()` (another group): a changed value means the display or adapter configuration changed and the set must be rebuilt.

## Vtable
None (no virtual methods). `CDisplayManager::CDisplayManager` (0x7FF4E10B270) only zeroes the statics above and returns the address of `g_DisplayManager`.

## Methods

### 0x7FF4E1060D0 `Init(void)`
`CCriticalSection::Init(&g_DisplayManager)`.

### 0x7FF4E0B16A0 `GetCurrentDisplaySet(CDisplaySet const **out)`
Under the critical section: if `g_pCurrentDisplaySet` is NULL it calls `DeriveCurrentDisplaySet` to build one, otherwise returns it. On success the set is AddRef'd (`_InterlockedAdd(set, 1)`) and returned; the caller must `CDisplaySet::Release`.

### 0x7FF4E0B15F0 `UpdateDisplayState(bool scheduleUpdate, bool *changed, DisplayStateComparison::Enum *cmp)`
Per-frame check, called by `CComposition` (see `CComposition` doc):
1. `*changed = false`. Get the current set (`GetCurrentDisplaySet`, error line 0x146 = 326).
2. If `scheduleUpdate` is true, `ScheduleUpdate()` (marks the set as stale for the next pass).
3. If `CDisplaySet::IsUpToDate(current)` is true: done (`cmp` stays at its default "no change").
4. Otherwise `DeriveCurrentDisplaySet(&newSet, &cmp)`:
   - on failure: `DoStackCapture(hr, 348)`; the status is recorded in `dword_7FF4E1890A0` and `cmp` is set to 2 ("re-enumerate", see below) when this is the first failure;
   - on success: `*changed = true`; under the critical section the new set replaces `g_pCurrentDisplaySet` (old one released, new one AddRef'd).
5. Returns the status.

### 0x7FF4E0F7618 `DeriveCurrentDisplaySet(CDisplaySet **out, DisplayStateComparison::Enum *cmp)`
The rebuild loop (up to 5 attempts; before attempt `i` it sleeps `10*i*i` ms, i.e. 0, 10, 40, 90, 160 ms):
1. If the D3D module objects were not created yet: `CD3DModuleLoader::CreateD3DObjects(&qword_7FF4E189098...)` (error line 528).
2. Snapshot the generations: `DisplayUniqueness = CD3DModuleLoader::GetDisplayUniqueness()`, `AdaptersUniqueness = GetAdaptersUniqueness()`, and `dword_7FF4E1890A8/AC`.
3. `CreateNewDisplaySet(enum, DisplayUniqueness, ...)` (see below). If the result is `-2003304291` (0x8898009D) the DXGI enumeration is stale: release `g_pDXGIEnumeration` (it is recreated on the next attempt) and set `cmp = 2` (re-enumerate).
4. If the creation succeeded and the generations did not change during creation (re-read after the call), the loop ends. Otherwise retry.
5. After the loop: compare the new set with the current one:
   - if the current set is still up to date and `IsEquivalentTo(current, new)` is true, keep the current set (`UpdateUniqueness` copies the new generations into it, `cmp` unchanged);
   - otherwise publish the new set and set `cmp = 1` (changed; composition must release targets). Set `cmp = 2` if the enumeration was re-created.
6. Five failures: `DoStackCapture(-2003304442 (0x88980006), 689)`.

### 0x7FF4E0F7844 `CreateNewDisplaySet(CDXGIEnumeration const *dxgi, ulong, ulong, ulong, ulong, CDisplaySet **out)`
1. `GetDisplayConfigBufferSizes(...)` (flags not checked in this pass) gives the display-config path and mode counts.
2. `CDisplaySet::operator new(280, numPaths, numModes)` (the `operator new` takes the two counts; allocation size `280 + numPaths*72 + numModes*64` `(guess: the path and mode arrays follow the header, see the ctor)`), then `CDisplaySet::CDisplaySet(...)` and `CDisplaySet::Init(dxgi)`. On `Init` failure it releases the set.
3. Returns the set with refcount 1.

### 0x7FF4E0B1F50 `CDisplaySet::IsUpToDate` (for reference)
True when `set+4 == CD3DModuleLoader::GetDisplayUniqueness()`, `set+8 == dword_7FF4E1890A8`, `set+0xC == GetAdaptersUniqueness()` and `set+0x10 == dword_7FF4E1890AC`. All four must match.

### 0x7FF4E119CB0 `DecrementUseRef(void)` / 0x7FF4E1001E0 `IncrementUseRef(void)`
`dword_7FF4E1890A4` is incremented/decremented with interlocked ops; the last decrement calls `CheckInUse`.

### 0x7FF4E119CDC `CheckInUse(void)`
Under the critical section: if the current set has refcount 1 (only the manager holds it) and the use count is 0, release the set (`g_pCurrentDisplaySet = NULL`) and the DXGI enumeration (`g_pDXGIEnumeration = NULL`). This is how the enumeration and the display set go away when no render target uses them.

### 0x7FF4E153FDC `ScheduleUpdate(void)`
`_InterlockedAdd(&dword_7FF4E1890A8, 1)`. Bumping the counter makes every current `CDisplaySet` fail `IsUpToDate`, so the next `UpdateDisplayState` rebuilds it.

## Constants
| Value | Meaning |
|---|---|
| 0x8898009D (-2003304291) | DXGI enumeration stale (`DeriveCurrentDisplaySet` re-creates the enumeration) |
| 0x88980006 (-2003304442) | "display state invalid" (retry budget exhausted at line 689) |
| 0x8898008D (-2003304307) | DXGI factory unavailable (`E_NOTIMPL` mapped in `CDXGIEnumeration::InitDXGI`) |
| 0x087A0001 | `DXGI_STATUS_OCCLUDED` (seen by `CComposition`, not handled here) |
| 10*i*i ms | retry back-off |
| 5 | maximum attempts |
| 280 (0x118) | `CDisplaySet` fixed header size; + 72 per display-config path + 64 per mode |

## Relationships
- Owns: `CDisplaySet` (current), `CDXGIEnumeration` (adapters).
- Used by: `CComposition::UpdateDisplayState` path, `CMILFactory` (`GetCurrentDisplaySet` at lines 21 and 61), `CPartitionVerticalBlankScheduler` (current display set for vblank timing), `CSlaveHWndRenderTarget` (display lookup), `CDesktopRenderTarget::Init`/`GetBitmapSharedHandle`, `_global.c` (`IncrementUseRef` at line 6596, `DecrementUseRef` at 10690, the exported APIs that keep the display state alive).
- Depends on: `CD3DModuleLoader` (other group), `CD3DDeviceManager`, `CDisplayRegKey` (not here).

## Open questions
1. Exact meaning of `DisplayStateComparison::Enum` values: from the callers, 0 = no change, 1 = set replaced (targets must be released, `CComposition` line 92), 2 = enumeration re-created (`ProcessRenderingStatus(1)`). Verify with the enum's definition in `CComposition` (other group) and `DeriveCurrentDisplaySet` at 0x7FF4E0F7618.
2. The two `dword_7FF4E1890A8/AC` values: names and sources are `(guess)`; they are read by `CreateNewDisplaySet` and `UpdateUniqueness`. Confirm with `CreateNewDisplaySet` 0x7FF4E0F7844 and `CD3DModuleLoader::GetDisplayUniqueness`.
3. Who writes `dword_7FF4E1890AC` (second generation counter) is not in this class; search the export for references to the address.
4. `byte_7FF4E189088`: no reader in this class (set in the constructor only).

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

`m_pEnumeration` (+0x38) replaces the temporary `g_pDXGIEnumeration`. `ScheduleUpdate` makes a set stale; an equivalent new set is not swapped in, the current one gets the new uniqueness values.
