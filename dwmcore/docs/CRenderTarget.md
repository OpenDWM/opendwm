# CRenderTarget

**Base:** `CMilSlaveResource` (server-side resource base; see its doc) · **Implements:** the slave-side resource interface (QueryInterface/AddRef/Release from `CMILCOMBase`/`CMilSlaveResource`) and the MIL command-handler slots of `CMilSlaveResource` · **Size:** not recovered (at least 0x38 bytes: fields up to +0x30 are written by the constructor; the allocating subclasses define the real size, see `CSlaveHWndRenderTarget`, `CSlaveOffScreenRenderTarget`, `CWindowRenderTarget`)
**Source:** export/classes/CRenderTarget.c (8 functions)

## Purpose
Abstract server-side ("slave") render target: a `CMilSlaveResource` that the composition engine creates in response to target commands (`MILCMD_TARGET_*`, see `docs/dwmcore.md`). It owns:
- the owning `CComposition` (not reference counted here),
- the root visual that the target draws (set by `SETROOT`, registered as a notifier so changes invalidate the target),
- a lazily created `CDrawingContext` used for the render pass.

Concrete subclasses add the actual surface: `CSlaveHWndRenderTarget` (window target, presents to an HWND), `CWindowRenderTarget` (per-window target with flip-chain/section handling), `CSlaveOffScreenRenderTarget` (magnifier off-screen target). The type `IsOfType(0x17)` identifies `CRenderTarget` itself (`MIL_RESOURCE_TYPE` 0x17 = `TYPE_RENDERTARGET`, udwm `milcore.h`).

Threading: used on the composition (render) thread only. Resource lifetime is driven by the MIL resource handle table (`CMilSlaveHandleTable`), not by the object's own COM refcount alone.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CRenderTarget::vftable` (primary) |
| +0x08..+0x1F | `CMilSlaveResource` members | | Not decoded here. The constructor zeroes +0x10 (QWORD) and +0x18 (DWORD) on behalf of the base (`(guess)`: the base's notifier list / handle fields). |
| +0x20 | `CComposition *` | m_pComposition | Set from the constructor argument. Used by `Initialize` to create the drawing context. |
| +0x28 | `CMilSlaveResource *` | m_pRootVisual | Root visual bound by `ProcessSetRoot`; registered with `RegisterNotifier` (0 when unset). |
| +0x30 | `CDrawingContext *` | m_pDrawingContext | Created on first use by `GetDrawingContext`; released by `ReleaseDrawingContext`. |

Constructor (`0x7FF4E102790`) writes: vptr, +0x10 = 0, +0x18 = 0 (DWORD), +0x20 = composition, +0x28 = 0, +0x30 = 0.

## Vtable
Primary `CRenderTarget::vftable` at `0x7FF4E176AA0` (slot offsets from `vtables.txt`). Entries marked *stub* are folded COMDAT bodies whose name is borrowed from another class; their behaviour is what matters:

| Slot | Address | Method | Notes |
|---|---|---|---|
| +00 | 0x7FF4E0B5748 | `CBitmapColorKey::QueryInterface` (folded) | `CMILCOMBase::InternalQueryInterface` |
| +08 | 0x7FF4E0B10A8 | `CMilSlaveResource::AddRef` | |
| +10 | 0x7FF4E0B2C70 | `CSlaveHWndRenderTarget::Release` (folded) | generic `CMilSlaveResource` release |
| +18 | 0x7FF4E148EAC | `CRenderTarget::~CRenderTarget` (scalar deleting) | |
| +20 | 0x7FF4E155628 | `CFlipChain::ProcessSection` (stub) | returns `0x80004001` (E_NOTIMPL) |
| +28 | 0x7FF4E0B44A8 | `CFillTessellator::SendGeometryModifiers` (stub) | returns 0 (no-op) |
| +30 | 0x7FF4E146760 | `CRenderTarget::IsOfType(MIL_RESOURCE_TYPE)` | `type == 0x17` |
| +38 | 0x7FF4E0B44CC | `UpdatePresentProperties` (stub) | no-op |
| +40 | 0x7FF4E0B44B4 | `CMilSlaveResource::OnChanged` (stub) | returns 1 |
| +48 | 0x7FF4E155628 | `CFlipChain::ProcessSection` (stub) | E_NOTIMPL |
| +50 | 0x7FF4E0B44A8 | no-op stub | |
| +58 | 0x7FF4E0B44A8 | no-op stub | |
| +60 | 0x7FF4E0FE75C | `CRenderTarget::ProcessSetRoot` | `MILCMD_TARGET_SETROOT` handler |
| +68 | 0x7FF4E146754 | `CRenderTarget::ProcessSetFlags` | returns `0x8000FFFF` (E_UNEXPECTED) |
| +70..+90 | 0x7FF4E146754 | `CRenderTarget::ProcessSetFlags` (x5) | the base answers every unsupported command slot with E_UNEXPECTED |
| +90 | 0x7FF4E174594 | `_purecall_0` | (last slot of the table on this class) |

Subclass vtables override the command slots (for example `CSlaveHWndRenderTarget` at +0x60 `ProcessSetRoot`, +0x68 `ProcessSetClearColor`, +0x70 `ProcessInvalidate`, +0x80 `ProcessUpdateWindowSettings`; see those docs). The slot positions are the dispatch table used by `CMilSlaveResource`'s command processing: a command is delivered by calling the slot for its handler.

## Methods

### 0x7FF4E102790 `CRenderTarget::CRenderTarget(CComposition *)`
Constructor (see Field layout). Derived constructors call it first.

### 0x7FF4E119400 `CRenderTarget::~CRenderTarget(void)`
Sets vptr to `CRenderTarget::vftable`, unregisters the root notifier (`CMilSlaveResource::UnRegisterNotifierInternal(this, m_pRootVisual)`), clears +0x28, calls `ReleaseDrawingContext`, then `CMilSlaveResource::~CMilSlaveResource`.

### 0x7FF4E1054E0 `CRenderTarget::Initialize(CComposition *)` (protected)
`CDrawingContext::Create(composition, &m_pDrawingContext)`. On failure: `DoStackCapture(hr, 0x3A)` and `ReleaseDrawingContext()`; returns the HRESULT.

### 0x7FF4E1F8C `CRenderTarget::GetDrawingContext(CDrawingContext **out, bool)` (protected)
If `m_pDrawingContext` is set, returns it. Otherwise calls `Initialize(m_pComposition)`; on success returns the new context, on failure `DoStackCapture(hr, 0x5F)` and returns the HRESULT with `*out` untouched. The `bool` argument is ignored in the binary.

### 0x7FF4E0FE06C `CRenderTarget::ReleaseDrawingContext(void)` (protected)
If set, calls `Release` on the context (the context's IUnknown sub-object is at +8: `(*(vtbl(ctx+8)) + 0x10)(ctx+8)`) and clears +0x30.

### 0x7FF4E0FE75C `CRenderTarget::ProcessSetRoot(CMilSlaveHandleTable *, MILCMD_TARGET_SETROOT const *)`
1. `UnRegisterNotifierInternal(this, m_pRootVisual)`; `m_pRootVisual = NULL`.
2. `h = cmd->hRoot` (DWORD at +0x08 of the command). If `h == 0` the root is simply cleared and the function returns S_OK.
3. Otherwise `res = handles->GetResource(h, 18)`, where 18 (0x12) is `MIL_RESOURCE_TYPE` **Visual**. If NULL: returns `MILERR_BADMESSAGE` (0x88980403) with `DoStackCapture(hr, 138)`.
4. `RegisterNotifier(this, res)`; on failure `DoStackCapture(hr, 141)` and return the error. On success `m_pRootVisual = res`.

`MILCMD_TARGET_SETROOT` layout used: `{DWORD opcode; DWORD targetHandle; DWORD rootHandle}` (rootHandle at +0x08).

### 0x7FF4E146754 `CRenderTarget::ProcessSetFlags(CMilSlaveHandleTable *, MILCMD_TARGET_SETFLAGS const *)`
Returns `0x8000FFFF` (E_UNEXPECTED). Opcode 27 (`set flags`) is only implemented by the subclasses that need it.

### 0x7FF4E146760 `CRenderTarget::IsOfType(MIL_RESOURCE_TYPE)`
`return type == 0x17;`

## Constants
| Value | Name | Use |
|---|---|---|
| 0x17 | `TYPE_RENDERTARGET` | `IsOfType` |
| 0x12 | `TYPE_VISUAL` | root visual lookup (`GetResource(h, 18)`) |
| 0x88980403 (-2003303421) | `MILERR_BADMESSAGE` | root handle not found |
| 0x8000FFFF (2147549183) | `E_UNEXPECTED` | unsupported command |
| 0x80004001 | `E_NOTIMPL` | `CFlipChain::ProcessSection` stub used in the base slots |

`DoStackCapture` source-line arguments in this class: 0x3A (58, Initialize), 0x5F (95, GetDrawingContext), 138 and 141 (ProcessSetRoot).

## Relationships
- Base: `CMilSlaveResource`.
- Creates/owns: `CDrawingContext` (render pass state), root notifier on a `CMilSlaveResource` (visual).
- Used by: every slave render target (see Vtable). `CRenderTargetManager` owns the set of targets per composition.
- Reads: `CMilSlaveHandleTable::GetResource`, `CMilSlaveResource::RegisterNotifier` / `UnRegisterNotifierInternal`.

## Open questions
1. Vtable meaning of the `CMilSlaveResource` slots at +0x20..+0x58 is shared with `CMilGdiSpriteBitmap`/`CFlipChain`: the names here are the folded bodies, not the interface method names. Needs the `CMilSlaveResource` doc to name them (`vtables.txt` at 0x7FF4E176AA0).
2. The constructor's base call is written as `CMILCOMBase::CMILCOMBase`, but the vtable shows `CMilSlaveResource` methods; LTCG most likely inlined the `CMilSlaveResource` constructor. Exact size of `CMilSlaveResource` is needed to fix the base-object size (see `CMilSlaveResource.c` ctor).
3. Which opcode maps to which command-slot index (+0x60..+0x90) is only given by the dispatcher in `CMilSlaveResource`. (Address of dispatcher: see that class.)

## Re-implementation (layer 8)

Authoritative over the first-pass text above.

Still layer 9: `Initialize` (`CDrawingContext::Create`) and `ReleaseDrawingContext`.
