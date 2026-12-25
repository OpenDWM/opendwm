# CDeviceDependentResource

**Base:** none (plain object) · **Implements:** none · **Size:** at least 0x18 bytes (fields at +0x08 and +0x10 are used)
**Source:** `export/classes/CDeviceDependentResource.c` (4 functions)

## Purpose
A `CDeviceDependentResource` is a small handle that ties one client object to the **desktop's slave HWND render target** (`CSlaveHWndRenderTarget`, group 5) so the object can be notified when the device is lost. The object holds the composition engine (`CComposition`) that owns the desktop render target, and a pointer to the render target it is currently registered with. When the device is lost the render target calls `ReleaseDeviceResources` on the registered objects, which unregisters them; the next `GetRenderInterface` call re-registers them.

The callers are the objects that need a render interface for the desktop (group 5, not in this group). Lifetime: owned by those callers. Threading: the composition thread.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr or unused | | no vtable in this class (the methods are direct calls) |
| +0x08 | `CComposition*` | m_pComposition | set by the owner; `RegisterDeviceDependentResource` reads it (`this[1]`) and asks it for the desktop target |
| +0x10 | `CSlaveHWndRenderTarget*` | m_pRenderTarget | non-null while registered (`this[2]`); set by `RegisterDeviceDependentResource`, cleared by `UnRegisterDeviceDependentResource` |

## Methods

### ReleaseDeviceResources() `0x7FF4E0DC628`
Thunk: calls `UnRegisterDeviceDependentResource`.

### UnRegisterDeviceDependentResource() `0x7FF4E0DC630`
If `m_pRenderTarget` is set: `m_pRenderTarget->UnRegisterDeviceDependentResource(this)` (`CSlaveHWndRenderTarget`), then clears `m_pRenderTarget`.

### RegisterDeviceDependentResource() `0x7FF4E0F5270`
If `m_pRenderTarget == 0`: `t = CComposition::GetDesktopTargetNoAddRef(m_pComposition)`. If `t` is non-null: `hr = t->RegisterDeviceDependentResource(this)`; on failure `DoStackCapture(hr, 28)`; on success `m_pRenderTarget = t`.

### GetRenderInterface(bool flag, IRenderTargetInternal **out) `0x7FF4E0F51FC`
1. If `m_pRenderTarget == 0`: `RegisterDeviceDependentResource()`; on failure `DoStackCapture(hr, 75)`.
2. If still no target: returns `0x88982F0C` (not registered; the "not usable" HRESULT of this group).
3. `hr = m_pRenderTarget->GetRenderInterface(flag, out)` (`CSlaveHWndRenderTarget::GetRenderInterface`); on failure `DoStackCapture(hr, 80)`.

## Constants
- `0x88982F0C` (`-2003292404`): "no target" result, same sentinel used throughout group 6.
- DoStackCapture lines 28, 75, 80.

## Relationships
- `CComposition` (group 5/6, owner, `GetDesktopTargetNoAddRef`), `CSlaveHWndRenderTarget` (group 5, `RegisterDeviceDependentResource`, `UnRegisterDeviceDependentResource`, `GetRenderInterface`).

## Open questions
1. The owner of `CDeviceDependentResource` objects is not in this class; find the classes that embed it (check `CSlaveHWndRenderTarget` docs).
2. The first field (vtable or not): the code shows no vptr, so it is a plain struct; confirm from the constructor callers.
