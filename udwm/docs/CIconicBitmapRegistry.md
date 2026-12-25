# CIconicBitmapRegistry

**Base:** none (standalone class, no refcount) · **Implements:** none · **Size:** 0x70 bytes in the original (`CDesktopManager` allocates `HeapAlloc(112)` at `CDesktopManager.c:1621`; instance pointer at `CDesktopManager+0x70`); ours 0x78, with OpenDWM's notify window at `+0x70` (PORT10, "Immersive windows" below)
**Source:** `../shared/dll/udwm/export/classes/CIconicBitmapRegistry.c` (19 functions; the vtable slot is in `_global.c`, 0x7FF72FC06F0)

## Purpose
Single global registry, owned by `CDesktopManager` (`CDesktopManager+0x70`), that decides which top-level windows get an application-supplied iconic bitmap (thumbnail or live-preview picture) and which get the icon fallback. It:
- sends `WM_DWMSENDICONICTHUMBNAIL` / `WM_DWMSENDICONICLIVEPREVIEWBITMAP` to windows that should provide a bitmap, with a 10 s timeout per request;
- receives the pixels that the application returns through `DwmSetIconicThumbnail` / `DwmSetIconicLivePreviewBitmap` (MIL redirection commands) and turns them into `CBitmapSource` objects;
- enforces a memory budget (`m_cMaxBitmaps`, derived from physical RAM) by evicting the oldest idle bitmap;
- tells each `CWindowIconic` which representation (0 icon / 1 waiting / 2 bitmap) to show, through `SetRepresentationType`.

It lives for the lifetime of the desktop manager (created in the startup path, `CDesktopManager.c:1621-1631`, `Init()` on the same object, destroyed in `~CIconicBitmapRegistry` and `vector deleting dtor`).

### Protocol, end to end
1. A window that wants a bitmap is marked iconic-capable (`+0x1D2 & 4`). Its representation becomes 1 (waiting) when `RegisterIconicRepresentation` finds that it can accept a bitmap.
2. `RequestBitmap(win, true)` puts `{now+10s, win}` on the pending queue and posts `WM_DWMSENDICONICTHUMBNAIL` (0x323, `lParam = MAKELONG(cy,cx)` of the ideal size) to the window. Live preview uses `WM_DWMSENDICONICLIVEPREVIEWBITMAP` (0x326) to the source window.
3. The application answers with `DwmSetIconicThumbnail` or `DwmSetIconicLivePreviewBitmap`. The request reaches udwm as a MIL redirection command (`SETICONICTHUMBNAIL` / `SETICONICLIVEPREVIEWBITMAP`) with the HWND, size and flags in the command and the pixels in the remote port view. `CWindowList::SetIconicThumbnail` / `SetIconicLivePreviewBitmap` look up the CWindowData by HWND and pass the PID, size, pixel pointer and flags to `BitmapReceived` / `LivePreviewBitmapReceived`.
4. `BitmapReceived` checks the owning PID, the iconic capability, the buffer size (`4*w*h`) and the ideal size, computes a destination size, and calls `CBitmapSource::Create` (copies the pixels into WIC 32bppPBGRA, scales with a linear WIC scaler if needed). `AcceptBitmap` then stores it on the window (`+0x118`), enforces the budget by evicting `idle[0]`, and calls `CWindowIconic::SetBitmap` to show it.
5. `LivePreviewBitmapReceived` does the same for the live-preview iconic, without scaling, and stores the POINT offset at `+0x68`. It also rejects bitmaps larger than the window's restore rectangle.
6. A request not answered within 10 s is expired by `ProcessTick` (flag 0x20), and the window falls back to the icon representation (0).
7. `IconicRepresentationDestroyed` / `WindowCanHaveIconicBitmapChanged` / `WindowDestroyed` / `InvalidateBitmaps` clear state when the window changes.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CIconicBitmapRegistry::vftable` @ 0x7FF72FE3E30 (slot 0 = vector deleting dtor 0x7FF72FC06F0) |
| +0x08 | DWORD | m_cMaxBitmaps | budget set by `Init()`. `CanAcceptBitmap` and `AcceptBitmap` compare against it. |
| +0x10 | DynArrayImpl<0> | m_rgpIdleBitmaps | `CWindowData*` list (8-byte elements). Data ptr @+0x10. Capacity DWORD @+0x24. Count DWORD @+0x28. Windows that have a bitmap but are not in use. Index 0 is the oldest and is evicted first. |
| +0x30 | DynArrayImpl<0> | m_rgPendingRequests | 16-byte elements `{ double expiry; CWindowData* window; }`. Data @+0x30, capacity @+0x44, count @+0x48. Queue in increasing expiry order. `window == (CWindowData*)-1` means the live-preview request. |
| +0x50 | DWORD | m_cInUse | number of windows whose bitmap is the displayed representation (`RegisterBitmapInUse`) |
| +0x54 | DWORD | m_cPendingBitmaps | number of windows that wait for a bitmap and have none (`RegisterBitmapPending`) |
| +0x58 | BYTE | m_bLivePreviewActive | live-preview bitmap is currently set (`LivePreviewBitmapReceived` sets 1; `ClearBitmap(-1)` clears) |
| +0x59 | BYTE | m_bLivePreviewRequested | live-preview request outstanding (`RequestBitmap(-1, true)`) |
| +0x5A | BYTE | m_bLivePreviewExpired | live-preview request timed out (`ProcessTick`) |
| +0x60 | CWindowIconic* | m_pLivePreviewIconic | the live-preview iconic. AddRef'd in `RegisterIconicRepresentation`, released in `OnLivePreviewDismissed` and the dtor. |
| +0x68 | POINT | m_ptLivePreviewOffset | (x,y) offset of the live-preview bitmap, copied from the message payload (`MILCMD ... +0x14`) in `LivePreviewBitmapReceived`. Read by `CWindowIconic::GetWindowRectForLivePreview`. |
| +0x70 | HWND | m_hwndImmersiveNotify | **OpenDWM (PORT10), not in the original**: the shell's window asked for immersive windows' logos (`SetImmersiveNotifyWindow`; 10240's registry `+0x50`). Null until the shell names one |

Per-window fields used here (`CWindowData`, the window passed in as `a2`):
| Offset | Use |
|--------|-----|
| +0x28 | HWND. Target of `PostMessage` and `GetWindowThreadProcessId`. |
| +0x118 (280) | `CBitmapSource*` app bitmap (AddRef'd, owned by the registry). |
| +0x138 (312) | `CWindowIconic*` (the window's iconic; see CWindowIconic.md). |
| +0x1D2 (466) | window bit flags: 0x04 `DWMWA_HAS_ICONIC_BITMAP` (the app supplies bitmaps); 0x08 `DWM_SIT_DISPLAYFRAME` of the last bitmap (message flags bit 0); 0x10 request pending; 0x20 request expired (`ProcessTick`) |

Desktop manager fields used: `+0x20` MIL channel, `+0x1B` (27) BYTE "iconic queue non-empty" (drives `ProcessTick` from the desktop tick, `CDesktopManager.c:548`), `+0x70` this registry, `+0x80` WIC imaging factory (via CBitmapSource).

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FC06F0 | `CIconicBitmapRegistry::\`vector deleting destructor'` -> `~CIconicBitmapRegistry` (0x7FF72FC0730) |

## Methods

### `CIconicBitmapRegistry::CIconicBitmapRegistry(void)` — 0x7FF72FB69E8
`vftable = CIconicBitmapRegistry::vftable`; `DynArrayImpl<0>(this+0x10, 0, 0)`; `DynArrayImpl<0>(this+0x30, 0, 0)`. Does NOT clear +0x08, +0x50..+0x68 (zeroed by the 112-byte heap allocation or by `CDesktopManager`). `Init()` must be called.

### `HRESULT CIconicBitmapRegistry::Init(void)` — 0x7FF72FB6A40
```
status = NtQuerySystemInformation(SystemBasicInformation (0), buf, 0x40, NULL)
if (status < 0) return hr = status | 0x10000000      // HRESULT_FROM_NT, trace line 0x2C
ram = (uint32)(buf.NumberOfPhysicalPages * buf.PageSize)   // 32-bit multiply, truncated
// buf: PageSize at +0x08, NumberOfPhysicalPages at +0x0C (SYSTEM_BASIC_INFORMATION)
if (ram <= 0x40000000)  m_cMaxBitmaps = 8
else                    m_cMaxBitmaps = (int)(4 * (3*ram + 0x40000000) / 0xC0000000) + 8   // 64-bit arithmetic
return 0
```
The 0x40000000 (1 GiB) threshold and the 4*(3R+1G)/(3G) formula are exact. The truncation of the product to 32 bits happens in `v4 = (unsigned)(v9*v8)`, so machines with >= 4 GiB of RAM get a wrapped value. Preserve this or fix deliberately.

### `void CIconicBitmapRegistry::WindowDestroyed(CWindowData* win)` — 0x7FF72FA2A60
`win+0x1D2 &= 0xC7` (clears 0x08, 0x10, 0x20); `RequestBitmap(win, false)` (cancel); `ClearBitmap(win)`.

### `void CIconicBitmapRegistry::ClearBitmap(CWindowData* win)` — 0x7FF72FA2AA0
- `win == (CWindowData*)-1` (live preview): `iconic = this[12]`; `this+0x58 = 0`. (No bitmap release here; the iconic's bitmap is released through `SetBitmap(iconic, null)` at the end.)
- Else:
  - If `win+0x118 == null` -> return (no-op; nothing to clear).
  - Remove `win` from `m_rgpIdleBitmaps` (linear search, shift down, count--) if present.
  - `Release(win+0x118); win+0x118 = null`.
  - `iconic = win+0x138`.
  - ETW `UdwmManageIconicThumbnail` opcode 2 (clear) with `win+0x28` (gate in Notes).
- If `iconic` != null: `CWindowIconic::SetBitmap(iconic, null, false, true)`.

### `HRESULT CIconicBitmapRegistry::RequestBitmap(CWindowData* win, bool send)` — 0x7FF72FA2AE0
Used both to send a request (`send == true`) and to cancel one (`send == false`). `win == -1` denotes the live preview.
1. `idx = FindWindowDataIndex(win)` in the pending queue. If found: remove the entry (shift down, count--) and set `wasPending = true`.
2. If `!send`:
   - If `wasPending`: if `win == -1` -> `this+0x59 = 0`, else `RegisterBitmapPending(win, false)`. Then `desktop+0x1B = (count != 0)`.
   - Return.
3. `now = CDesktopManager::GetGlobalTime()`; `expiry = now + 10.0`. Append `{expiry, win}` to the pending queue (`AddMultipleAndSet(+0x30, 16, 1, &entry)` on growth; overflow of count+1 -> 0x80070216, trace 0xB0).
4. If `win == -1`:
   - `hwnd = (this[12]+0x48)->+0x28` (the live-preview iconic's source window HWND).
   - `this+0x59 = 1`.
   - If `!wasPending`: `PostMessageW(hwnd, 0x326 /* WM_DWMSENDICONICLIVEPREVIEWBITMAP */, 0, 0)`.
5. Else:
   - `hwnd = win->+0x28`.
   - `RegisterBitmapPending(win, true)`.
   - If `!wasPending` and `DwmGetIdealIconicThumbnailSize(&sz)` returns nonzero: `PostMessageW(hwnd, 0x323 /* WM_DWMSENDICONICTHUMBNAIL */, 0, lParam = (sz.cx << 16) | (sz.cy & 0xFFFF))`. Note: `lParam = MAKELONG(cy, cx)`, width in the high word.
6. ETW `UdwmManageIconicThumbnail` opcode 3 (request) with `hwnd` (gate in Notes).
7. If `desktop+0x1B == 0`: set it to 1 and call `CDesktopManager::PostStartAnimations(desktop)` (trace 0x135).

### `DWORD CIconicBitmapRegistry::FindWindowDataIndex(CWindowData* win)` — 0x7FF72FA2B50
Linear search of the pending queue (16-byte elements, compare at element+8). Returns the index, or `count` if not found.

### `HRESULT CIconicBitmapRegistry::WindowCanHaveIconicBitmapChanged(CWindowData* win)` — 0x7FF72FA6BC4
Called by `CWindowList` (CWindowList.c:1572) when a window's iconic-bitmap capability changes.
1. If `win+0x138 != null` (has an iconic):
   - `win+0x1D2 &= 0xD7` (clears 0x08 and 0x20)
   - `Release(win+0x118); win+0x118 = null`
   - `RequestBitmap(win, false)` (cancel; trace 0x2BB on error)
   - `ClearBitmap(win)`
   - `CWindowIconic::OnRepresentationTypeUpdated(win+0x138)` (trace 0x2BD on error; then return that error, skipping step 2)
2. If `this[12]` (live-preview iconic) exists and its source (`+0x48`) == `win`:
   - `this+0x5A = this+0x58 = this+0x59 = 0`
   - `RequestBitmap(-1, false)` (0x2C5), `ClearBitmap(-1)`, `CWindowIconic::OnRepresentationTypeUpdated(this[12])` (0x2C7).

### `HRESULT CIconicBitmapRegistry::RegisterIconicRepresentation(CWindowIconic* iconic, IconicRepresentationType* out)` — 0x7FF72FD6C2C
Decides the representation (0, 1, or 2) for `iconic`. Writes `*out`. Return value is ignored by its callers.
```
src = iconic->+0x48
oldWasBitmap = (iconic->+0x10 == 2)
if (iconic->+0x14 /* m_bLivePreview */) {
    if (this[12] && this[12] != iconic) OnLivePreviewDismissed()
    if (!this[12]) { this[12] = iconic; AddRef(iconic) }
    key       = -1
    hasBitmap = this+0x58                      // m_bLivePreviewActive
    expired   = this+0x5A                      // m_bLivePreviewExpired
    pending   = this+0x59                      // m_bLivePreviewRequested
    canAccept = (src+0x1D2 & 4) != 0
} else {
    key       = src
    hasBitmap = (src+0x118 != null)
    expired   = (src+0x1D2 & 0x20) != 0
    pending   = (src+0x1D2 & 0x10) != 0
    canAccept = CanAcceptBitmap(src)
}
type = hasBitmap ? 2 : ((canAccept && !expired) ? 1 : 0)
*out = type
if (type != 1 || pending || RequestBitmap(key, send=true) succeeds) {
    if (oldWasBitmap != (type==2) && key != -1) RegisterBitmapInUse(src, type==2)
    ETW UdwmSelectIconicRepresentation opcode (type==1 ? 5 : type==2 ? 6 : 4)
} else trace 0x8B, return the error
```
Notes:
- For live preview (`key == -1`) the in-use bookkeeping is skipped.
- A window with request state 0x20 (expired) gets representation 0 even when it could accept a bitmap.
- `type == 1` (waiting) is the only case that sends a request. If the request fails the iconic reports an error.
- The `pending` term short-circuits the request: an already-pending window is not re-requested.

### `void CIconicBitmapRegistry::IconicRepresentationDestroyed(CWindowData* win)` — 0x7FF72FD6DEC
`win+0x1D2 &= ~0x20`; `RegisterBitmapPending(win, false)`; if `win+0x118 != null`: `RegisterBitmapInUse(win, false)`.

### `void CIconicBitmapRegistry::RegisterBitmapInUse(CWindowData* win, bool inUse)` — 0x7FF72FD6E1C
- `inUse == true`: `m_cInUse++`; remove `win` from the idle list (linear search, shift down, count--).
- `inUse == false`: `m_cInUse--`; append `win` to the idle list (grow via `AddMultipleAndSet(+0x10, 8, 1, &win)` if `count+1 > capacity`; overflow -> trace 0xB0).

### `void CIconicBitmapRegistry::RegisterBitmapPending(CWindowData* win, bool pending)` — 0x7FF72FD6F00
```
if (win+0x118 == null):
    if (pending) { if (!(win+0x1D2 & 0x10)) m_cPendingBitmaps++ }
    else          { if ( win+0x1D2 & 0x10)  m_cPendingBitmaps-- }
win+0x1D2 &= ~0x10; win+0x1D2 |= (pending ? 0x10 : 0)
```

### `bool CIconicBitmapRegistry::CanAcceptBitmap(CWindowData* win)` — 0x7FF72FD6BF4
```
return (win+0x1D2 & 4) && ( win+0x118 != null
                         || (win+0x1D2 & 0x10)            // a request is already pending
                         || (m_cInUse + m_cPendingBitmaps) < m_cMaxBitmaps )
```
Note: the idle list count is intentionally not in this sum. Idle bitmaps are evictable.

### `void CIconicBitmapRegistry::AcceptBitmap(CWindowData* win, CBitmapSource* bmp)` — 0x7FF72FD6F48
1. `hadBitmap = (win+0x118 == null)` (sic: sets `v5 = win+0x118 == 0`, so `v5` means "had no bitmap").
2. `win+0x1D2 &= ~0x20`.
3. `RequestBitmap(win, false)` (cancel any outstanding request).
4. If `count(idle) + m_cInUse + m_cPendingBitmaps > m_cMaxBitmaps`: `ClearBitmap(idle[0])`. The `idle[0]` element is the oldest (`/src` first checks that there is one).
5. If `hadBitmap`: append `win` to the idle list (grow as in `RegisterBitmapInUse`).
6. `Release(win+0x118)`; `win+0x118 = bmp`; `AddRef(bmp)`.
7. ETW `UdwmManageIconicThumbnail` opcode 0 (accept).
8. If `win+0x138` (iconic): `CWindowIconic::SetBitmap(iconic, bmp, (win+0x1D2 & 8) != 0, true)`; if `hadBitmap`: `CWindowIconic::OnRepresentationTypeUpdated(iconic)`.

### `HRESULT CIconicBitmapRegistry::BitmapReceived(CWindowData* win, ULONG pid, UINT w, UINT h, void* pixels, ULONGLONG size, ULONG flags)` — 0x7FF72FD70F4
Thumbnail bitmap delivery. Call chain: `CWindowList::SetIconicThumbnail` (CWindowList.c:4760). Validation is in this order; any failure returns the stated error:
1. Require `win+0x1D2 & 4` AND `size >= 4 * (uint)(w*h)` AND `GetWindowThreadProcessId(win->HWND, &owner)` AND `pid == owner`. Otherwise: ETW opcode 1, return E_INVALIDARG (0x80070057; trace 0x1B3).
2. If `!CanAcceptBitmap(win)`: ETW opcode 1, return S_OK (silently dropped).
3. If `DwmGetIdealIconicThumbnailSize(&ideal)` fails: ETW opcode 1, return E_FAIL (0x80004005; trace 0x1C3).
4. Compute the destination size (below) and call `CBitmapSource::Create(srcW=w, srcH=h, dstW, dstH, pixels, channel, &bmp)` (trace 0x1D4 on error).
5. On success: `win+0x1D2 bit 0x08 = flags & 1`; `AcceptBitmap(win, bmp)`. Release the local `bmp` reference.

Destination size (exact, `ideal = (IC, IH)`, `dW`/`dH` = output, `w`,`h` = input, all 32-bit signed products):
```
dW = w; dH = h
if (w <= IC || w*IH > h*IC) {
    if (h > IH && w*IH > h*IC) { dW = MulDiv(w, IH, h); dH = IH }
} else {
    dW = IC; dH = MulDiv(h, IC, w)
}
```
`MulDiv` is the Win32 rounded version (`(a*b + c/2)/c`, returns -1 on overflow/zero divisor). Inputs that are already within the box keep their size.

### `HRESULT CIconicBitmapRegistry::LivePreviewBitmapReceived(CWindowData* win, ULONG pid, UINT w, UINT h, POINT* offset, void* pixels, ULONGLONG size, ULONG flags)` — 0x7FF72FD73F8
Call chain: `CWindowList::SetIconicLivePreviewBitmap` (CWindowList.c:4814). `offset = cmd+0x14`, `flags = cmd+0x1C`.
1. Require `win+0x1D2 & 4` AND `size >= 4*(uint)(h*w)` AND pid matches the HWND owner. Otherwise: ETW opcode 1, E_INVALIDARG (trace 0x201).
2. `rect = GetWindowRestoreRect(owner-or-win, &r, false)`; `W = max(0, r.right-r.left)`, `H = max(0, r.bottom-r.top)`. Let `obj = (owner-or-win)`. If `obj+0x130` is non-null (`p = obj->+0x130`, then `q = p->+0x18`), then `W = max(W, q->RECT.right - q->RECT.left)` and `H = max(H, q->RECT.bottom - q->RECT.top)` with the RECT at `q+0x30`. `obj+0x130` is the window's `CWindowSnapshot` and `q` its frozen `CWindowData` copy, so the RECT is the snapshot's `m_rcVisual`. Failure -> trace 0x20C.
3. If `w > W || h > H`: ETW opcode 1, E_INVALIDARG (trace 0x217).
4. If `this[12]` exists and its source == `win`:
   - `bmp = CBitmapSource::Create(w, h, w, h, pixels, channel, &bmp)` (no scaling; trace 0x223 on error).
   - If `this+0x59` (request outstanding): `RequestBitmap(-1, false)` (trace 0x228 on error).
   - `first = (this+0x58 == 0)`; `this+0x5A = 0`; `this+0x58 = 1`; `this+0x59 = 0`.
   - `m_ptLivePreviewOffset = *offset` (+0x68).
   - `CWindowIconic::SetBitmap(this[12], bmp, flags & 1, true)`; if `first`: `CWindowIconic::OnRepresentationTypeUpdated(this[12])`.
   - ETW opcode 0 (accept). Release local `bmp`.
5. Else: ETW opcode 1, return S_OK (dropped silently).

### `void CIconicBitmapRegistry::OnLivePreviewDismissed(void)` — 0x7FF72FBFC28
If `this+0x59`: `RequestBitmap(-1, false)`. Then `this+0x5A = this+0x58 = this+0x59 = 0`; if `this[12]`: Release and null.

### `HRESULT CIconicBitmapRegistry::InvalidateBitmaps(CWindowData* win, ULONG pid)` — 0x7FF72FC4AE4
Called from `CWindowList` (CWindowList.c:4464), the `DwmInvalidateIconicBitmaps` path.
1. Verify `GetWindowThreadProcessId(win->HWND) == pid`; else E_INVALIDARG (trace 0x25A).
2. If `win+0x118 != null && CanAcceptBitmap(win)`:
   - `win+0x1D2 &= 0xD7`
   - if `win+0x138`: `RequestBitmap(win, true)` (trace 0x265); else `ClearBitmap(win)`.
3. If `this[12]` and `this[12]->+0x48 == win` and `!this+0x59`:
   - `this+0x5A = 0`; `RequestBitmap(-1, true)` (trace 0x271).

### `void CIconicBitmapRegistry::ProcessTick(void)` — 0x7FF72FD77FC
Called from the desktop tick when `desktop+0x1B` is set (`CDesktopManager.c:548`).
```
now = GetGlobalTime()
i = 0
while (i < count && pending[i].expiry <= now) {
    w = pending[i].window
    if (w == -1) { this+0x5A = 1; this+0x59 = 0; iconic = this[12] }
    else         { RegisterBitmapPending(w, false); w+0x1D2 |= 0x20; iconic = w+0x138 }
    ClearBitmap(w)
    if (iconic) OnRepresentationTypeUpdated(iconic)    // trace 0x2F6 on error
    i++
}
remove the first i entries from the queue (memmove 16*i, count -= i)
desktop+0x1B = (count != 0)
```
A timed-out window gets flag 0x20 and falls back to the icon. It can request again only after `AcceptBitmap`, `IconicRepresentationDestroyed` or `WindowCanHaveIconicBitmapChanged` clears 0x20.

## Immersive windows (PORT10, OpenDWM 1.5)

Not in the original: 10240's `CImmersiveIconicBitmapRegistry` and `CImmersiveWindowIconic`, for the iconic
representation of an immersive window (a Store app's), folded into this registry. The shell (twinui, in explorer's
process) draws the app's logo on the app's colour; the DWM asks for it and shows it (`../../docs/dwmapi-stubs-plan.md`
§3.4).
- **An immersive window:** `CWindowData::IsImmersiveWindow`, the window's ExStyle2 bit `0x400000` (OpenDWM's ChildCreate
  `0x4F000023` carries it to dwmredir); never on Windows 7. 10240's also counts its bands 8 to 11, which the stream does
  not carry.
- **`SetImmersiveNotifyWindow(hwnd)`** (10240's `SetNotifyWindow` `0x180047BFC`): from `ProcessAsyncDwmMessage`'s
  `0x4F000022`, any sender. Kept only when the window's process is the shown shell window's
  (`CWindowList::m_hwndShell`); any other is ignored.
- **`IsImmersiveIconic(win)`:** a notify window and an immersive window. Such a window can take a bitmap without
  `DWMWA_HAS_ICONIC_BITMAP` (`CanAcceptBitmap`), so its iconic waits for one.
- **`RequestBitmap`:** for such a window the request goes to the notify window, not the window:
  `WM_DWMSENDICONICTHUMBNAIL`, wParam the window, lParam `MAKELPARAM(c, c)` with `c = MulDiv(30, dpi, 96) + 2` (10240's
  `GetImmersiveIconContainerSize` `0x1800708A0`: 30 scaled by the device scale factor, plus 2, for a thumbnail narrower
  than 320; it asks 310 or 620 for larger views, which Windows 7's thumbnails do not have). The timeout and the budget are
  the original's.
- **`BitmapReceived`:** such a window also takes the bitmap from the shell's process (10240's `BitmapReceived`
  `0x1800704F4`). The plate's first pixel becomes the window's colour (`m_crImmersiveIconic`, `WD4_IMMERSIVE_ICONIC_COLOR`).
  Then as any bitmap: scaled into the ideal size, `AcceptBitmap`.
- **The colour alone:** `CWindowList::SetIconicBitmapBackgroundColor` (`0x4F000021`).
- **The look:** `CWindowIconic.md`, "Immersive windows".
- Live preview (Aero Peek) keeps the original's rule: only `DWMWA_HAS_ICONIC_BITMAP` windows are asked.
- Not done: 10240's thumbnail property flag `0x800000`, which shows the immersive look even for a window with content.
- Test: `ThumbnailTests` `CIconicBitmapRegistry_ImmersiveLogo`.
- **10240's own registry, not copied** (read from its code and disassembly, 2026-12-12). Its protocol and drawing are
  right, but its cache is not:
  - A resource's use count (`+44`) starts at 1, rises with every registration (`_RegisterIconicRepresentation`, again
    for every picture that arrives) and falls only when `CImmersiveWindowIconic::Create` fails. `_AcceptBitmap`'s
    eviction (use count 0) therefore never runs. With more resources than the cap, a picture is dropped after the
    pending mark is cleared, the thumbnails register again, and a window with no picture asks again: the DWM asks
    for each picture it drops, for as long as the shell answers.
  - The cap (`Init` `0x180047C90`) multiplies the page size by the page count in 32 bits (`imul eax`), so memory counts
    modulo 4 GB and the branch for 4 GB or more (20) can never run: 8 on 4, 8 or 16 GB.
  - `CImmersiveIconicResource::SetBitmapResource` replaces a picture of the same size with
    `DynArray<CBitmapSource*>::Remove`, which does not release it: one bitmap leaks per resend
    (`BitmapReceived` takes pictures nobody asked for).
  - No timeout: a request whose answer never comes, because there was no notify window yet, the shell's window was
    gone after an explorer restart, or the picture was refused, leaves the window's placeholder for its lifetime.
  - `SetIconicBitmapBackgroundColor` does not redraw an iconic already shown.
  Ours takes Windows 7's budget, timeout and release, asks only with a notify window, and redraws on a colour. The
  pseudocode's other oddities (`_AcceptBitmap`'s `v11`, `_IsImmersiveIconic`'s `v3`/`v4`, `Initialize`'s unchecked
  bitmap) are not bugs: the registers survive the calls, and that bitmap was found under the same lock.

## Constants, strings, registry values, messages
- Window messages (sent with `PostMessageW`):
  - `0x0323` `WM_DWMSENDICONICTHUMBNAIL`: `wParam = 0`, `lParam = MAKELONG(cy, cx)` of `DwmGetIdealIconicThumbnailSize`. Posted to the window's HWND. Only when the request is new and the ideal size call returns nonzero.
  - `0x0326` `WM_DWMSENDICONICLIVEPREVIEWBITMAP`: `wParam = 0`, `lParam = 0`. Posted to the HWND of the live-preview iconic's source window, only when the request is new.
  - These values match the public Win7 SDK names. The binary uses them directly.
- Live-preview sentinel: `(CWindowData*)-1` (`0xFFFFFFFFFFFFFFFF`) used as the window key everywhere the registry takes a `CWindowData*`.
- Request timeout: `10.0` seconds (double), added to `CDesktopManager::GetGlobalTime()`.
- Memory budget: 8 bitmaps at or below 1 GiB RAM; otherwise `8 + 4*(3R + 1GiB)/(3GiB)` (integer), with R in bytes (32-bit wrapped product, see Init).
- Message payload layouts (from the MIL redirection command, read in `CWindowList`):
  - `SETICONICTHUMBNAIL`: HWND at `+0x04`, width `+0x0C`, height `+0x10`, flags `+0x14`.
  - `SETICONICLIVEPREVIEWBITMAP`: HWND `+0x04`, width `+0x0C`, height `+0x10`, POINT offset `+0x14`, flags `+0x1C`.
  - `_REMOTE_PORT_VIEW` (second argument): size `+0x08` (QWORD), base pointer `+0x10`. The pixel buffer is `base`, `size` bytes, BGRA 32 bpp (`GUID_WICPixelFormat32bppPBGRA`), `4*w*h` bytes required.
- ETW (provider `Microsoft_Windows_Dwm_UdwmHandle`, `dword_7FF72FEA1DC` is the enabled flag, `byte_7FF72FEA1E0` the level, `qword_7FF72FEA1C8`/`1D0` the keyword masks). Gate used in every trace: `enabled && (level >= 4 || level == 0) && (AnyKeyword & 0x8000000000000001) && ((AllKeyword & 0x8000000000000001) == AllKeyword)`.
  - `UdwmManageIconicThumbnail` opcodes: 0 accept, 1 rejected/failed, 2 clear, 3 request.
  - `UdwmSelectIconicRepresentation` opcodes: 4 representation 0, 5 representation 1, 6 representation 2.
- Trace line numbers are IDs passed to `MilInstrumentationCheckHR`. They are useful for matching error sites to the original source, not for behaviour.
- HRESULTs: `0x80070057` E_INVALIDARG, `0x8007000E` E_OUTOFMEMORY, `0x80004005` E_FAIL, `0x80070216` ERROR_ARITHMETIC_OVERFLOW (count overflow), `0x80070006` E_HANDLE (from CBitmapSource::Create, null result).
- Image size from the app is never trusted. It is checked against the buffer size and against the window's restore rect (live preview only).

## Relationships
- Owned by `CDesktopManager` (`+0x70`). `CDesktopManager` calls `Init`, `ProcessTick`, `OnLivePreviewDismissed`.
- Called by `CWindowList` for the MIL redirection commands (`SetIconicThumbnail`, `SetIconicLivePreviewBitmap`, `InvalidateIconicBitmaps`, `WindowCanHaveIconicBitmapChanged`, `WindowDestroyed` at CWindowList.c:576).
- Called by `CWindowData` (`IconicRepresentationDestroyed` at CWindowData.c:692).
- Calls into `CWindowIconic` (`SetBitmap`, `OnRepresentationTypeUpdated`), `CBitmapSource::Create` (raw-pixel overload, CBitmapSource.c:822), `CDesktopManager::GetGlobalTime`, `CDesktopManager::PostStartAnimations`, `CWindowData::GetMDIOwner`, `CWindowData::GetWindowRestoreRect`, `DwmGetIdealIconicThumbnailSize` (`_global.c:0x7FF72FE0390`), `NtQuerySystemInformation`, `PostMessageW`, `GetWindowThreadProcessId`.

## Layer 6 findings (re-implementation, `src/CIconicBitmapRegistry.cpp`)
- Window flags (`CWindowData+0x1D2`, `/src` names): 0x04 `WD2_HAS_ICONIC_BITMAP` (DWMWA_HAS_ICONIC_BITMAP), 0x08
  `WD2_ICONIC_DISPLAYFRAME` (the message flags' bit 0 is `DWM_SIT_DISPLAYFRAME`), 0x10
  `WD2_ICONIC_REQUEST_PENDING`, 0x20 `WD2_ICONIC_REQUEST_EXPIRED`. `+0x118` is `m_pIconicBitmap`.
- The `MilInstrumentationCheckHR` ignore list `0x7FF72FE47F0` (1 entry) is `{E_INVALIDARG}`.
- `obj+0x130` in `LivePreviewBitmapReceived` is the window's `CWindowSnapshot` (`q` = its record).
- `BitmapReceived`'s scaling, checked in the asm (0x7FF72FD725F): a bitmap wider than the ideal size and **not**
  relatively wider than the box (`IH*cx <= IC*cy`) is scaled to the ideal width, which can leave it taller than
  the box; a relatively wider one is only scaled when it is also taller than the box, to the ideal height. The
  comparisons look inverted but are what the binary does; `/src` keeps them.
- **Bug §16.2 fixed** (64-bit RAM product).
- **Bug §16.17** (fixed): `RegisterIconicRepresentation` calls `RegisterBitmapInUse(win, false)` whenever a bitmap
  representation becomes something else, which only happens after the bitmap is gone (`ClearBitmap` on a timeout,
  a capability change). The window is then appended to the idle list without a bitmap; `ClearBitmap` returns early
  for windows without a bitmap, so the entry is never removed. It outlives the window record (a dangling pointer
  that `AcceptBitmap`'s eviction later passes to `ClearBitmap`), and while it is `idle[0]` it also blocks every
  eviction. `/src` appends only windows that still have a bitmap.
- Host tests: `CIconicBitmapRegistry_ThumbnailBitmaps` (request, spinner, scaling, invalidation, timeout) and
  `_Budget`. On the Windows 7 VM an app answering `WM_DWMSENDICONICTHUMBNAIL` (200 x 103 requested) gets the same
  iconic thumbnail as with the original.

## Re-implementation notes
- Layout: the object is exactly 0x70 bytes, so `static_assert(sizeof(CIconicBitmapRegistry) == 0x70)`. Initialise +0x08 and the flags (+0x58..+0x5A) and +0x60 explicitly. The original relies on zeroed heap memory and only partly sets them in the constructor.
- The two DynArrays are plain pointer/count vectors (no template parameters that matter). The element size is passed per call (8 for CWindowData*, 16 for the request entry).
- `RegisterIconicRepresentation` must not call `RequestBitmap` for live preview (`key == -1` is special-cased in `in-use`).
- Order inside `AcceptBitmap` matters: cancel the request, evict if over budget, then add to the idle list, then store the bitmap, then call `SetBitmap` on the iconic.
- The live-preview offset (`+0x68`) and the window's `+0x1D2` bits are shared with `CWindowIconic::GetWindowRectForLivePreview` and `CWindowList`. Keep the offsets identical.
- `ProcessTick` relies on the queue being sorted by expiry. Append order in `RequestBitmap` guarantees that; do not reorder.
- Self-eviction: when the window that receives a new bitmap already holds the oldest idle one (`idle[0]`) and the budget is exceeded, `AcceptBitmap` evicts its own old bitmap. `hadBitmap` was computed before, so the window is not re-added to the idle list and holds the new bitmap outside both lists until its representation changes (`RegisterBitmapInUse` puts it back). The budget is only exceeded this way because `CanAcceptBitmap` doesn't count idle bitmaps. `/src` keeps the behaviour.
- ETW calls are optional. They can be replaced by no-ops, but the gating expression is documented here in case traces are needed.

## Open questions
None open.

Resolved:
- ~~`m_cMaxBitmaps` users~~ resolved: registry `+0x08` is written in `Init` (0x7FF72FB6AB1) and read in `CanAcceptBitmap` (0x7FF72FD6C14) and in `AcceptBitmap`'s eviction test (0x7FF72FD6F90). (An earlier version of this note missed the `AcceptBitmap` read.)
- ~~Flag `win+0x1D2 & 0x08` and the message `flags & 1`~~ resolved: `flags` is the `dwSITFlags` argument of `DwmSetIconicThumbnail` / `DwmSetIconicLivePreviewBitmap`, and its only defined bit, 1, is `DWM_SIT_DISPLAYFRAME` (dwmapi.h: draw a frame around the bitmap). `BitmapReceived` keeps it in `+0x1D2` bit 0x08 (`WD2_ICONIC_DISPLAYFRAME` in `src/CWindowData.h`), and both paths pass it to `CWindowIconic::SetBitmap` as its "display frame" argument.
- ~~Registry `+0x68`~~ resolved: the live-preview offset (`DwmSetIconicLivePreviewBitmap`'s `pptClient`), written here and read by `CWindowIconic::GetWindowRectForLivePreview`.
- ~~The second extent in `LivePreviewBitmapReceived` step 2~~ resolved: `obj+0x130` is the window's `CWindowSnapshot` (`m_pSnapshot`), `+0x18` of that is the snapshot's frozen `CWindowData` copy, and `+0x30` of the copy is its `m_rcVisual`. So a live-preview bitmap may be as large as the restore rectangle or the window as it was when the snapshot was taken, whichever is larger.
- ~~Does the cancel in `AcceptBitmap` change `+0x118`?~~ resolved: no. In the binary `+0x118` is written only by `ClearBitmap`, `WindowCanHaveIconicBitmapChanged` and `AcceptBitmap` itself; `RequestBitmap(win, false)` and the `RegisterBitmapPending` it calls only read it. The eviction that follows can change it, though, see Re-implementation notes.
- ~~`m_cInUse` for representation 1~~ resolved: intended. A waiting window (type 1) has no bitmap yet and is counted by `m_cPendingBitmaps` (`RegisterBitmapPending`, which counts only windows without a bitmap). `m_cInUse` counts displayed bitmaps (type 2) and the idle list the stored but undisplayed ones, so each slot of the budget is counted once.
