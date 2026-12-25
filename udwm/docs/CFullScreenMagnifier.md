# CFullScreenMagnifier

**Base:** `CBaseObject` (refcount +0x08) · **Implements:** none · **Size:** 0x40 bytes (from `CFullScreenMagnifier::Create`, `HeapAlloc(64)`)
**Source:** `../shared/dll/udwm/export/classes/CFullScreenMagnifier.c` (9 functions). The vtable lists the vector deleting thunk at 0x7FF72FC05F0.

## Purpose
Full-desktop magnifier state. It owns the scale and offset of the desktop root visual, plus the colour-effect hook for the desktop. It is created by `CMagnifierControl::Initialize` and is the object `CMagnifierControl` forwards `0x4000004E` (colour) and `0x4000004F` (factor) to, and PORT10 OpenDWM's `0x4F000025` (Windows 10's colour filter). The magnifier itself is applied by MIL, which scales the desktop visual (`CVisual::SetScale`) and offsets it (`CVisual::SetOffset`).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vtable* | | `CFullScreenMagnifier::vftable` @ 0x7FF72FE3E28 |
| +0x08 | DWORD | m_cRef | CBaseObject refcount |
| +0x10 | MIL_CHANNEL* | m_pChannel | stored by the ctor, cleared by the dtor, never read (see open questions). |
| +0x18 | CResource* | m_pRenderTarget | AddRef'd. Target of `CMD 70` (`MILCMD_TARGET_SETCLEARCOLOR`) when magnification is on. Replaced by `SetRenderTarget`. |
| +0x20 | CVisual* | m_pDesktopVisual | AddRef'd. The visual that is scaled/offset/colour-transformed. It is `CMagnifierControl+0x20` (desktop root). |
| +0x28 | double | m_factor | magnification factor. Initialised to 1.0 (`0x3FF0000000000000`). |
| +0x30 | double | m_offsetX | from `UpdateSettings` `a3`. Stored as-is; truncated to int when applied. |
| +0x38 | double | m_offsetY | from `UpdateSettings` `a4`. |
| +0x40 | MilColorTransform | m_colorEffect | PORT10, OpenDWM's: the magnifier's colour effect. Identity at first. |
| +0xA4 | MilColorTransform | m_colorFilter | PORT10, OpenDWM's: the colour filter. Identity at first, and always on Windows 7. |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF72FC05F0 | `CFullScreenMagnifier::\`vector deleting destructor'` (calls `~CFullScreenMagnifier` 0x7FF72FC0630) |

## Methods

### `HRESULT CFullScreenMagnifier::SetRenderTarget(CResource* r)` — 0x7FF72FB5DE0
Release old `+0x18`, store `r` with AddRef, return 0 (never fails).

### `CFullScreenMagnifier::CFullScreenMagnifier(channel, resource, visual)` — 0x7FF72FB6988
`CBaseObject::CBaseObject`; vtable; `+0x10 = channel`; `+0x18 = resource` (AddRef); `+0x20 = visual` (AddRef); `+0x28 = 1.0`; `+0x30 = 0.0`; `+0x38 = 0.0`.

### `static HRESULT CFullScreenMagnifier::Create(channel, resource, visual, CFullScreenMagnifier** out)` — 0x7FF72FB95F0
`p = heap_alloc(64)` (E_OUTOFMEMORY, trace 0x5D). ctor. `Initialize(p)`; success: `*out = p; AddRef(p)`; failure: trace 0x5F. `Release(p)`.

### `HRESULT CFullScreenMagnifier::Initialize(void)` — 0x7FF72FB968C
`UpdateSettings(1.0, 0.0, 0.0)`; returns 0.

### `HRESULT CFullScreenMagnifier::UpdateSettings(double factor, double dx, double dy)` — 0x7FF72FB96B4
Central routine. Applies the desktop magnification. Traces as printed.
```
changed = (m_factor != factor)
m_factor = factor; m_offsetX = dx; m_offsetY = dy
MitHitTest::SetMagnification(factor, dx, dy)             // PORT10, OpenDWM's: for win32k's hit tests
if (factor > 1.01):                                      // magnifier ON
    if (changed && m_pRenderTarget):
        Send CMD 70 = MILCMD_TARGET_SETCLEARCOLOR (24 bytes) to m_pRenderTarget:
            {DWORD 70, DWORD h, MilColorF {r=0, g=0, b=0, a=1.0f /*ms_opacityGlassSheet*/}}   // opaque black
            // trace 0xAC on failure, return
    CVisual::SetInterpolationMode(m_pDesktopVisual, 1)       // linear
    pt = { (int)m_offsetX, (int)m_offsetY }
    CVisual::SetOffset(m_pDesktopVisual, &pt)
    s = m_factor
else:                                                    // magnifier OFF
    CVisual::SetInterpolationMode(m_pDesktopVisual, 0)
    CVisual::ClearInterpolationMode(m_pDesktopVisual)
    CVisual::SetOffset(m_pDesktopVisual, {0,0})
    s = 1.0
CVisual::SetScale(m_pDesktopVisual, s, s)
hr = CVisual::RenderRecursive(m_pDesktopVisual)          // trace 0xDB on failure
return hr
```
- The `1.01` threshold is a double literal. Factors up to and including 1.01 count as off.
- The clear colour (opaque black) is only sent when the magnifier turns on, or when the factor changes while it is on. It fills the screen area the scaled-up desktop no longer covers. Turning magnification off sends no reset, and none is needed, because the unscaled desktop covers the whole target.
- Offsets are converted with `(int)` (truncate toward zero), not rounded.

### `virtual CFullScreenMagnifier::~CFullScreenMagnifier(void)` — 0x7FF72FC0630
Vtable. Release `+0x20` then `+0x18` (both nulled). `+0x10` zeroed. `CBaseObject::~CBaseObject`.

### `HRESULT CFullScreenMagnifier::OnSetDesktopColorEffect(const MilColorTransform& t)` — 0x7FF72FD6B48
`CVisual::SetColorTransform(m_pDesktopVisual, &t)` (trace 0xF3 on failure). Then `CVisual::RenderRecursive(m_pDesktopVisual)` (trace 0xF8). Returns the last HRESULT. PORT10: ours keeps `t` and calls `UpdateColorTransform`.

### PORT10 (OpenDWM's): `OnSetDesktopColorFilter(const MilColorTransform& t)`, `UpdateColorTransform()`
Windows 10's colour filter (`../../docs/magnifier-plan.md` §9), kept apart from the magnifier's effect as 19041's udwm does (`OnSetPersistentDesktopColorEffect` 0x180088114). `UpdateColorTransform` (19041 0x180088198) gives the desktop visual filter × effect (row vectors: the filter is applied first) and renders, with the original's traces. With the filter at identity the product is the effect.

### `HRESULT CFullScreenMagnifier::OnSetDesktopMagnificationFactor(double f, int dx, int dy)` — 0x7FF72FD6BA8
`UpdateSettings(f, (double)dx, (double)dy)`. Trace 0x114 on failure.

## Constants, strings, registry values, messages
- `1.01` (factor threshold) and `1.0` (default factor).
- MIL command `70` (`0x46`) = `MILCMD_TARGET_SETCLEARCOLOR` (dwmcore `CSlaveHWndRenderTarget::ProcessSetClearColor`), 24 bytes: `{70, h, MilColorF}` sent to the render-target resource. The colour is `{0, 0, 0, 1.0f}` (opaque black); the 1.0 is the pooled literal `CLivePreview::ms_opacityGlassSheet`.
- `CVisual` calls: `SetInterpolationMode(1|0)`, `ClearInterpolationMode`, `SetOffset(POINT)`, `SetScale(sx, sy)`, `SetColorTransform(MilColorTransform)`, `RenderRecursive`.
- HRESULT: none defined here. Failures pass through the callee's HRESULT.

## Relationships
- Owned by `CMagnifierControl` (`+0x38`). `CMagnifierControl::SetRenderTarget` forwards the render target. `CMagnifierControl::OnMagnifierApiMessage` forwards `0x4000004E` (`OnSetDesktopColorEffect`) and `0x4000004F` (`OnSetDesktopMagnificationFactor`), and then calls `RenderAndCommit`.
- Uses `CLivePreview::ms_opacityGlassSheet` (CLivePreview.c).
- Targets the desktop root visual `CDesktopManager+0x50` (via `CMagnifierControl+0x20`).

## Re-implementation notes
- The original's object is 0x40 bytes; ours has the two PORT10 fields after it.
- Keep the call order inside `UpdateSettings`: clear-colour command (`CMD 70`) first (only on change while on), then interpolation, offset, scale, render. The render call is the commit point.
- Offsets are passed as the integer part of the doubles. Store the doubles as given.

## Open questions
None open.

Resolved:
- ~~Reset when turned off~~ resolved: `CMD 70` is the render target's clear colour, not an opacity, so no reset is needed (see Constants).
- ~~`CMD 70`~~ resolved: `MILCMD_TARGET_SETCLEARCOLOR` with opaque black (dwmcore's dispatcher).
- ~~Purpose of `+0x10` (channel)~~ resolved: none. The only accesses in the binary are the store in the ctor (0x7FF72FB69AF) and the clear in the dtor (0x7FF72FC0663); every command goes through the render-target and visual resources, which carry their own channel. `/src` keeps the field for the layout.
