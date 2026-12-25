# CFlip3DAccessible

**Base:** `CBaseObject` (primary interface; refcount +0x08) · **Implements:** `IAccessible` (secondary interface at +0x10; `IDispatch` slots stubbed, see below) · **Size:** 0x18 bytes (`HeapAlloc(24)` in `CFlip3DAccessible::Create`)
**Source:** `../shared/dll/udwm/export/classes/CFlip3DAccessible.c` (42 functions/thunks; the file covers the whole IAccessible surface). The scalar deleting destructor (vtable slot 0 of the primary vtable, 0x7FF72FD6AC8) is not in this file.
**Platform:** OLEACC (`AccessibleObjectFromWindow`), OLEAUT32 (`SysAllocString`), USER32 (`GetWindowRect`, `GetDesktopWindow`, `GetModuleHandleW`, `LoadStringW`).

## Purpose
MSAA (Microsoft Active Accessibility) object for the Flip3D (Alt-Tab 3D) switcher. The Flip3D itself is exposed as a list (`ROLE_SYSTEM_LIST`, child 0 = the switcher as a whole). Each window in the 3D stack is a child with `ROLE_SYSTEM_LISTITEM`, numbered 1..N from the front window. Accessibility clients (screen readers, UI automation bridges) call IAccessible methods on this object; the methods read the live Flip3D state under `CDesktopManager::s_csDwmInstance`.

`CDesktopManager` creates it on demand: `CDesktopManager.c:2905` (`CFlip3DAccessible::Create(desk+0x2B0)`, with the flag byte `desk+0x16 = 1` set at the same time). The Flip3D object is `desk+0x2A8` (CFlip3D*), and the Flip3D hook window is `desk+0x340` (HWND).

## Object layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CFlip3DAccessible::vftable{for CBaseObject}` @ 0x7FF72FE4700. Slot 0 = scalar deleting destructor. |
| +0x08 | DWORD | m_cRef | CBaseObject refcount (initialised to 1 by `CBaseObject::CBaseObject`) |
| +0x10 | vtable* | | `CFlip3DAccessible::vftable{for IAccessible}` @ 0x7FF72FE4710. The IAccessible interface pointer is `obj + 0x10`. |

IUnknown and IAccessible methods receive the interface pointer (`obj + 0x10`) as `this`. Each one recovers the object as `this - 16` (`CBaseObject::AddRef(this-16)`, `GetChildrenCount(this-16)`, and so on). Treat `this - 16` as the real `CFlip3DAccessible*`.

## Vtable (IAccessible, secondary: 0x7FF72FE4710)
Order is the `IUnknown` (3) + `IDispatch` (4) + `IAccessible` (21, `oleacc.idl` order) layout, 28 slots (0xE0 bytes). Entries whose address repeats are aliases with identical bodies (COMDAT-folded).

| Idx | Offset | Address | Method | Notes |
|-----|--------|---------|--------|-------|
| 0 | +0x00 | 0x7FF72FD5EA8 | `QueryInterface(REFIID, void**)` | IUnknown |
| 1 | +0x08 | 0x7FF72FD6B10 | `AddRef()` | `CBaseObject::AddRef(this-16)` |
| 2 | +0x10 | 0x7FF72FD6B20 | `Release()` | `CBaseObject::Release(this-16)` |
| 3 | +0x18 | 0x7FF72FD6B30 | IDispatch `GetTypeInfoCount` | stub = `put_accName` body, E_NOTIMPL |
| 4 | +0x20 | 0x7FF72FD6B30 | IDispatch `GetTypeInfo` | stub, E_NOTIMPL |
| 5 | +0x28 | 0x7FF72FD6B30 | IDispatch `GetIDsOfNames` | stub, E_NOTIMPL |
| 6 | +0x30 | 0x7FF72FD6B30 | IDispatch `Invoke` | stub, E_NOTIMPL |
| 7 | +0x38 | 0x7FF72FD6364 | `get_accParent(IDispatch**)` | |
| 8 | +0x40 | 0x7FF72FD63A4 | `get_accChildCount(long*)` | |
| 9 | +0x48 | 0x7FF72FD633C | `get_accChild(VARIANT, IDispatch**)` | |
| 10 | +0x50 | 0x7FF72FD6404 | `get_accName(VARIANT, BSTR*)` | |
| 11 | +0x58 | 0x7FF72FD6B3C | `get_accValue(VARIANT, BSTR*)` | stub, DISP_E_MEMBERNOTFOUND |
| 12 | +0x60 | 0x7FF72FD662C | `get_accDescription(VARIANT, BSTR*)` | |
| 13 | +0x68 | 0x7FF72FD64FC | `get_accRole(VARIANT, VARIANT*)` | |
| 14 | +0x70 | 0x7FF72FD6578 | `get_accState(VARIANT, VARIANT*)` | |
| 15 | +0x78 | 0x7FF72FD662C | `get_accHelp(VARIANT, BSTR*)` | alias of get_accDescription |
| 16 | +0x80 | 0x7FF72FD6648 | `get_accHelpTopic(BSTR*, VARIANT, long*)` | |
| 17 | +0x88 | 0x7FF72FD662C | `get_accKeyboardShortcut(VARIANT, BSTR*)` | alias of get_accDescription |
| 18 | +0x90 | 0x7FF72FD666C | `get_accFocus(VARIANT*)` | |
| 19 | +0x98 | 0x7FF72FD6718 | `get_accSelection(VARIANT*)` | |
| 20 | +0xA0 | 0x7FF72FD66EC | `get_accDefaultAction(VARIANT, BSTR*)` | |
| 21 | +0xA8 | 0x7FF72FD6138 | `accSelect(long, VARIANT)` | |
| 22 | +0xB0 | 0x7FF72FD5F3C | `accLocation(long*, long*, long*, long*, VARIANT)` | |
| 23 | +0xB8 | 0x7FF72FD6030 | `accNavigate(long, VARIANT, VARIANT*)` | |
| 24 | +0xC0 | 0x7FF72FD61C0 | `accHitTest(long, long, VARIANT*)` | |
| 25 | +0xC8 | 0x7FF72FD62A0 | `accDoDefaultAction(VARIANT)` | |
| 26 | +0xD0 | 0x7FF72FD6B30 | `put_accName(VARIANT, BSTR)` | stub, E_NOTIMPL |
| 27 | +0xD8 | 0x7FF72FD6B30 | `put_accValue(VARIANT, BSTR)` | stub, E_NOTIMPL |

The vtables.txt dump lists `put_accName` for slots 26 and 27. The IAccessible order puts `put_accValue` at 27, but both point at the same stub, so the behaviour is the same.

Notes on slot identities: the IDispatch slots 3..6 point at `put_accName`'s body, and `get_accValue` is a separate stub (it returns `DISP_E_MEMBERNOTFOUND`), so there is no value. No `GetTypeInfo` implementation.

## Interface GUIDs (read from `.rdata`, verified with `tools/peek.py`)
- `IID_IAccessible` = `{618736E0-3C3D-11CF-810C-00AA00389B71}` (`.rdata` 0x7FF72FE4388)
- `IID_IUnknown` = `{00000000-0000-0000-C000-000000000046}` (`.rdata` 0x7FF72FE4398)
- `IID_IDispatch` at `.rdata` 0x7FF72FE43A8 (standard value `{00020400-0000-0000-C000-000000000046}`, not re-read)

## Methods

### `static HRESULT CFlip3DAccessible::Create(CFlip3DAccessible** out)` — 0x7FF72FD5E28
```
p = heap_alloc(24)                           // trace 0x1B on failure (E_OUTOFMEMORY)
CBaseObject::CBaseObject(p)                  // refcount = 1
p->vtbl[0]  = CFlip3DAccessible::vftable{for CBaseObject}
p->vtbl[+0x10] = CFlip3DAccessible::vftable{for IAccessible}
*out = p
```
Asm confirms `*out = object` (`mov [rdi], rcx`, the primary CBaseObject-side pointer), not the IAccessible interface. Callers obtain the interface as `obj + 0x10` (or through QueryInterface).

### `virtual HRESULT QueryInterface(REFIID riid, void** ppv)` — 0x7FF72FD5EA8 (IAccessible slot 0)
Accepts `IUnknown` and `IAccessible` only. Both return the same pointer, the IAccessible interface (`this`), after `AddRef` through slot +8.
```
if (riid == IID_IUnknown || riid == IID_IAccessible) {
    *ppv = this                  // this = obj + 0x10
    this->AddRef()              // vtbl slot +8
    return S_OK (0)
}
return E_NOINTERFACE (0x80004002)      // *ppv is NOT set on failure
```
GUID equality uses two QWORD compares. Note: `IDispatch` is not supported, and `*ppv` is left untouched on failure (COM convention would zero it).

### `virtual ULONG AddRef()` / `virtual ULONG Release()` — 0x7FF72FD6B10 / 0x7FF72FD6B20
`CBaseObject::AddRef(this - 16)` and `CBaseObject::Release(this - 16)`. Both return the new count.

### `virtual HRESULT get_accParent(IDispatch** pp)` — 0x7FF72FD6364
`pp == null` -> E_POINTER (0x80004003). Otherwise `*pp = NULL`, `hwnd = GetDesktopWindow()`, return `AccessibleObjectFromWindow(hwnd, OBJID_WINDOW (0), IID_IDispatch, pp)`. The parent is the accessible object of the desktop window.

### `virtual HRESULT get_accChildCount(long* pc)` — 0x7FF72FD63A4
`pc == null` -> E_POINTER. Else under `s_csDwmInstance`: `*pc = GetChildrenCount(this - 16)`; return S_OK.

### `virtual HRESULT get_accChild(VARIANT v, IDispatch** pp)` — 0x7FF72FD633C
`v.vt == VT_EMPTY` -> E_INVALIDARG (0x80070057). `pp == null` -> E_POINTER. Else `*pp = NULL` and return **S_FALSE (1)**. The children are plain VT_I4 ids, so no child objects exist.

### `virtual HRESULT get_accName(VARIANT v, BSTR* pName)` — 0x7FF72FD6404
```
hr = E_FAIL (0x80004005)
if (!pName) return E_POINTER
if (v.vt != VT_I4) return E_INVALIDARG
if (v.lVal == 0):  return GetString(3000, pName)           // the switcher's own name
if (v.lVal - 1 >= 0) {                                       // child, 1-based
    CS enter
    hr = MEMBERNOTFOUND
    if (flip3d = desk+0x2A8) {
        w = GetWindowByIndex(flip3d, lVal - 1)                  // asm
        if (w) { *pName = SysAllocString(w->CWindowData(+0x18)->title(+0x10)); hr = (*pName ? S_OK : E_OUTOFMEMORY) }  // trace 0x1B4 on OOM
        else { *pName = NULL; hr = E_INVALIDARG }
    }
    CS leave
}
return hr
```
For a negative `lVal` the function returns E_FAIL (the initial value), not E_INVALIDARG.

### `virtual HRESULT get_accValue(VARIANT, BSTR*)` — 0x7FF72FD6B3C (stub)
Always returns DISP_E_MEMBERNOTFOUND (0x80020003).

### `virtual HRESULT get_accDescription(VARIANT, BSTR*)` — 0x7FF72FD662C
`pDesc == null` -> E_POINTER. Else `*pDesc = NULL`; return **S_FALSE**. Also the body of `get_accHelp` (slot 15) and `get_accKeyboardShortcut` (slot 17).

### `virtual HRESULT get_accRole(VARIANT v, VARIANT* pRole)` — 0x7FF72FD64FC
`pRole == null` -> E_POINTER. `v.vt != VT_I4` -> E_INVALIDARG. Then `VariantInit(pRole)`, `pRole->vt = VT_I4`:
- `v.lVal == 0`: `pRole->lVal = 33` (`ROLE_SYSTEM_LIST`), S_OK.
- `v.lVal >= 1`: `pRole->lVal = 34` (`ROLE_SYSTEM_LISTITEM`), S_OK.
- `v.lVal < 0`: E_INVALIDARG (`vt` is set but `lVal` is not).

### `virtual HRESULT get_accState(VARIANT v, VARIANT* pState)` — 0x7FF72FD6578
`pState == null` -> E_POINTER. `v.vt != VT_I4` -> E_INVALIDARG. Then:
```
state = 1                                   // lVal == 0 (switcher) or a negative id
if (v.lVal >= 1) {
    state = STATE_SYSTEM_FOCUSABLE (0x100000)
    CS enter
    if (GetChildrenCount(this-16) > 0 && v.lVal == 1)  state = 0x100004   // FOCUSABLE | FOCUSED on the front window
    CS leave
}
VariantInit(pState); pState->vt = VT_I4; pState->lVal = state
return S_OK
```
Asm confirms the initial value 1 (`lea edi,[rbx+1]`), which is `STATE_SYSTEM_UNAVAILABLE` in oleacc.h. It is reported for the switcher as coded; whether that is intended is not decidable from the binary.

### `virtual HRESULT get_accHelpTopic(BSTR* file, VARIANT, long* topic)` — 0x7FF72FD6648
`file == null || topic == null` -> E_POINTER. Else `*file = NULL`, `*topic = 0`; return S_FALSE.

### `virtual HRESULT get_accFocus(VARIANT* pChild)` — 0x7FF72FD666C
`pChild == null` -> E_POINTER. Under CS: `if (GetChildrenCount(this-16) <= 0)` -> DISP_E_MEMBERNOTFOUND; else `VariantInit`, `vt = VT_I4`, `lVal = 1`, S_OK. The focus is always child 1 (the front window) when there are children.

### `virtual HRESULT get_accDefaultAction(VARIANT, BSTR* pAction)` — 0x7FF72FD66EC
`pAction == null` -> E_POINTER. Else `GetString(3001, pAction)`.

### `virtual HRESULT get_accSelection(VARIANT* pSel)` — 0x7FF72FD6718
`pSel == null` -> E_POINTER. Else `VariantInit(pSel)`, `pSel->vt = VT_EMPTY`, return S_OK. No selection is reported.

### `HRESULT CFlip3DAccessible::GetString(UINT id, BSTR* out)` — 0x7FF72FD6750
```
hMod = GetModuleHandleW(NULL)                 // the host process module (dwm.exe), not udwm.dll
if (!hMod) return E_FAIL (0x80004005)
hr = E_OUTOFMEMORY
if (LoadStringW(hMod, id, buf[260], 260)) {   // trace-free
    s = SysAllocString(buf)
    *out = s
    if (s) return S_OK
}
return hr
```
A failed `LoadStringW` also returns E_OUTOFMEMORY. The string ids are 3000 (switcher name, used by `get_accName(0)`) and 3001 (default action, used by `get_accDefaultAction`).

### `virtual HRESULT accSelect(long flags, VARIANT v)` — 0x7FF72FD6138
Requires `v.vt == VT_I4` and `(flags & 1)` (`SELFLAG_TAKEFOCUS`); otherwise E_INVALIDARG (0x80070057).
```
CS enter
hr = E_INVALIDARG (initial)
if (v.lVal != 0) {                            // a window, not the switcher
    hr = MEMBERNOTFOUND
    if (flip3d) {
        w = GetWindowByIndex(flip3d, lVal - 1)                  // asm: dec edx
        if (w) { CFlip3D::BeginRotateToWindow(flip3d, w); hr = S_OK }
    }
}
CS leave
return hr
```
The index is `lVal - 1` (asm: `dec edx` before the call). `accDoDefaultAction` uses the same index (asm: `lea edx,[rdi-1]`).

### `virtual HRESULT accLocation(long* x, long* y, long* w, long* h, VARIANT v)` — 0x7FF72FD5F3C
Requires all four pointers and `v.vt == VT_I4`; otherwise E_INVALIDARG.
- `v.lVal >= 1` (window index `i = lVal - 1 >= 0`): `return GetFlip3DWindowBoundingBox(i, x, y, w, h)`. A negative index falls through to E_INVALIDARG.
- `v.lVal == 0` (the switcher): `GetWindowRect(desk+0x340, &r)`; on success `*x = r.left; *y = r.top; *w = max(0, r.right-r.left); *h = max(0, r.bottom-r.top)`; S_OK. If GetWindowRect fails, the result stays E_INVALIDARG.

### `virtual HRESULT accNavigate(long dir, VARIANT start, VARIANT* out)` — 0x7FF72FD6030
`out == null` -> E_POINTER (0x80004003). `start.vt != VT_I4` -> E_INVALIDARG. Then CS enter and `n = GetChildrenCount(this-16)`.
```
if (start.lVal == 0) {                        // from the switcher
    if (dir == NAVDIR_FIRSTCHILD (7)) idx = 1
    elif (dir == NAVDIR_LASTCHILD (8)) idx = n
    else  hr = E_INVALIDARG (0x80070057)
} else {
    if (start.lVal <= 0 || start.lVal > n) hr = DISP_E_MEMBERNOTFOUND (0x80020003)      // n = GetChildrenCount
    else {
        // direction
        if dir == 2 (DOWN) or dir == 4 (RIGHT) or dir == 5 (NEXT): idx = (lVal < n) ? lVal+1 : 1       // next, wraps to 1 (asm)
        elif dir == 1 (UP), 3 (LEFT), 6 (PREVIOUS): idx = (lVal > 1) ? lVal-1 : n                          // previous, wraps to n (asm)
        else hr = E_INVALIDARG
    }
}
if (ok) SetWindowIndex(this-16, idx, out)     // out = VT_I4 idx
CS leave
```
Note: the direction mapping was checked in the disassembly and matches oleacc (NAVDIR_NEXT = 5, NAVDIR_PREVIOUS = 6); an earlier reading of the constants was wrong. `NAVDIR_FIRSTCHILD` and `NAVDIR_LASTCHILD` from the switcher do not check that `n > 0`.

### `virtual HRESULT accHitTest(long x, long y, VARIANT* out)` — 0x7FF72FD61C0
```
CS enter
hr = MEMBERNOTFOUND
if (flip3d = desk+0x2A8) {
    hr = S_OK
    pt = (x, y)
    if (hitWindow = CFlip3D::HitTest3DScene(flip3d, &pt)) {
        front = CFlip3D::GetFrontWindow(flip3d)
        idx = CFlip3D::DistanceBetween(flip3d, front, hitWindow, false) + 1   // HitTest3DScene returns the hit window pointer (asm)
    } elif (!PtInRect(flip3d + 0x218, pt)) {
        hr = S_FALSE (1)  (no output)
        goto leave
    } else idx = 0                              // inside the Flip3D area, not on a window: the switcher
    SetWindowIndex(this-16, idx, out)
}
CS leave
```
`PtInRect` uses the Flip3D RECT at `flip3d+0x218`.

### `virtual HRESULT accDoDefaultAction(VARIANT v)` — 0x7FF72FD62A0
`v.vt != VT_I4` or `v.lVal == 0` -> E_INVALIDARG. Else CS enter, `hr = MEMBERNOTFOUND`; if flip3d: `w = GetWindowByIndex(flip3d, lVal - 1)` (asm); if w: `hr = CFlip3D::SelectWindow(flip3d, w)` (trace 0x134 on failure). CS leave.

### `virtual HRESULT put_accName(VARIANT, BSTR)` — 0x7FF72FD6B30 (slots 3..6, 19..20 — stub) → E_NOTIMPL (0x80004001)
### `virtual HRESULT get_accValue(VARIANT, BSTR*)` — 0x7FF72FD6B3C (slot 11 — stub) → DISP_E_MEMBERNOTFOUND (0x80020003)

### `HRESULT CFlip3DAccessible::SetWindowIndex(LONG i, VARIANT* out)` — 0x7FF72FD67F0
`VariantInit(out)`, `out->lVal = i`, `out->vt = VT_I4`.

### `HRESULT CFlip3DAccessible::GetFlip3DWindowBoundingBox(int i, long* x, long* y, long* w, long* h)` — 0x7FF72FD6828
CS enter. `flip3d = desk+0x2A8`; if null -> MEMBERNOTFOUND. `win = GetWindowByIndex(flip3d, i)` (0-based); if null -> E_INVALIDARG.
```
// window rectangle in the 3D plane: origin (x0,y0) at depth z, size (dw, dh)
x0 = win->+0x30 (float); y0 = win->+0x34 (float); z = win->+0x38 (float)
dw = win->+0x3C (float); dh = win->+0x40 (float)
corners = [(x0, y0, z), (x0+dw, y0, z), (x0+dw, y0+dh, z), (x0, y0+dh, z)]     // 4 points, 3 floats each
viewport = { TopLeftX = (int)flip3d->+0x228, TopLeftY = (int)flip3d->+0x230,
             Width = (int)flip3d->+0x238, Height = (int)flip3d->+0x240,
             MinDepth = 0.0f, MaxDepth = 1.0f }          // MaxDepth = ms_opacityGlassSheet (1.0f)
D3DXVec3ProjectArray(corners, 12, corners, 12, &viewport, flip3d->+0x178 (projection), flip3d->+0x138 (view), NULL (world), 4 (count))   // asm
min/max over the projected x and y:
*x = minX; *y = minY; *w = maxX - minX; *h = maxY - minY
```
The initial min/max are `0x7FFFFFFF` and `0x80000000`. World is NULL and the count is 4 (asm: `and [rsp+38h], rbx` with rbx = 0; `lea ebp,[rbx+4]` stored at `[rsp+40h]`).

### `HRESULT CFlip3DAccessible::GetChildrenCount(void)` — 0x7FF72FD6A74
The caller holds `s_csDwmInstance`. `flip3d = desk+0x2A8`; if null, 0. Else `front = GetFrontWindow(flip3d)`, `back = GetBackWindow(flip3d)`; if both non-null, `count = CFlip3D::DistanceBetween(flip3d, front, back, 0) + 1`; otherwise 0. Asm confirms: `mov rdx, rax` after `GetFrontWindow`, so rdx = front and the call is `DistanceBetween(flip3d, front, back, false) + 1`.

## Constants, strings, registry values, messages
- HRESULTs used: `0x80070057` E_INVALIDARG, `0x8007000E` E_OUTOFMEMORY, `0x80004001` E_NOTIMPL, `0x80004002` E_NOINTERFACE, `0x80004003` E_POINTER, `0x80004005` E_FAIL, `0x80020003` DISP_E_MEMBERNOTFOUND, `1` S_FALSE.
- MSAA constants: ROLE_SYSTEM_LIST 33 (`0x21`), ROLE_SYSTEM_LISTITEM 34 (`0x22`), STATE_SYSTEM_UNAVAILABLE 1, STATE_SYSTEM_FOCUSABLE `0x100000`, STATE_SYSTEM_FOCUSED `0x4` (used as `0x100004`), OBJID_WINDOW 0, SELFLAG_TAKEFOCUS `1`, NAVDIR_UP 1, DOWN 2, LEFT 3, RIGHT 4, NEXT 5, PREVIOUS 6, FIRSTCHILD 7, LASTCHILD 8.
- String resource ids (in the host module): 3000 switcher name, 3001 default action.
- Flip3D fields used: `desk+0x2A8` CFlip3D*, `desk+0x340` HWND, `flip3d+0x138` view matrix, `+0x178` projection, `+0x218` RECT, `+0x228` / `+0x230` / `+0x238` / `+0x240` viewport doubles. Window fields: `+0x18` CWindowData* (title at +0x10), `+0x30`..`+0x40` geometry floats.
- Critical section: `CDesktopManager::s_csDwmInstance` (entered by every method that reads Flip3D state).
- Desktop manager flag `desk+0x16` = 1 is set when the accessible is created.

## Relationships
- Created by `CDesktopManager` (`CDesktopManager.c:2905`), stored at `desk+0x2B0`.
- Calls `CFlip3D` (`GetWindowByIndex(int)` (CFlip3D.md 0x7FF72FD55D0), `GetFrontWindow`, `GetBackWindow`, `DistanceBetween`, `HitTest3DScene`, `SelectWindow`, `BeginRotateToWindow`), `CWindowData` (title), `CBaseObject` (AddRef/Release), OLEACC `AccessibleObjectFromWindow`, OLEAUT32 `SysAllocString`, USER32 `GetWindowRect`, `GetDesktopWindow`, `GetModuleHandleW`, `LoadStringW`, `PtInRect`, `D3DXVec3ProjectArray`.

## Re-implementation notes
- Size: `static_assert(sizeof(CFlip3DAccessible) == 0x18)`. The IAccessible vtable must sit at +0x10, and the methods must subtract 16 from `this`. A simpler way to reproduce this is a multiple-inheritance class with `IAccessible` as the second base.
- `Create` returns the primary object pointer. Keep that, because `CDesktopManager` stores it at `+0x2B0` and recovers the IAccessible through QueryInterface.
- Every method that reads flip3d state takes `s_csDwmInstance`. Keep the lock order: the caller lock first, and never re-enter it from `GetFlip3DWindowBoundingBox` when the caller already holds it (it does not; `accLocation` calls it without the lock).
- Keep the stub slots (3..6 and 26..27) returning E_NOTIMPL rather than leaving them null.
- `get_accValue` returns DISP_E_MEMBERNOTFOUND, not E_NOTIMPL. Keep that value.
- QueryInterface does not zero `*ppv` on failure. Decide whether to match or correct this.

## Open questions
None open.

Resolved:
- ~~`get_accState` value for the switcher~~ resolved: the code returns `1`, which is `STATE_SYSTEM_UNAVAILABLE` in `oleacc.h`; the semantics are the standard MSAA ones.
- ~~Scalar deleting destructor~~ resolved (asm 0x7FF72FD6AC8): it resets both vptrs (`+0x00` = `vftable{for CBaseObject}`, `+0x10` = `vftable{for IAccessible}`), calls `CBaseObject::~CBaseObject`, and if `flags & 1` frees `this` with `WPF::g_pProcessHeap->Free` (`vt+0x20`). `dl` survives the base-dtor call (LTCG). So the layout is `{CBaseObject vptr, refcount (+0x08), IAccessible vptr (+0x10)}` = 0x18 bytes, and COM `Release` reaches it through `CBaseObject::Release`.
