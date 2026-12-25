# CResource

**Base:** `CBaseObject` · **Implements:** none · **Size:** 0x20 bytes (from `CResource::Create` / `WrapExistingResource`: `WPF::g_pProcessHeap->AllocClear(32)`)
**Source:** `../shared/dll/udwm/export/classes/CResource.c` (10 functions)

## Purpose
`CResource` is the udwm-side handle to one dwmcore (MIL) composition resource: a geometry, brush, bitmap source, double/float animation parameter, text, glyph run, etc. It holds the MIL channel the resource lives on and the 32-bit resource handle that dwmcore assigned. Every render instruction and visual that refers to a dwmcore resource holds a `CResource*` (usually as a `CBaseObject*` slot inside the owner), and the owner's refcount on the `CResource` decides when `MilResource_ReleaseOnChannel` is sent. Creation goes through `CResource::Create(type, channel, &out)`; objects that adopt a handle created elsewhere go through `WrapExistingResource`.

The class is a thin command-stream helper: it stamps its handle into the second DWORD of a MIL command header and forwards the command to the channel. The command bytes themselves are built by the caller (see `ResourceHelper.md` for the common ones).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | vptr | `CResource::vftable` @ `0x7FF72FE3190` |
| +0x08 | `DWORD` | m_cRef | refcount (from `CBaseObject`) |
| +0x10 | `struct MIL_CHANNEL__*` | m_pChannel | channel the resource was created on; passed to every `MilChannel_*` / `MilResource_*` call |
| +0x18 | `DWORD` | m_hResource | dwmcore resource handle (`UINT`). Written by `MilResource_CreateOrAddRefOnChannel` (out-param) or by `WrapExistingResource`. Also written into `cmd[1]` of every command sent through this object. |
| +0x1C | 4 bytes | (padding) | |

Object size 0x20 matches the `AllocClear(32)` in both factories.

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF72FA2D3C` | `virtual CResource::\`scalar deleting destructor'(uint)` |

The vtable has this one slot; the next qword (0x7FF72FE3198) is the pooled double 0.5 (see open questions).

Scalar deleting destructor: calls `~CResource`, then if `flags & 1` frees the block with `WPF::g_pProcessHeap->Free` (vtable +0x20).

## Methods

### `static HRESULT CResource::Create(MIL_RESOURCE_TYPE type, MIL_CHANNEL__* const channel, CResource** out)` — 0x7FF72FA2F1C
```c
CResource *p = (CResource*)g_pProcessHeap->AllocClear(32);      // vtable +0x10
CBaseObject *o = p ? CResource::CResource(p) : NULL;           // ctor, refcount = 1
if (!o) { MilInstrumentationCheckHR(5,0,0,E_OUTOFMEMORY,0x25); return E_OUTOFMEMORY; }
HRESULT hr = CResource::Initialize(o, type, channel);          // see below
if (hr < 0) { MilInstrumentationCheckHR(5,0,0,hr,0x27); }
else        { *out = o; o = NULL; }                            // transfer the +1 reference
if (o) CBaseObject::Release(o);                                // failure path: refcount 1 -> 0 -> delete
return hr;
```
Ownership: on success `*out` owns the initial reference (count 1). On failure nothing is written and the object is destroyed.

### `protected: HRESULT CResource::Initialize(MIL_RESOURCE_TYPE type, MIL_CHANNEL__* const channel)` — 0x7FF72FA2FB0
```c
this->m_pChannel = channel;                                    // +0x10 stored BEFORE the call
hr = MilResource_CreateOrAddRefOnChannel(channel, type, &this->m_hResource);   // out-param into +0x18
if (hr < 0)  { MilInstrumentationCheckHR(5,0,0,hr,0x44); return hr; }
if (this->m_hResource == 0) { MilInstrumentationCheckHR(5,0,0,E_OUTOFMEMORY,0x45); return E_OUTOFMEMORY; }
return S_OK;
```
Note: `CResource::Create`'s failure path then calls `Release`, whose destructor sends `MilResource_ReleaseOnChannel(channel, 0, NULL)` because the handle is still 0 (see Re-implementation notes).

### `static HRESULT CResource::WrapExistingResource(MIL_CHANNEL__* const channel, UINT handle, CResource** out)` — 0x7FF72FAFA4C
```c
CResource *p = AllocClear(32); if (p) p = CResource::CResource(p) else fail;
p->m_pChannel = channel;                                       // +0x10
p->m_hResource = handle;                                       // +0x18 (the original value)
UINT tmp = handle;
hr = MilResource_CreateOrAddRefOnChannel(channel, 0 /*type*/, &tmp);   // with *handle != 0 the call only adds a reference; the type is ignored (see open questions)
if (hr < 0) { MilInstrumentationCheckHR(5,0,0,hr,0x6C); Release(p); return hr; }
*out = p;                                                      // +1 reference
on alloc failure: MilInstrumentationCheckHR(5,0,0,E_OUTOFMEMORY,0x62)
```
Callers: `CClientArea.c:22`, `CWindowList.c:2116`, `CWindowList.c:2342` (adopt handles coming from another object). Note that `tmp` is discarded; the stored handle is the value passed in, not whatever dwmcore wrote back.

### `CResource::CResource(void)` — 0x7FF72FA2CCC (protected ctor)
```c
CBaseObject::CBaseObject(this);     // refcount = 1, vptr = CBaseObject vtable
this->vptr = CResource::vftable;    // 0x7FF72FE3190
```
Does not initialise `+0x10` / `+0x18`; `AllocClear` zeroes them.

### `virtual CResource::~CResource(void)` — 0x7FF72FA2D80
```c
UINT h = this->m_hResource;
this->vptr = CResource::vftable;
MilResource_ReleaseOnChannel(this->m_pChannel, h, NULL);       // third arg always 0 at every call site
CBaseObject::~CBaseObject(this);
```
Always releases the handle on the channel, even when it is 0 (failed Initialize).

### `HRESULT CResource::Send(void* cmd, UINT cbCmd)` — 0x7FF72FA2BD0
```c
((DWORD*)cmd)[1] = this->m_hResource;                          // cmd->handle
hr = MilResource_SendCommand(cmd, cbCmd, this->m_pChannel);
if (hr < 0) MilInstrumentationCheckHR(5,0,0,hr,0x88);
return hr;
```
Single-shot command: the whole command (header + payload) is in `cmd`. Header convention: DWORD[0] = opcode, DWORD[1] = resource handle (written here).

### `HRESULT CResource::SendWithData(void* cmd, UINT cbCmd, void* data, UINT cbData)` — 0x7FF72FA2E04
```c
((DWORD*)cmd)[1] = this->m_hResource;
hr = MilChannel_BeginCommand(this->m_pChannel, cmd, cbCmd, cbData);   // header size, payload size
if (hr < 0) { MilInstrumentationCheckHR(5,0,0,hr,0xDD); }
else { MilChannel_AppendCommandData(this->m_pChannel, data, cbData);  // result not checked
       MilChannel_EndCommand(this->m_pChannel); }                     // result not checked
return hr;
```

### `HRESULT CResource::BeginCommand(void* cmd, UINT cbHeader, UINT cbPayload)` — 0x7FF72FA79A0
```c
((DWORD*)cmd)[1] = this->m_hResource;
hr = MilChannel_BeginCommand(this->m_pChannel, cmd, cbHeader, cbPayload);
if (hr < 0) MilInstrumentationCheckHR(5,0,0,hr,0xA3);
return hr;
```

### `HRESULT CResource::AppendCommandData(void* data, UINT cb)` — 0x7FF72FA79D0
`return MilChannel_AppendCommandData(this->m_pChannel, data, cb);` (no instrumentation, no handle stamping)

### `HRESULT CResource::EndCommand(void)` — 0x7FF72FA79E0
`return MilChannel_EndCommand(this->m_pChannel);`

## Constants, strings, registry values, messages
- HRESULTs: `E_OUTOFMEMORY` (0x8007000E) on allocation failure or when dwmcore returns handle 0.
- Instrumentation line numbers (second-to-last arg of `MilInstrumentationCheckHR`, source line of the original `CResource.cpp`): Create 0x25 (37, alloc), 0x27 (39, initialize); Initialize 0x44 (68, create-or-addref failed), 0x45 (69, handle 0); Send 0x88 (136); SendWithData 0xDD (221); BeginCommand 0xA3 (163); WrapExistingResource 0x62 (98, alloc), 0x6C (108, addref failed).
- `MilInstrumentationCheckHR` is always called with flags 5 (fail-with-stack-capture) and no ignore list.

## Relationships
- **Creates/wraps:** `CResource::Create` is called from ~60 sites: `CVisual` (0x12, 0x15, 0x22, 0x2A), `CText` (20, 42, 48), `CMagnifier` (0x22, 0x23, 0x2A, 0x35), `CGlassColorizationResources` (28, 29), `CLivePreview` (0x1C, 0x25), `CBitmapSource` (0x1C, 0x1F, 0x34, 0x36), `CSecondaryWindowRepresentation` (5, 8, 0x0A, 0x10, 0x1C, 0x1F, 0x20, 0x25), `CFlip3D` (1, 3, 5), `CTopLevelWindow3D` (1, 3), `CRectangleInstruction` (0x30, 0x32), `CMesh2DVisual`/`CTopLevelMesh2DVisual` (0x0D), `CMeshImage` (12), `CThumbnailVisual` (0x2C), `CWindowData` (0x34), `CDesktopManager` (0x19). Resource type IDs are dwmcore `MIL_RESOURCE_TYPE` values.
- **Used by:** `ResourceHelper` (geometry and double creation), the `C*Instruction` classes (store `CResource*` slots, e.g. `CDrawNineGridInstruction`), visuals that own brushes/geometry.
- **Channel:** `m_pChannel` is either `CDesktopManager::s_pDesktopManagerInstance->m_pChannel` (`*(QWORD*)(desktop+0x20)`) or the channel of the owning visual (`*(QWORD*)(owner->m_pChannel)`). A resource must only be used on the channel it was created on.

## Re-implementation notes
- Keep the exact layout: `vptr @0x00`, refcount @0x08, `MIL_CHANNEL__* @0x10`, `UINT handle @0x18`, size 0x20. `static_assert(sizeof(CResource) == 0x20)` and `offsetof(CResource, m_hResource) == 0x18`.
- Every command built for dwmcore must have the handle at DWORD[1]. `Send`, `BeginCommand` and `SendWithData` write it, so callers should not depend on it being pre-filled.
- `Create` sets the channel before calling `MilResource_CreateOrAddRefOnChannel`; the handle is written directly into the object (out-param points at `+0x18`).
- Failure in `Create` leads to `Release` → `~CResource` → `MilResource_ReleaseOnChannel(channel, 0, NULL)`. Decide whether the rewrite should skip the release when the handle is 0 (behaviour change) or keep it (matches the original).
- `WrapExistingResource` does `AddRef` semantics via `MilResource_CreateOrAddRefOnChannel(channel, 0, &handle)`; the call with type 0 is the only place that passes a zero type.
- Only `Send`/`SendWithData`/`BeginCommand` stamp the handle. `AppendCommandData` and `EndCommand` are pass-throughs on the channel.

## Open questions
None open.

Resolved:
- ~~Second vtable slot~~ resolved with `tools/peek.py`: the vtable has **one** slot (scalar deleting destructor, 0x7FF72FA2D3C). The next qword (0x7FF72FE3198 = `0.5` as a double) is a pooled constant the linker placed after it, and `CImage::vftable` follows at 0x7FF72FE31A0.
- ~~Type 0 in `WrapExistingResource`~~ resolved (dwmcore `CMilMasterHandleTable::CreateOrAddRefOnChannel`, 0x7FF4E0DB180): the handle argument is **in/out**. If `*handle != 0` the call just adds a reference to that handle and **ignores the type**; if `*handle == 0` it allocates a new handle and sends `{10, handle, type}` (`Channel_CreateResource`). `CResource` relies on its zeroed handle for the create case.
- ~~Third argument of `MilResource_ReleaseOnChannel`~~ resolved: optional `int* pDeleted`, set to 1 when this release dropped the last reference and `{11, handle, type}` (`Channel_DeleteResource`) was sent, else 0. udwm passes NULL.
- ~~Handle 0~~ resolved: `MilResource_ReleaseOnChannel` returns `E_INVALIDARG` for handle 0 (and logs a stack capture), and udwm ignores the result. `/src` should skip the call when the handle is 0.
