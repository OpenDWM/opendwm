# CMILFactory
**Base:** `IMILCoreFactory` (primary subobject at +0x00) and `CMILCOMBase` (secondary subobject at +0x08) · **Implements:** `IMILCoreFactory` (4 slots: QueryInterface, AddRef, Release, QueryCurrentGraphicsAccelerationCaps), `IUnknown` via the `CMILCOMBase` subobject · **Size:** 0x50 (80 bytes, from `CMILFactory::Create`: `g_pProcessHeap->Alloc(80)` at `0x7FF4E1001F0`)
**Source:** export/classes/CMILFactory.c (9 functions)

## Purpose
The one MIL factory object of the process. It is created once by `MILCreateFactory` (exported, `0x7FF4E140840`, see Methods) and by `CComposition` (`CComposition.c:4693`), and it hands out MIL objects (render targets, bitmaps, brushes) and the graphics-acceleration caps. It owns:
- a `CCriticalSection` (`+0x18`, its "initialized" flag at `+0x40`),
- the Windows Imaging Component (WIC) factory `IWICImagingFactory` (`+0x48`, created with `WICCreateImagingFactory_Proxy_0(0x236, &m_pWicFactory)`),
- a reference on the `CD3DDeviceManager` singleton (taken in the constructor, dropped in the destructor).

It is COM-visible: `IMILCoreFactory` is the primary interface (vtable at `+0`), and `CMILCOMBase` is the secondary subobject at `+8` whose vtable (`CMILFactory::vftable {for CMILCOMBase}` @ `0x7FF4E17FA90`) uses adjustor thunks (-8) to reach the same code. The refcount lives in the `CMILCOMBase` subobject (`+0x10`). Lifetime: the first `AddRef` happens in `Create`; released by the caller's `Release` through `CMILGroupNotificationTransport::Release` (folded name, really `InternalRelease(this+8)`), and the object deletes itself at zero.

Threads: created on the thread that calls `MILCreateFactory`; the critical section is held by the factory's own methods (none of the methods in this file take it, so its use is in the derived/other code - open question 2).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr (IMILCoreFactory) | `CMILFactory::vftable {for IMILCoreFactory}` @ `0x7FF4E176458` |
| +0x08 | `void*` | vptr (CMILCOMBase subobject) | `CMILFactory::vftable {for CMILCOMBase}` @ `0x7FF4E17FA90`; the subobject starts at `this+8` |
| +0x10 | `int` | m_cRef (in the subobject) | COM refcount of the factory (`CMILCOMBase::m_cRef`, subobject +0x08) |
| +0x18 | `CRITICAL_SECTION` (40 bytes) | m_cs | initialized by `CCriticalSection::Init` (`0x7FF4E0FA5A0`); used through `CMILFactory::Init` |
| +0x40 | `BYTE` | m_csInitialized | set to 1 by `CCriticalSection::Init` on success (it is `CCriticalSection`'s flag byte, `lpCriticalSection[1].DebugInfo` low byte); cleared to 0 in the ctor; the dtor calls `DeleteCriticalSection` only if it is set |
| +0x48 | `IWICImagingFactory*` | m_pWicFactory | created in `Init` by `WICCreateImagingFactory_Proxy_0(0x236, this+0x48)`; `Release`d in the dtor (vtable +0x10) |

Constructor: `CMILCOMBase::CMILCOMBase(this+8)`; `vptr(+0) = IMILCoreFactory vtable`; `vptr(+8) = CMILCOMBase vtable`; `+0x40 = 0`; `CD3DDeviceManager::Get()` (result discarded: it takes the singleton reference); `+0x48 = 0`. (The Hex-Rays output loses the `v2` store; the asm shows `lea rax,[CMILCOMBase vtable]; mov [rcx], rax` with `rcx = this+8`.)

## Vtable
`CMILFactory::vftable {for IMILCoreFactory}` @ `0x7FF4E176458` (4 slots shown in `vtables.txt`):

| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF4E140930` | `QueryInterface(REFIID, void**)` = `CMILCOMBase::InternalQueryInterface(this+8, riid, ppv)` |
| 1 | +0x08 | `0x7FF4E0B1274` | `AddRef()` = `CMILCOMBase::InternalAddRef(this+8)` |
| 2 | +0x10 | `0x7FF4E0B1284` | `Release()` = `CMILCOMBase::InternalRelease(this+8)` (folded name `CMILGroupNotificationTransport::Release`) |
| 3 | +0x18 | `0x7FF4E0F7BA8` | `QueryCurrentGraphicsAccelerationCaps(bool, ULONG*, MilGraphicsAccelerationCaps*)` |

`CMILFactory::vftable {for CMILCOMBase}` @ `0x7FF4E17FA90` (adjustor{8} thunks into the primary):

| Slot | Address | Method |
|------|---------|--------|
| 0 | `0x7FF4E140920` | thunk to `CMILFactory::QueryInterface` (`this - 8`) |
| 1 | `0x7FF4E140910` | thunk to `CMILFactory::AddRef` (`this - 8`) |
| 2 | `0x7FF4E141170` | thunk to `Release` (folded name `CMilSurfaceManager::Release`, same body) |
| 3 | `0x7FF4E1196D0` | `vector deleting destructor` adjustor thunk, `~CMILFactory` (`this - 8`) |
| 4 | `0x7FF4E1408C8` | `CMILFactory::HrFindInterface(REFIID, void**)` (no adjustment: receives the subobject pointer) |

Note: the slot-2 thunk name in `vtables.txt` (`CMilSurfaceManager::Release`) is COMDAT folding; the body is the same `InternalRelease` route.

## Methods
### 0x7FF4E0B1274 `CMILFactory::AddRef` (IMILCoreFactory slot 1)
`return CMILCOMBase::InternalAddRef(this + 8)`.

### 0x7FF4E140930 `CMILFactory::QueryInterface` (IMILCoreFactory slot 0)
`return CMILCOMBase::InternalQueryInterface(this + 8, riid, ppv)`. So `QueryInterface(IID_IUnknown)` returns the subobject at `+8`; `IMILCoreFactory` itself is not answered by `HrFindInterface` (see below).

### 0x7FF4E1408C8 `CMILFactory::HrFindInterface(REFIID riid, void **ppv)` (CMILCOMBase slot 4)
```
if (ppv == NULL) return E_INVALIDARG;                       // 0x80070057
if (riid == GUID_1d52198e_a19c_467a_8f96_c145ea15ec1d)      // 16-byte compare, see Constants
    { *ppv = (char*)this - 8; return S_OK; }                // hand back the IMILCoreFactory primary
return E_NOINTERFACE;                                       // 0x80004002
```
`this` here is the CMILCOMBase subobject (called through the subobject vtable), so `this - 8` is the primary. The AddRef on the returned pointer is done by `InternalQueryInterface`.

### 0x7FF4E0F7BA8 `CMILFactory::QueryCurrentGraphicsAccelerationCaps(bool a2, ULONG *a3, MilGraphicsAccelerationCaps *a4)` (IMILCoreFactory slot 3)
```
set = NULL
hr = CDisplayManager::GetCurrentDisplaySet(&g_DisplayManager, &set)
if (hr < 0) {
    DoStackCapture(hr, 0xD3);                                   // line 211
    *a3 = 0;
    memcpy(a4, &CDisplaySet::sc_NoAccelerationCaps, 0x24);      // 36-byte default caps
} else {
    CDisplaySet::GetGraphicsAccelerationCaps(set, a2, a3, a4);
}
if (set) CDisplaySet::Release(set);
```
`a2` is passed through (a flag from the caller); `a3` receives a DWORD (count/flags), `a4` the 0x24-byte caps struct.

### 0x7FF4E0FBB4C `CMILFactory::CreateDesktopRenderTarget(REFIID, HWND, MilWindowLayerType::Enum, TMILFlagsEnum<MilRTInitialization::FlagsEnum>, IMILRenderTargetHWND**)` (non-virtual)
```
if (out == NULL) { DoStackCapture(E_INVALIDARG, 0x104); DoStackCapture(E_INVALIDARG, 0x117); return E_INVALIDARG; }
hr = CDisplayManager::GetCurrentDisplaySet(&g_DisplayManager, &set);
if (hr < 0) line = 263 (0x107)
else {
    hr = HrValidateInitializeCall(hwnd, layer, flags);
    if (hr < 0) line = 267 (0x10B)
    else {
        hr = CDesktopRenderTarget::Create(riid, hwnd, set, layer, flags, out);
        if (hr >= 0) goto done
        line = 274 (0x112)
    }
}
DoStackCapture(hr, line);
done:
if (set) CDisplaySet::Release(set);
if (hr < 0) DoStackCapture(hr, 0x117);      // line 279
return hr
```
(Argument order as used by the body: `a2` = riid (RDX), `a3` = HWND (R8), `a4` = layer (R9, typed `unsigned` by Hex-Rays), `a5` = flags (5th argument, on the stack; typed `int`), `a6` = out (6th argument). The body passes `(hwnd, layer, flags)` to `HrValidateInitializeCall` and `(riid, hwnd, set, layer, flags, out)` to `CDesktopRenderTarget::Create`. The `DoStackCapture` line numbers are the source lines of the MIL error checks.)

### 0x7FF4E0FFD28 `CMILFactory::CMILFactory(void)` (ctor, protected)
See Field layout. Order: `CMILCOMBase(this+8)`, vptrs, `+0x40 = 0`, `CD3DDeviceManager::Get()`, `+0x48 = 0`.

### 0x7FF4E1001F0 `HRESULT CMILFactory::Create(CMILFactory **out)` (static)
```
p = g_pProcessHeap->vt[+8](g_pProcessHeap, 80)                  // Alloc(80)
f = p ? new(p) CMILFactory() : NULL
if (f == NULL) { hr = E_OUTOFMEMORY (0x8007000E); DoStackCapture(hr, 0x54); return hr; }
f->vt[1]()                                                       // AddRef: count 1 for the caller
hr = CMILFactory::Init(f)
if (hr < 0) { DoStackCapture(hr, 0x57); f->vt[2]() /* Release, deletes */ }
else *out = f
return hr
```
Note the `Init` failure path releases the object (refcount 1 -> 0 -> deleted), so `*out` is untouched.

### 0x7FF4E100274 `HRESULT CMILFactory::Init(void)` (protected)
```
hr = CCriticalSection::Init(this + 0x18)        // sets this[0x40] = 1 on success
if (hr < 0) { DoStackCapture(hr, 0x90); return hr; }        // line 144
hr = WICCreateImagingFactory_Proxy_0(0x236, &this->m_pWicFactory);   // +0x48
if (hr < 0) { DoStackCapture(hr, 0x92); return hr; }        // line 146
return S_OK
```
`0x236` is the WIC SDK version constant (`WINCODEC_SDK_VERSION` for Windows 7). `WICCreateImagingFactory_Proxy_0` is the WIC proxy (WindowsCodecs).

### 0x7FF4E11971C `CMILFactory::~CMILFactory(void)` (vtable slot 3 thunk leads here)
```
vptr(+0)  = IMILCoreFactory vtable
vptr(+8)  = CMILCOMBase vtable
CD3DDeviceManager::Release()                                // balances the ctor's Get
if (m_pWicFactory) { m_pWicFactory->Release(); m_pWicFactory = NULL; }   // vt[2]
if (m_csInitialized) { DeleteCriticalSection(&m_cs); m_csInitialized = 0; }
CMILCOMBase::~CMILCOMBase(this + 8)
```

## Constants
- `GUID_1d52198e_a19c_467a_8f96_c145ea15ec1d` @ `0x7FF4E182140` = `{1d52198e-a19c-467a-8f96-c145ea15ec1d}` (read from the binary). It is the only IID that `CMILFactory::HrFindInterface` answers; it returns the `IMILCoreFactory` primary. The PDB name carries no interface name, so the interface is (guess) `IMILCoreFactory`.
- `MILCreateFactory` (`0x7FF4E140840`, exported) takes `(CMILFactory **out, int version)`:
  - `out == NULL` -> `E_INVALIDARG` (`0x80070057`), `DoStackCapture(hr, 44)`.
  - `version != 0x1042EA27` (`272820775`) -> `0x88982F0B` (`-2003292405`), `DoStackCapture(hr, 52)`. `0x88982F0B` is `WINCODEC_ERR_UNSUPPORTEDVERSION` (winerror.h).
  - otherwise `hr = CMILFactory::Create(&f)`; on success `*out = f` (the caller owns the one reference from `Create`); on failure `DoStackCapture(hr, 55)` (0x37) and `*out` is left alone. The function returns `hr` in all cases.
  - Full flow: `if (!out) {E_INVALIDARG; DoStackCapture(hr, 44)} else if (version != 0x1042EA27) {0x88982F0B; DoStackCapture(hr, 52)} else {Create; ...}`. The `hr = 0x88982F0B` path does not call `Create`.
- `E_OUTOFMEMORY` `0x8007000E`, `E_INVALIDARG` `0x80070057`, `E_NOINTERFACE` `0x80004002`.
- `WICCreateImagingFactory_Proxy_0` argument `0x236`.
- `CDisplaySet::sc_NoAccelerationCaps`: 0x24 bytes copied as the default caps when no display set is available.
- `DoStackCapture` line numbers used here: 0x54 (84), 0x57 (87), 0x90 (144), 0x92 (146), 0xD3 (211), 0x104 (260), 0x107 (263), 0x10B (267), 0x112 (274), 0x117 (279).

## Relationships
- Uses: `CD3DDeviceManager` (`Get`/`Release`), `CCriticalSection`, `CDisplayManager` (`g_DisplayManager`, `GetCurrentDisplaySet`), `CDisplaySet` (`GetGraphicsAccelerationCaps`, `sc_NoAccelerationCaps`), `CDesktopRenderTarget::Create`, `HrValidateInitializeCall`, `WICCreateImagingFactory_Proxy_0`, `DoStackCapture`, `WPF::g_pProcessHeap`.
- Used by: `MILCreateFactory` (export) and `CComposition` (`CComposition.c:4693`, which creates the factory for the composition it owns).
- `CMILObject` objects keep a non-owning pointer to their factory (`CMILObject.md`).

## Open questions
1. `CMILFactory::Init` stores the WIC factory at `+0x48` but nothing in this file reads `+0x48` except the destructor; the WIC users (`CCompressedSourceBitmap.c:99`, `CHwBitmapColorSource.c:1129`) call `WICCreateImagingFactory_Proxy_0` themselves. Check whether `+0x48` is ever read elsewhere (search `+0x48`/`[rbx+48h]` in the other classes' asm, using the factory pointer).
2. The factory's `m_cs` (`+0x18`) is initialized and deleted here but never entered in this file. Find the users (a `CMILFactory`-owned lock would be the `this+0x18` address passed to `EnterCriticalSection`), and record them in the notes.
3. `CMILFactory::CreateDesktopRenderTarget` is not in the 4-slot IMILCoreFactory vtable; find its caller (`MilUtility`/`MILCreateDesktopRenderTarget` path, probably via the `IMILCoreFactory` secondary, or a direct call from the exports) and record the interface it belongs to.
4. The `0x88982F0B` error returned by `MILCreateFactory` on a version mismatch: name not verified (look up in `udwm/docs` or the WinSDK `wgxerr` list); the client constant `0x1042EA27` is not used anywhere in `../udwm`.
5. The thunk at `0x7FF4E141170` is named `CMilSurfaceManager::Release` in `vtables.txt` (folding). Its body is the same release route; the address is authoritative.

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

`CreateDesktopRenderTarget` and `QueryCurrentGraphicsAccelerationCaps` are implemented, with `HrValidateInitializeCall`.
