# CMagnifierControl

**Base:** `CBaseObject` (refcount +0x08) · **Implements:** none · **Size:** 0x88 bytes (from `CMagnifierControl::Create`, `HeapAlloc(136)`)
**Source:** `../shared/dll/udwm/export/classes/CMagnifierControl.c` (16 functions, including the folded generic-table helpers). The vtable lists the vector deleting thunk at 0x7FF72FC0770.

## Purpose
The desktop-wide magnifier controller. One instance exists, owned by `CDesktopManager` at `+0x58`. It:
- receives the magnifier API as `DWMCMD` messages (`0x40000047..0x4000004F`) that `CWindowList` dispatches (CWindowList.c:1110, and the sync variant at CWindowList.c:3406);
- keeps a table `HWND -> CMagnifier*` (one `CMagnifier` per magnifier window);
- owns the desktop magnifier `CFullScreenMagnifier` (scale/offset/colour of the whole desktop);
- owns the magnifier visual tree roots and commits the MIL channel after each change.

Created in `CDesktopManager` (CDesktopManager.c:1917) when the magnifier feature is enabled. Lifetime is the desktop manager's.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CMagnifierControl::vftable` @ 0x7FF72FE3E38 |
| +0x08 | DWORD | m_cRef | CBaseObject refcount |
| +0x10 | MIL_CHANNEL* | m_pChannel | from the desktop manager (`CDesktopManager+0x20`) |
| +0x18 | CResource* | m_pRenderTarget | render-target resource (desktop manager `+0x40`). AddRef'd. Forwarded to the full-screen magnifier by `SetRenderTarget`. |
| +0x20 | CVisual* | m_pDesktopVisual | desktop root visual (`CDesktopManager+0x50`). AddRef'd. The full-screen magnifier scales/offsets this visual. |
| +0x28 | CVisual* | m_pMagRootVisual | created in `Initialize` (`CVisual::Create`). Child of `+0x20` (added in `CDesktopManager`). **Not released by the dtor** (`/src` releases it). |
| +0x30 | CVisual* | m_pMagWindowVisual | `CDesktopManager+0x60`. AddRef'd. Child of `+0x28` (added in `Initialize`). Parent visual of every `CMagnifier`. |
| +0x38 | CFullScreenMagnifier* | m_pFullScreen | created in `Initialize`. |
| +0x40 .. +0x87 | RTL_GENERIC_TABLE (72 bytes) | m_magnifierTable | keyed by `HWND` (compare: ascending by value). Element is 16 bytes: `{ HWND hwnd (+0); CMagnifier* mag (+8) }`. The table holds one reference to each `CMagnifier`. |

Constructor arguments as stored: `(channel, resource, visualA, visualB)` -> `+0x10`, `+0x18`, `+0x20`, `+0x30`.

The generic table uses the NT `RtlInitializeGenericTable` / `RtlLookupElementGenericTable` / `RtlInsertElementGenericTable` / `RtlDeleteElementGenericTable` / `RtlEnumerateGenericTableWithoutSplaying` API. The compare, allocate and free routines are `CGenericTableMap<HWND,...>::CompareTableData`, `CGenericTableMap<CWindowData*,Flip3DWindow>::AllocTableData` (the constructor passes this one; the folded COMDAT is identical to the HWND one), and `CGenericTableMap<HWND,...>::FreeTableData` (heap free).

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FC0770 | `CMagnifierControl::\`vector deleting destructor'` (calls `~CMagnifierControl` 0x7FF72FC07B0) |

## Methods

### `static int CGenericTableMap<HWND,MagnifierTableElement>::CompareTableData(table, a, b)` — 0x7FF72FA61E0
Returns `GenericGreaterThan (1)` if `*a > *b`, `GenericEqual (2)` if equal, `GenericLessThan (0)` otherwise (the RTL enum values).

### `void CMagnifierControl::SetRenderTarget(CResource* r)` — 0x7FF72FB5D88
Releases the old `+0x18`, stores `r` (AddRef). Calls `CFullScreenMagnifier::SetRenderTarget(+0x38, r)` (always S_OK). Error line 0x24C.

### `CMagnifierControl::CMagnifierControl(channel, resource, visualA, visualB)` — 0x7FF72FB6AD0
`CBaseObject::CBaseObject`; vtable; `+0x10 = channel`; `RtlInitializeGenericTable(+0x40, CompareTableData, AllocTableData, FreeTableData, 0)`; `+0x18 = resource` (AddRef); `+0x20 = visualA` (AddRef); `+0x30 = visualB` (AddRef). `+0x28` and `+0x38` are left as written by the allocator (not initialised here).

### `static HRESULT CMagnifierControl::Create(channel, resource, visualA, visualB, CMagnifierControl** out)` — 0x7FF72FB94C4
`p = heap_alloc(136)` (E_OUTOFMEMORY, trace 0x63). ctor. `hr = Initialize(p)`. On success `*out = p; AddRef(p)`, else trace 0x65. `Release(p)`.

### `HRESULT CMagnifierControl::Initialize(void)` — 0x7FF72FB956C
1. `CVisual::Create(channel, &this[+0x28])` (trace 0x83).
2. `CVisual::AddChild(+0x28, +0x30, 1)` (trace 0x85). Adds the magnifier window visual under the root.
3. `CFullScreenMagnifier::Create(channel, +0x18 (render target), +0x20 (desktop visual), &this[+0x38])` (trace 0x8F).

### `virtual CMagnifierControl::~CMagnifierControl(void)` — 0x7FF72FC07B0
Vtable. Release, in order and nulled: `+0x20`, `+0x30`, `+0x38`, `+0x18`. `+0x10` zeroed. Then enumerate the table and, for each element: `Release(elem->mag)`, zero, `RtlDeleteElementGenericTable`. Then `CBaseObject::~CBaseObject`. Note: `+0x28` (magnifier root visual) is not released here.

### `HRESULT CMagnifierControl::OnMagnifierApiMessage(DWMCMD cmd, const void* payload, uint size, bool)` — 0x7FF72FD8760
Entry from `CWindowList` for the async magnifier commands. Takes `CDesktopManager::s_csDwmInstance`. Dispatch on `cmd`:

| DWMCMD | Size required | Payload | Action | Errors (trace line) |
|--------|---------------|---------|--------|---------------------|
| `0x40000047` | 16 | HWND @+4, int @+12 | `OnMagnifierCreate(hwnd, int)` | size: 192; op: 195 |
| `0x40000048` | 12 | HWND @+4 | `OnMagnifierDestroy(hwnd)` | size: 201; op: 203 |
| `0x40000049` | 112 | key QWORD @+4, MilColorTransform @+12 | `LookupAndValidateMagnifier(key)` then `CMagnifier::OnSetColorEffect` | size: 209; lookup: 213; op: 215 |
| `0x4000004A` | 232 | key QWORD @+8, MAGN_FILTERLIST @+16 | lookup then `CMagnifier::OnModifyWindowFilterList` | size: 221; lookup: 225; op: 229 |
| `0x4000004B` | 224 | key QWORD @+8, MAGN_ADAPTERTEXTURES @+16 | lookup then `CMagnifier::OnSetRenderTargetTextures` | size: 235; lookup: 239; op: 243 |
| `0x4000004E` | 104 | MilColorTransform @+4 | `CFullScreenMagnifier::OnSetDesktopColorEffect(+0x38, t)`, then `RenderAndCommit` on success | size: 249; op: 251; commit: 272 |
| `0x4000004F` | 20 | double factor @+4, int dx @+12, int dy @+16 | `CFullScreenMagnifier::OnSetDesktopMagnificationFactor(+0x38, f, dx, dy)`, then `RenderAndCommit` | size: 259; op: 263 |
| other | - | - | ignored, returns S_OK | - |

Behavior notes:
- The `size` check is exact (`!=`). A wrong size returns `0x88980403` (`-2003303421`).
- The result is passed through `if (hr == ERROR_NOT_FOUND (0x80070490)) hr = 0`. A missing magnifier (lookup failed) is therefore a success.
- `RenderAndCommit` = `MilChannel_CommitChannel(channel)` (trace 0x232). It is only called after the `0x4000004E` and `0x4000004F` handlers succeed.
- Lock: `EnterCriticalSection(&CDesktopManager::s_csDwmInstance)` for the whole call.

### `HRESULT CMagnifierControl::OnMagnifierSyncApiMessage(DWMCMD cmd, void* payload, uint size, bool isSync, ulong pid, const _REMOTE_PORT_VIEW* view, long* hrOut, uint* sizeOut)` — 0x7FF72FD8A64
Only `cmd == 0x4000004C` with `isSync` set is handled. Anything else returns 0.
```
*sizeOut = 40 (if non-null path)
if (size != 64) -> E 0x88980403 (trace 0x148)
key = QWORD @+48
hr = LookupAndValidateMagnifier(key, &mag)        // ERROR_NOT_FOUND -> hr_reply stays -2147023728, return 0
if (hr < 0 and hr != NOT_FOUND) -> trace 0x160, return hr
else CMagnifier::OnCaptureRTBits(mag, QWORD @+56, DWORD @+4 (flags), payload+8 (MAGN_UPDATE_TEXTURES_PARAM), payload (reply), &hr_reply)
if (hrOut) *hrOut = hr_reply
payload[0] = 0x4000004D   // reply code
payload[4] = hr_reply
```
The reply overwrites the request buffer. The `CMagnifier` writes its 40-byte output into the same buffer (see CMagnifier.md), then the wrapper writes the tag and HRESULT. `pid` and `view` are not used in this function.

### `static CWindowData* CMagnifierControl::FindWindowByHandle(HWND)` — 0x7FF72FD8BB4
`obj = desk->+0x38` (window-list object). `w = obj->vtbl[+8](hwnd)`; if `w` then return `w->vtbl[+8]()` (CWindowData*), else null. (Two virtual calls; the exact interfaces are not resolved.)

### `HRESULT CMagnifierControl::LookupAndValidateMagnifier(QWORD hwnd, CMagnifier** out)` — 0x7FF72FD8BE8
Looks up `hwnd` in the table. Found: `*out = elem->mag` (no AddRef). Not found: `ERROR_NOT_FOUND` (trace 0x1AA). The function name suggests validation, but only the lookup happens.

### `HRESULT CMagnifierControl::OnMagnifierCreate(HWND hwnd, int flag)` — 0x7FF72FD8C98
1. Lookup `hwnd`. If it exists: `E_INVALIDARG` (`0x80070057`), trace 0x1F3.
2. `CMagnifier::Create(hwnd, flag, channel, +0x30, &mag)`. Failure: trace 0x1D5.
3. `ancestor = GetAncestor(hwnd, GA_ROOT=2)`; `w = FindWindowByHandle(ancestor)`. If null: `ERROR_NOT_FOUND`, trace 0x1E8.
4. `top = w->+0x120` (CTopLevelWindow). If `top`:
   - `CVisual::SetHasContextualizedOpacity(top, 1)` (trace 0x1E0 on fail);
   - `CVisual::ApplyContextualizedOpacityParameter(top, 0.0)` (trace 0x1E1 on fail).
   Else: `w->+0x1D3 |= 0x04` (CWindowData flags byte 467, bit 0x04: "contextualized opacity pending").
5. Insert `{hwnd, mag}` into the table; `AddRef(mag)` for the table on success. Failure: `E_OUTOFMEMORY` (trace 0x1ED).
6. Release the local `mag` reference.

### `HRESULT CMagnifierControl::OnMagnifierDestroy(HWND hwnd)` — 0x7FF72FD8EA4
Lookup. If found: `Release(elem->mag)`, zero, `RtlDeleteElementGenericTable`. Not found: `ERROR_NOT_FOUND` (trace 0x21B).

### `HRESULT CMagnifierControl::RenderAndCommit(void)` — 0x7FF72FD8F7C
`MilChannel_CommitChannel(+0x10)`. Trace 0x232.

## Constants, strings, registry values, messages
- DWMCMD magnifier codes (the enum name is not in the dump; the names are the ones this file uses):
  - `0x40000047` create, `0x40000048` destroy, `0x40000049` set window colour effect, `0x4000004A` set window filter list, `0x4000004B` set render-target textures, `0x4000004C` capture render-target bits (sync), `0x4000004D` capture reply, `0x4000004E` set desktop colour effect, `0x4000004F` set desktop magnification factor.
  - Dispatch ranges in `CWindowList` (CWindowList.c:1105-1118): `0x40000047..0x4000004B` and `0x4000004E..0x4000004F` go to `OnMagnifierApiMessage`.
- Static instrumentation site `dword_7FF72FECD28` (set to `ERROR_NOT_FOUND` on first use; bit 0 of `dword_7FF72FECD78`). Sync site: `dword_7FF72FECD2C` (bit 0 of `dword_7FF72FECD74`).
- HRESULTs: `0x80070490` ERROR_NOT_FOUND, `0x80070057` E_INVALIDARG, `0x8007000E` E_OUTOFMEMORY, `0x80004005` E_FAIL (initial value in the sync handler), `0x88980403` (`-2003303421`) bad size or bad reply.
- Win32: `GetAncestor(hwnd, GA_ROOT)`; `EnterCriticalSection(CDesktopManager::s_csDwmInstance)`.
- Desktop manager fields: `+0x20` channel, `+0x38` window list, `+0x40` render-target resource, `+0x50` desktop visual, `+0x58` this controller, `+0x60` magnifier window visual.

## Relationships
- Owned by `CDesktopManager` (`+0x58`). Created with `CVisual::Create(desk+0x60)` then `CMagnifierControl::Create(channel, desk+0x40, desk+0x50, desk+0x60, &desk+0x58)`, followed by `CVisual::AddChild(desk+0x50, mc+0x28)`. The desk setup also calls `CVisual::DisableZBuffer(desk+0x50)` and `CVisual::SetColorTransformRoot(desk+0x50)`.
- Dispatched from `CWindowList` (async at CWindowList.c:1110; sync at CWindowList.c:3406).
- On Windows 10 build 10240 the same DWMCMDs come from dwm.exe's translator, which rewrites 10240's renumbered and grown
  kernel messages (`0x4000005E`–`0x40000066`) into these layouts (`../../docs/magnifier-plan.md`), except two of
  OpenDWM's own for the slicer (below).
- PORT10, OpenDWM's slicer (`../../docs/magnifier-plan.md` §8), from the kernel only (`fRemote`; from anyone else the async
  one is refused with `E_ACCESSDENIED`, the sync one ignored as Windows 7's capture is):
  - `0x4F000017` (async, 36 bytes: id, window `+4`, `MAGN_SLICER_PARAM` `+0xC` = `{RECT, slices, frames between}`):
    `CMagnifier::OnSetSlicer` (10240 0x1800730C8's `0x40000068`; trace lines 0xF7 size, 0xFB lookup, 0xFF the call).
  - `0x4F000018` (sync, 68 bytes): OpenDWM's form of the capture, Windows 7's 64 bytes and the slicer's BOOL at `+0x40`.
    Answered in 44 bytes: Windows 7's reply and the slices taken at `+0x28` (10240's `0x1800735EC` writes the same 44).
    Windows 7's `0x4000004C` keeps its 40-byte reply. `CWindowList` routes both ids here.
- PORT10, OpenDWM's `0x4F000025` (async, 104 bytes, `0x4000004E`'s layout), from the kernel only: Windows 10's colour
  filter, to `CFullScreenMagnifier::OnSetDesktopColorFilter`, then `RenderAndCommit`.
- Owns `CFullScreenMagnifier` (`+0x38`) and the `CMagnifier` objects (table).
- Calls `CMagnifier` (Create, OnSetColorEffect, OnModifyWindowFilterList, OnSetRenderTargetTextures, OnCaptureRTBits), `CFullScreenMagnifier` (SetRenderTarget, OnSetDesktopColorEffect, OnSetDesktopMagnificationFactor), `CVisual` (Create, AddChild, SetHasContextualizedOpacity, ApplyContextualizedOpacityParameter), `CWindowData`, `MilChannel_CommitChannel`, the RTL generic table API, `GetAncestor`.

## Re-implementation notes
- The table is an RTL generic table keyed by HWND. A `std::map<HWND, CMagnifier*>` would also work, but the iteration order during destruction is not observable. Keep the 16-byte element layout if you want binary parity.
- `+0x28` (magnifier root) is not released by the destructor in the original (a leak). `/src` releases it.
- The DWMCMD values in this file were first written 0x40 too low (`0x40000007..`); the dispatcher compares with `0x40000047..0x4000004F` (`a2 - 1073741895`), corrected throughout in layer 7.
- `OnMagnifierApiMessage` returns `S_OK` for unknown commands. Only the known commands can fail.
- `hr == ERROR_NOT_FOUND` is mapped to success at the end of the dispatcher, but not in `OnMagnifierSyncApiMessage`, which reports it in the reply.
- Keep the critical section around the whole dispatch. The sync path depends on being serialised with the async path.

## Open questions
None open.

Resolved:
- ~~`+0x1D3` bit 0x04 consumer~~ resolved: `CWindowList::ShowHide` applies the contextualized opacity (0) when it creates the window's `CTopLevelWindow` and clears the bit (`WD3_INIT_CONTEXTUAL_OPACITY` in `src/CWindowData.h`). This also covers the `CWindowData+0x120` / `+0x1D3` use here: with a top-level visual the opacity is applied at once, without one the bit defers it to `ShowHide`.
- ~~Interface behind `desk+0x38`~~ resolved: dwmredir's redirection manager. `vt[+8](mgr, HWND)` returns the window's `IDwmWindow*`, the same call `CWindowList::GetSyncedWindowDataByHwnd` uses (see `CWindowList.md` open question 3).
- ~~`OnMagnifierSyncApiMessage` `pid` and `view`~~ resolved: unused. The asm reads the fifth (`isSync`, `arg_20`), eighth (`hrOut`, `arg_38`) and ninth (`sizeOut`, `arg_40`) arguments, never `arg_28` (pid) or `arg_30` (view).
- ~~DWMCMD names~~ resolved as far as the binary allows: the type is `enum DWMCMD` (from the handler signatures), but its enumerator names are in no symbol of udwm, dwmredir or dwmcore. The payload types are named (`MAGN_FILTERLIST`, `MAGN_ADAPTERTEXTURES`, `MAGN_UPDATE_TEXTURES_PARAM`, `MilColorTransform`, `MILCMD_DWM_CAPTURE_METARENDERTARGET_BITSREPLY`), so the table describes each value by its handler.
