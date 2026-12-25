# CMilScene3DDuce

**Base:** `CMilSlaveResource` · **Implements:** none · **Size:** 0x58 bytes (88) (factory type 0x01, `Alloc`/`AllocClear(88)`, `CResourceFactory.md`; dtor 0x7FF4E0E688C)
**Source:** export/classes/CMilScene3DDuce.c (10 functions). Command struct: udwm `CFlip3D.cpp` `MILCMD_SCENE3D` (opcode 122, 52 bytes).

## Purpose
A 3D scene: the root of a 3D drawing, combining a model (`CMilModel3DGroupDuce`), a camera (`CMilMatrixCameraDuce` / `CMilCameraDuce` family) and a viewport rectangle in the destination's coordinates. Drawn by instruction 115 (`CDrawingContext::DrawScene3D`, vtable +0x30), which opens a 3D pass (`Begin3D`), synchronises the animations, renders the camera and the model. Used by udwm for Flip3D (`CFlip3D`) and the 3D window tiles.

## Command layout (opcode 122, `MILCMD_SCENE3D`)
| Offset | Type | Field |
|---|---|---|
| +0x00 | `UINT` | Type (122) |
| +0x04 | `HMIL_RESOURCE` | Handle |
| +0x08 | `MilPointAndSizeD` (32 B) | Viewport (x, y, width, height) |
| +0x28 | `HMIL_RESOURCE` | hModel (`CMilModel3DGroupDuce`) |
| +0x2C | `HMIL_RESOURCE` | hCamera (camera resource) |
| +0x30 | `HMIL_RESOURCE` | hViewportAnimations (a rect value, type 0x1F; 0 = none) |

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00..+0x1F | base | | |
| +0x20 | `CMilSlaveResource*` | m_pModel | model group (registered) |
| +0x28 | `CMilSlaveResource*` | m_pCamera | camera (registered) |
| +0x30 | `MilPointAndSizeD` (32 B) | m_viewport | copy of the viewport from the command (`x` at +0x30, `y` at +0x38, `width` at +0x40, `height` at +0x48) |
| +0x50 | `CMilSlaveResource*` | m_pViewportAnim | viewport animation resource (registered), NULL if none |
| +0x58 | | (end) | sizeof 0x58 |

## Vtable
Slot 6 `IsOfType` (0x7FF4E0E6094; `t == 1`), slot 7 `UnRegisterNotifiers` (0x7FF4E0E60DC), slot 8 `OnChanged` (`CMilSlaveResource::OnChanged`), slot 9.. not used.

## Methods
### 0x7FF4E0E6354 `ProcessUpdate(handles, cmd)` (opcode 122)
1. `UnRegisterNotifiers()` (vtable +0x38).
2. `m_pModel = GetResource(handles, cmd+40)` (no type check); NULL → `0x88980403`, error exit.
3. `m_pCamera = GetResource(handles, cmd+44)`; NULL → error exit.
4. Copy the 32-byte viewport (`cmd+8`) to `m_viewport`.
5. `m_pViewportAnim = (cmd+48) ? GetResource(handles, cmd+48) : NULL`; NULL on non-zero handle → error exit.
6. `RegisterNotifiers(handles)` (`RegisterNotifier` for model, camera and viewport animation; failure → `DoStackCapture`, error exit).
7. `NotifyOnChanged(this, 0)`. Error exit: `DoStackCapture`, `UnRegisterNotifiers()`.

### 0x7FF4E0E6428 `RegisterNotifiers(handles)`: `RegisterNotifier` on the model, camera and viewport animation.
### 0x7FF4E0E60DC `UnRegisterNotifiers()`: `UnRegisterNotifierInternal` on the three sources, all set to NULL.
### 0x7FF4E0E75F8 `SynchronizeAnimatedFields()`: if `m_pViewportAnim`, copy its `MilPointAndSizeD` value (+0x20 of the `TMilSlaveValue<MilPointAndSizeD>`, 32 bytes) into `m_viewport`. Returns 0.
### 0x7FF4E0E77B0 `SynchronizeAnimations(CMilSlaveResource *camera)`: propagates the animated values of the camera (and model) to the render state; not traced.
### 0x7FF4E0E7738 `IsDepthSpanRequired(camera, matrix, bool *out)`: whether the depth span must be computed for the scene (depends on the camera's clip planes; `CMilMatrixCameraDuce::ShouldComputeClipPlanes`).
### 0x7FF4E0E7668 `RenderCamera(CContextState *state, CMilSlaveResource *camera, const float *viewport, bool *out)`: if `camera` is not type 2 (`IsOfType(2)`), `DoStackCapture`; otherwise `camera->vtable[+0x60](camera, state)` (`ApplyToContextState`, see `CMilMatrixCameraDuce.md`).
### 0x7FF4E0E8BA8 `RenderScene3D(CDrawingContext *ctx, IRenderTargetInternal *rt, CContextState *state)`
1. `SynchronizeAnimatedFields()` (failure → return).
2. Viewport: `x = m_viewport.x`, `y = m_viewport.y`; the far corner is `x + width`, `y + height` (animated values are copied above).
3. If the context reports a bounding pass (`ctx->vtable[+0x70]` IsBounding, `CDrawingContext::IsBounding`), the viewport is used directly; otherwise the current visual's rectangle (`GetCurrentVisual(ctx) + 56`, the visual's bounds) is passed to `Begin3D`.
4. `CDrawingContext::Begin3D(ctx, &state, visualBounds)` (failure → return); `SynchronizeAnimations(camera)`.
5. `RenderCamera(state, camera, viewport, &depthSpan)`; `IsDepthSpanRequired` decides whether the depth span is needed.
6. Render the model group (`m_pModel->vtable[+0x48] = Render(walker)`) with the state; then `End3D` (not traced in full).

## Constants
- Opcode 122; payload 52 bytes; viewport 32 bytes.
- Errors: `0x88980403` for missing model/camera/animation handles (`DoStackCapture` at the error exits).
- Type 1 exact.

## Relationships
- Uses: `CMilModel3DGroupDuce` (`Render`), camera (`CMilMatrixCameraDuce`, `CMilCameraDuce`), `CDrawingContext::{Begin3D, End3D, GetCurrentVisual, IsBounding}`, `CContextState`, `CMilSlaveResource` notifier APIs.
- Created by: `CResourceFactory::Create` (type 1). Drawn by: instruction 115 (`CMilSlaveRenderData::Draw`, `DrawScene3D`, slot +0x30).
- udwm: `CFlip3D`, `CTopLevelWindow3D`.

## Open questions
1. `hReserved` (cmd+48) is treated as a viewport animation (32-byte value); confirm against udwm's use (`CFlip3D`).
2. The bounding-pass branch and the `Begin3D` argument (`visual + 56`) are read from the Hex-Rays output; check the asm.
3. `SynchronizeAnimations` and the model render call were not read in full.
