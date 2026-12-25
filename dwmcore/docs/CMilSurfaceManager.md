# CMilSurfaceManager

**Base:** `CMILCOMBase` (refcount + vptr at +0x00/+0x08, the interface `IMilRedirectedGDISurfaceManager` is the primary vtable) · **Implements:** `IMilRedirectedGDISurfaceManager` (`GetRedirSurface`), `HrFindInterface` · **Size:** not recovered (ctor 0x7FF4E1000C0; the fields used are at +0x08..+0x58)
**Source:** export/classes/CMilSurfaceManager.c (10 functions). Created by `CMilSurfaceManager::Create(IMilRedirectedGDISurfaceManager **)` (0x7FF4E100060). Related: `CMilRedirectedGDISurface.md`, `CSurfaceManager.md`, `CLogicalSurfaceHandleMap.md`.

## Purpose
The GDI-redirection side of the surface system, exposed to dwmredir through `IMilRedirectedGDISurfaceManager`. It maps a redirected GDI surface handle (`HLSURF`, the handle dwmredir gives for a window's GDI surface) to a `CMilRedirectedGDISurface` object (`GetRedirSurface`), creating it on first use. It also owns the **present-history** state for GDI surfaces: `UsePresentHistory`, `UsingPresentHistory`, `InitializePresentHistory`, `ResetPresentHistory` and `GetPresentHistory`, which fetch the notification tokens from the kernel (`DwmGetNotificationTokens`) for the DWM's GDI present history.

## Field layout (partly recovered)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | primary `IMilRedirectedGDISurfaceManager` vtable |
| +0x08 | `CMILCOMBase` (refcount) | | `CMILCOMBase::CMILCOMBase(this+8)` in the ctor |
| +0x18 | `DynArrayImpl<0>` (0x20 B) | m_tokens | present-history token storage: data +0x18 (`this[3]`), count +0x28? (`this[3]`, 8-byte elements) — used by `GetPresentHistory` (`*(this+24)+i`) |
| +0x38 | `DWORD` | m_presentHistoryCount | `this[12]` (number of present-history entries; `InitializePresentHistory` fills them) |
| +0x38 (byte) | `BYTE` | m_usePresentHistory | `this+56` (bool, set by `UsePresentHistory`, read by `UsingPresentHistory`) |
| +0x40 | `_RTL_GENERIC_TABLE` (0x48 B) | m_redirSurfaces | `HLSURF` → `CMilRedirectedGDISurface*` table: `RtlInsertElementGenericTable(this+64, {hls, surface}, 16)` (the 16-byte entries are `{HLSURF, surface}`) |

The +0x38 byte and DWORD overlap in the pseudocode (`this+56` is a byte, `this[12]` the DWORD at +0x60? — `this[12]` is at +0x60, not +0x38: the present-history count is at +0x60, see open questions).

## Vtable (primary, `IMilRedirectedGDISurfaceManager`)
`GetRedirSurface(HLSURF, IMilRedirectedGDISurface **)` (0x7FF4E0E2970) and the IUnknown slots; `HrFindInterface(GUID const &, void **)` (0x7FF4E141038) answers the interfaces this object exposes (the redirected surface manager interface; `E_NOINTERFACE` otherwise).

## Methods
### 0x7FF4E1000C0 `CMilSurfaceManager()`: `CMILCOMBase` ctor on +0x08; primary vptr; `DynArrayImpl<0>` at +0x18; the RTL table at +0x40 initialised.
### 0x7FF4E100060 `Create(IMilRedirectedGDISurfaceManager **out)`: allocates (`Alloc`), constructs and returns the manager with refcount 1 (failure → `E_OUTOFMEMORY`).
### 0x7FF4E1197D0 `~CMilSurfaceManager()`: releases the RTL table entries, the present-history storage, the base dtor.

### 0x7FF4E0E2970 `GetRedirSurface(HLSURF hls, IMilRedirectedGDISurface **out)`
1. `entry = RtlLookupElementGenericTable(m_redirSurfaces, &hls)`.
2. If found: `*out = entry.surface` (no AddRef in the pseudocode; the caller takes its own reference through the interface).
3. Else: `inserted = RtlInsertElementGenericTable(m_redirSurfaces, {hls, NULL}, 16)` (insert a placeholder); `surface = Alloc(…)` and `CMilRedirectedGDISurface::CMilRedirectedGDISurface(surface, hls, this)` (`hls`, the manager), store it in the entry; failure → `E_OUTOFMEMORY`, `DoStackCapture(…, 0x76)` / `0x7A`, and the placeholder is deleted (`RtlDeleteElementGenericTable`).
4. `*out = surface`.

### 0x7FF4E0B2CDC `UsingPresentHistory(int *out)`: `*out = m_usePresentHistory` (the byte at +0x38); return 0.
### 0x7FF4E0B3120 `UsePresentHistory(bool on)`: sets the flag (the present history is used for GDI presents when on).
### 0x7FF4E0FB8C0 `InitializePresentHistory()`: allocates the token storage and fetches the notification tokens for the DWM present history; failure → `DoStackCapture(hr, 0x118)`.
OpenDWM: one source per attached display's adapter, opened from the display's DC; the session's remote display, whose
DC has none, and an indirect display, whose DC opens its IddCx adapter, get the adapter that renders them
(`RemoteOutput::OpenRenderAdapter`, `CDWMOffScreenSwapChain.md`).
### 0x7FF4E0FB7CC `ResetPresentHistory()`: clears the tokens (`count = 0`).
### 0x7FF4E0B2D60 `GetPresentHistory(UINT index, BYTE *out, UINT *count)`
If the present history is not in use: return the "not used" result. Otherwise, if no tokens are initialised, `InitializePresentHistory()`. Then reads the token for `index` (bounds: `index < m_count`), and calls `DwmGetNotificationTokens(hdc, …)` (`DwmGetNotificationTokens` is a win32k export imported via the dwm API; `-1073741789` STATUS_… and `-2147024774` are tolerated, other errors → `DoStackCapture(hr, 0x139)` or `0x158`).
### 0x7FF4E0B3120 `UsePresentHistory(bool)`, 0x7FF4E141038 `HrFindInterface(GUID, void **)`: interface query (`E_NOINTERFACE` for unknown IIDs; the pseudocode returns `0x80004002`).

## Constants
- `IMilRedirectedGDISurfaceManager` (primary vtable), `IMilRedirectedGDISurface` (the returned objects).
- RTL entry size 16 bytes `{HLSURF; surface}`.
- Errors: `E_OUTOFMEMORY` (`DoStackCapture` 0x76, 0x7A), `DoStackCapture` 0x118, 0x139, 0x158.
- Tolerated HRESULTs in `GetPresentHistory`: `-1073741789` (0xC0000023 STATUS_BUFFER_TOO_SMALL) and `-2147024774` (0x8007007A ERROR_INSUFFICIENT_BUFFER).

## Relationships
- Users: dwmredir (through `IMilRedirectedGDISurfaceManager`), `CWindowNode` (GDI sprites, `CMilGdiSpriteBitmap`), `CComposition`.
- Creates: `CMilRedirectedGDISurface` (`CMilRedirectedGDISurface.md`).
- Related managers: `CSurfaceManager` (DX side), `CLogicalSurfaceHandleMap` (logical surface handles).

## Open questions
1. The exact position of the present-history count (+0x60 by `this[12]`, vs the byte at +0x38): both appear in the pseudocode; check the asm.
2. `GetPresentHistory`'s return codes (the `UsingPresentHistory` false path) and the token array element size.
3. The `HLSURF` type: a handle from `DwmHLSurf*` (win32k), opaque to dwmcore.

## Re-implementation (layer 10)

`src/CMilSurfaceManager.{h,cpp}`: 136 bytes. `+0x18` holds the sources, `+0x38` a flag, `+0x40` the table. `GetPresentHistory` and `InitializePresentHistory`
are in. Created by `MilTransport_CreateSurfaceManager`, which dwmredir calls.
