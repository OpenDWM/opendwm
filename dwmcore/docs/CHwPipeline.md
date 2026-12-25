# CHwPipeline

**Base:** none (`CHwPipeline` vtable at `0x7FF4E17DBC8`; slots +0x00 scalar deleting dtor `0x7FF4E15FBD8`, +0x08 `Execute` `0x7FF4E0C09B8`; slots +0x10 to +0x20 are pure in this table) · **Implements:** none · **Size:** at least 1152 bytes (the inline item array ends at +0x480). The allocation site is not in this class (see open question 1).
**Source:** `export/classes/CHwPipeline.c` (6 functions, 288 lines)

## Purpose
`CHwPipeline` is the per-render-target container that the hardware path builds for one primitive batch (one brush, one effect list, one geometry). It holds:
- an ordered array of **color source items** (56-byte records, see Field layout), produced by `CHwPipelineBuilder` from the brush and effect list (group 6 `CHwPipelineBuilder`, group 7 `CHw*ColorSource`);
- the **vertex-buffer builder** and the pipeline objects that execute the batch (`+0x20`, `+0x28`, `+0x30`);
- a `CBufferDispenser` (`+0x38`, 0x318-byte inline buffer) used to allocate the vertex builders and color sources for this batch.

Lifetime: created per batch by the surface render target (`CHwSurfaceRenderTarget`, group 5) and destroyed when the batch completes. It is not reused. The owning render target is at `+0x08` and the device at `+0x10` (copied from `rt+1376`). Threading: render thread, inside the device lock.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `0x7FF4E17DBC8` |
| +0x08 | `CHwSurfaceRenderTarget*` | m_pRenderTarget | owner, set by the constructor argument |
| +0x10 | `CD3DDeviceLevel1*` | m_pDevice | copied from `rt+1376` (`*(rt+172*8)`) in the constructor |
| +0x18 | `DWORD` | m_compositionMode | set by `SetupCompositionMode`; default `10` (no mode) |
| +0x1C | `DWORD` | (zero, unknown) | |
| +0x20 | `IObject*` | m_pPrepared | "primary stage" object; `Execute` calls its vtbl +0x68 (slot 13) and later its vtbl +0x80 and +0x100 (see Execute). Released (vtbl +0x28 with arg 1) in `ReleaseExpensiveResources` and the dtor |
| +0x28 | `IObject*` | m_pExecutor | non-owning reference (never released here; guess: owned by the render target). Its vtbl +0x08 is called with `m_pPrepared` in `Execute` |
| +0x30 | `CHwShaderPipeline*` | m_pShaderPipeline | when non-null `Execute` takes the shader path (`CHwShaderPipeline::Execute`, vtbl +0x08) |
| +0x38 | `CBufferDispenser` | m_dispenser | constructed with buffer `this+0x58` of size 0x318 |
| +0x58 | `BYTE[0x318]` | dispenser buffer | |
| +0x370 | `DynArrayImpl<0>` | m_colorSourceItems (header) | data pointer at +0x370 (the code's `this+880`) |
| +0x384 | `DWORD` | m_itemCapacity | the code's `this+900` |
| +0x388 | `DWORD` | m_itemCount | number of valid items (the code's `this+904`) |
| +0x3A0 | `item[4]` | inline item storage | the initial data pointer points here; items are 56 bytes (see below) |

The inline storage starts at `this+928` (0x3A0). The constructor is passed `this+912` with capacity 4, so the 16-byte difference is unexplained (open question 2). Items are 56 (0x38) bytes. Item `k` is at `data + 56*k`:

| Item offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | 8 bytes | (unknown, zeroed at construction) | |
| +0x08 | `IColorSource*` | m_pSource | the color source object: vtbl +0x18 `GetSourceType`, +0x38 `SendVertexMapping(builder, format)`, +0x40 `Realize`, +0x08 `Release` |
| +0x1C | `DWORD` | m_vertexFormat | passed to `SendVertexMapping` as the MilVertexFormatAttribute argument |
| +0x30 | `DWORD` | m_flag | when non-zero, `SetupVertexBuilder` uses the first loop (see Builder) |

Items are numbered `0..m_itemCount-1`. Item `k`'s source is at `data + 56*k + 8`.

## Vtable
`0x7FF4E17DBC8`: +0x00 `vector deleting destructor` (`0x7FF4E15FBD8`), +0x08 `Execute` (`0x7FF4E0C09B8`), +0x10 `RealizeColorSourcesAndSendState(CHwVertexBuffer const *)`, +0x18 `InitializeForRendering(...)`, +0x20 `SendDeviceStates(CHwVertexBuffer const *)`. In the base these three are pure; `CHwShaderPipeline` implements them (`CHwShaderPipeline.md`, vtable `0x7FF4E17DBA0`). Other slots used by the code (`+0x20`, `+0x68` on the objects it calls) belong to the pipeline stage and the color-source classes.

## Methods

### 0x7FF4E0BB9F4 `ReleaseExpensiveResources()`
For each item `k`: if `item.m_pSource != 0`, `Release` it (vtbl +0x08) and clear the pointer. Set `m_itemCount = 0`. If `m_pPrepared` (+0x20) is set: call its vtbl +0x28 with arg 1 and clear it. Clear `+0x28` and `+0x30` (no release).

### 0x7FF4E0BCEB4 `SetupCompositionMode(MilCompositingMode::Enum m)` (protected)
Maps the `MilCompositingMode` value to `m_compositionMode` (+0x18). The mapping is (verified from the if-chain): `0 -> 1`, `1 -> 0`, `2 -> 3`, `3 -> 4`, `4 -> 6`, `5 -> 5`, `6 -> 7`, `7 -> 8`, and every value `>= 8` -> `9`. (The enum meanings are in group 5/7; the table is the constant to reproduce.)

### 0x7FF4E0BCED0 `RealizeColorSources()` (protected)
For each item `k` with a source `s`: `t = s->GetSourceType()` (vtbl +0x18, returns an int).
- `t == 1`: skip.
- `t <= 0`: error `0x88980080` (line 298).
- `t == 2` or `t == 3`: call `s->Realize()` (vtbl +0x40); on failure `DoStackCapture(hr, 290)`.
- `t == 4` or `t == 8`: skip.
- any other value: error `0x88980080` (line 298).
Returns the first failure, else 0.

### 0x7FF4E0BD49C `~CHwPipeline()`
Sets the vptr. Releases every item's source (vtbl +0x08), releases `m_pPrepared` (+0x20, vtbl +0x28 with arg 1), destroys the `DynArrayImpl<0>`. The dispenser destructor runs as a member.

### 0x7FF4E0C09B8 `Execute()` (vtbl +0x08)
Two paths:
1. **Shader path** (`m_pShaderPipeline != 0`): `hr = this->vtbl[+0x20]()` (virtual, implemented by the subclass; errors 106, 107 on failure). If OK: `hr = m_pShaderPipeline->vtbl[+0x08](m_pShaderPipeline, m_pDevice)` (`CHwShaderPipeline::Execute`, errors 106/107 with `DoStackCapture`).
2. **Stage path** (`m_pShaderPipeline == 0`):
   - `hr = m_pPrepared->vtbl[+0x68]()` (error 120 on failure);
   - `hr = m_pExecutor->vtbl[+0x08](m_pExecutor, m_pPrepared)` (error 123);
   - if `hr == 0x08980002`: `hr = 0`, and if `m_pPrepared->vtbl[+0x60]()` is false, return 0 at once;
   - `hr = m_pPrepared->vtbl[+0x80](m_pPrepared, &this->m_pShaderPipeline)` (error 135): the output object becomes the next `m_pShaderPipeline` (the code writes it to `this+0x30`);
   - release `m_pPrepared` (vtbl +0x08), null it.
   Final cleanup: release `m_pPrepared` (vtbl +0x28 with arg 1) if still set.
Returns the hr of the last step. The exact meaning of each virtual is in the stage classes (see open question 3).

### 0x7FF4E0C0A6C `CHwPipeline(CHwSurfaceRenderTarget *rt)`
Sets the vptr. `m_pRenderTarget = rt`. `m_pDevice = rt->+1376`. Constructs `CBufferDispenser(this+0x38, this+0x58, 0x318)`. Constructs the item array (`DynArrayImpl<0>` with capacity 4). Zeroes the four inline items (56 bytes each). `m_compositionMode = 10`, `m_itemCount = 0`, clears `+0x20`, `+0x28`, `+0x30`.

## Constants
- Composition mode default `10` (`m_compositionMode`); the switch in `SetupCompositionMode` (see above).
- Status codes: `0x88980080` (`-2003304320`, not supported / invalid source type; WGX family, name unverified); `0x08980002` (`144179202`, "no more work" status returned by a stage, treated as success in `Execute`).
- Sizes: `CBufferDispenser` buffer 0x318 bytes; item size 0x38 bytes; inline items 4.
- DoStackCapture lines: 106, 107, 120, 123, 135, 290, 298.

## Relationships
- Created by `CHwSurfaceRenderTarget` (group 5). Uses `CHwPipelineBuilder` (group 6, fills the items through `SendPipelineOperations`), `CHwShaderPipeline` (group 6), `CHwVertexBuffer::Builder` (group 6, `SetupVertexBuffer` calls `SendVertexMapping` on each item), `CBufferDispenser`, `CD3DDeviceLevel1` (device), and the color source classes (group 7 `CHw*ColorSource`: `GetSourceType`, `Realize`, `SendVertexMapping`).

## Open questions
1. **Allocation site and size**: the object's allocation call is not in this class. Find the `CHwSurfaceRenderTarget` method that creates pipelines and its size argument.
2. **Item array header**: `DynArrayImpl<0>(this+880, this+912, 4)` but the inline items start at `this+928`. Check the `DynArrayImpl<0>` constructor (`0x7FF4E0C0A6C` calls it) to find where the data pointer is set.
3. **Virtual slots 0x20 and 0x80 and 0x100 of stage objects**: the names are in group 6/7 (`CHwPipelineShader`, `CHwPipelineBuilder`); identify them when those classes are written.
4. **`Execute` stage path**: confirm the meaning of the `0x08980002` return and the handoff through `this+0x30` (guess: the pipeline builds a shader pipeline for the next pass).

## Re-implementation (layer 7b)
`src/CHwPipeline.h/.cpp` · tests: Pipeline_SolidFill, Pipeline_LinearGradientFill, Pipeline_BitmapFill.

- Layout 0x470: render target +0x08, device +0x10, blend mode +0x18 (default 10, `SetupCompositionMode` maps the compositing mode), vertex builder +0x20, geometry generator +0x28, vertex buffer +0x30, a `CBufferDispenser` +0x38 over the 0x318-byte scratch at +0x58, the item list `DynArray<HwPipelineItem>` +0x370 with 4 inline items at +0x390.
- `HwPipelineItem` is 0x38 bytes: stage, sampler, colour source, the 32-byte `ShaderFunctionDefinition` at +0x10, the source's vertex attribute at +0x30.
- `Execute` treats `S_NOTHING_TO_FILL` from the geometry as success and flushes through `FlushInternal(&m_pVB)`.
- The vtable is the deleting destructor, `Execute`, then the pure `RealizeColorSourcesAndSendState`, `InitializeForRendering`, `SendDeviceStates` (implemented by `CHwShaderPipeline`).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
