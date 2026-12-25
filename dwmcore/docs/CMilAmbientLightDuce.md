# CMilAmbientLightDuce

**Base:** `CMilModel3DDuce` (the abstract 3D model, type 0x04: transform at +0x20; `src/CMilModel3DDuce.h`) → `CMilSlaveResource`; a `CMILLightAmbient` member at +0x40 (its vptr set by the factory) · **Implements:** none · **Size:** 0x58 bytes (88) (factory type 0x07, `AllocClear(88)`, `CResourceFactory.md`; dtor 0x7FF4E119530)
**Source:** export/classes/CMilAmbientLightDuce.c (8 functions). Command: `MILCMD_AMBIENTLIGHT` (opcode 125, 32 bytes; udwm `CDesktopManager.cpp`, the desktop darkening light).

## Purpose
An ambient light: a colour (RGBA floats) with an optional colour animation, used by 3D scenes and the 3D pipeline (`CMILLightAmbient`, not in this group).

## Command layout (opcode 125)
| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (125) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `float color[4]` | colour (r, g, b, a) |
| +0x18 | `HMIL_RESOURCE` | hTransform (a Transform3D, type 0x0E; 0 = none) |
| +0x1C | `HMIL_RESOURCE` | hColorAnimations (a colour value, type 0x1D; 0 = none) |

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x20 | `CMilTransform3DDuce*` | m_pTransform | the model's transform (cmd +0x18), registered |
| +0x28 | `D3DCOLORVALUE` | m_color | colour from the command, replaced by the animated value |
| +0x38 | `CMilSlaveColor*` | m_pColorAnimations | colour animation (cmd +0x1C, `TMilSlaveValue<D3DCOLORVALUE>`, value at +0x20), registered |
| +0x40 | `CMILLightAmbient` (0x18) | m_light | the realisation (`GetRealization` sets it from `m_color`) |
| +0x58 | | (end) | sizeof 0x58 |

## Vtable
Vtable 0x7FF4E1775D0: `+0x30 IsOfType` (0x7FF4E0E5690, `t == 7 || t == 6 || t == 4`), `+0x38 UnRegisterNotifiers` (0x7FF4E0FA198), `+0x40 OnChanged` (base), and the model slots `+0x48 GetTransform` (0x7FF4E0E784C, shared), `+0x50 PreRender(CPrerenderWalker *, CMILMatrix *)` (0x7FF4E0E8F5C), `+0x58 Render` (`S_OK`), `+0x60 PostRender` (no-op), `+0x68 GetDepthSpan` (`S_OK`). `GetRealization(CMILLightAmbient **)` (0x7FF4E0E8FE4) is not virtual.

## Methods
### 0x7FF4E0FB600 `ProcessUpdate(handles, cmd)` (opcode 125)
1. `UnRegisterNotifiers()`.
2. `m_pTransform = cmd+0x18 ? GetResource(handles, cmd+0x18, 0x0E) : NULL` (missing → `0x88980403`, line 526); the colour; `m_pColorAnimations = cmd+0x1C ? GetResource(..., 0x1D) : NULL` (line 546); `RegisterNotifiers` (line 556).
3. `m_color = cmd+8` (16 bytes).
4. `m_pReserved = cmd+28 ? GetResource(handles, cmd+28) : NULL` (missing → error exit).
5. `RegisterNotifiers(handles)` (failure → error exit); `NotifyOnChanged(this, 0)`.

### 0x7FF4E0FB68C `RegisterNotifiers(handles)`: `RegisterNotifier` on `m_pTransform` (line 580) and `m_pColorAnimations` (581).
### 0x7FF4E0FA198 `UnRegisterNotifiers()`: `UnRegisterNotifierInternal` on both; NULL.
### 0x7FF4E0E7620 `SynchronizeAnimatedFields()`: if `m_pColorAnim`, copy its colour (+0x20, 16 bytes) into `m_color`. Returns 0.
### 0x7FF4E0E8FE4 `GetRealization(CMILLightAmbient **out)`: synchronises the colour and returns the realised light built from `m_color`.
### 0x7FF4E0E8F5C `PreRender(CPrerenderWalker *walker, CMILMatrix *m)`: `GetRealization` (line 39), then `CMILLightData::AddAmbientLight(walker+0x78, light)` (layer 9).
### 0x7FF4E119530 `~CMilAmbientLightDuce()`: primary vptr; `UnRegisterNotifiers()`; `~CMilSlaveResource()`.

## Constants
- Opcode 125; payload 32 bytes; type 7 exact.
- Colour floats in `D3DCOLORVALUE` order (r, g, b, a).
- Errors: `0x88980403` for missing animation or reserved handle.

## Relationships
- Uses: `TMilSlaveValue<D3DCOLORVALUE,...,29>` (`TMilSlaveValue.md`), `CMILLightAmbient`, `CPrerenderWalker`.
- Used by: 3D scenes (`CMilModel3DGroupDuce`, `CMilScene3DDuce`), udwm `CDesktopManager`.

## Open questions
1. The reserved handle (cmd+28) has no use recovered beyond registration.
2. `PreRender` body not traced.
