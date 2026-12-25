# CMilSlaveRenderData

**Base:** `CMilSlaveResource` (→ `CMILCOMBase`) · **Implements:** none · **Size:** 0x80 bytes (128) (factory type 0x15, `Alloc(128)`, `CResourceFactory.md`; ctor 0x7FF4E0E22C8, dtor 0x7FF4E0F0C20)
**Source:** export/classes/CMilSlaveRenderData.c (9 functions). Uses `CMilDataStreamWriter` (+0x30, group 2), `CMilDataBlockReader` / `CMilDataStreamReader` (group 2), `DynArrayImpl<1>` (+0x60).

## Purpose
`CMilSlaveRenderData` is the server-side content of a visual: the flat, compact **render-instruction stream** that udwm writes with opcode 25 (`MILCMD_RENDERDATA`, `udwm/docs/CVisual.md` / `CDrawVisualTreeInstruction`) and binds to a visual with opcode 33 (`SETCONTENT`, `CMilVisual::ProcessSetContent`). Each record in the stream is one drawing instruction (rectangle, image, geometry, glyph run, push/pop of clip, opacity or transform, nested visual, glass, mesh, scene3D, occlusion rectangle, bitmap). Records reference resources (brushes, geometries, bitmaps, transforms, scalar values) by **index** into a per-object resource list, which is filled when the stream is received.

Life cycle: created by the factory (refcount 1). Its content is replaced wholesale by each `ProcessUpdate` (opcode 25); the previous resource references are released first (`DestroyRenderData`). A visual registers as a dependent of its render data (`CMilVisual::SetContent`), so every update notifies the visual (`NotifyOnChanged`, which calls `CMilVisual::OnChanged` → `PropagateFlags`).

Draw: `Draw(IDrawingContext *ctx)` interprets the stream. It is called by `CMilVisual::RenderContent` and `CMilVisual::CollectOcclusion` (occlusion pass), with a `CDrawingContext` or a `COcclusionContext` as the context. The same code serves the content bounder and the occlusion pass, through the `IDrawingContext` virtuals. Threads: composition (render) thread only.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `void*` | vptr | `CMilSlaveRenderData::vftable` (0x7FF4E177AA0) |
| +0x08 | `LONG` | m_cRef | `CMILCOMBase` refcount |
| +0x10 | `CPtrArrayBase` | m_dependents | notifier list (visuals that use this content) |
| +0x18 | `DWORD` | m_flags | base flags (bits 1-2 notify re-entrancy counter) |
| +0x20 | `CComposition*` | m_pComposition | set by the ctor; used for `CMilScheduleManager` (+152) and solid brushes |
| +0x28 | `CMilScheduleRecord*` | m_pScheduleRecord | unscheduled in `DestroyRenderData` when non-null (set outside this class) |
| +0x30 | `CMilDataStreamWriter` (0x30 bytes) | m_stream | the instruction stream: a linked list of data blocks (`LIST_ENTRY` head at +0x30, see "Stream format"). Constructed by `CMilDataStreamWriter::CMilDataStreamWriter(this+0x30)`, reset by `CMilDataStreamWriter::Reset`. |
| +0x60 | `DynArray<CMilSlaveResource*,1>` (0x20 bytes) | m_resources | resource list indexed by the stream: data `+0x60`, inline `+0x68`, cInline `+0x70`, capacity `+0x74`, count `+0x78`; element = `CMilSlaveResource*` (8 bytes, each `AddRef`'d through `RegisterNotifier`). Index 0 is reserved (always NULL). |
| +0x80 | | (end) | sizeof = 0x80 |

Notes:
- The ctor passes `DynArrayImpl<1>(this+0x60, 0, 0, 0, 8)` (element size 8, no inline buffer).
- The count is the DWORD at +0x78 (`this[30]`), capacity the DWORD at +0x74 (`this[29]`), data the QWORD at +0x60 (`this[12]`).

## Vtable
`CMilSlaveRenderData::vftable` @ 0x7FF4E177AA0 (9 slots, inherits the `CMilSlaveResource` vtable):

| Slot | Offset | Address | Method |
|---|---|---|---|
| 0-2 | +0x00..+0x10 | (thunks) | QueryInterface, AddRef, Release |
| 3 | +0x18 | 0x7FF4E0F0BE0 | `vector deleting destructor` (`~CMilSlaveRenderData`, then `Free` if flag bit0) |
| 4 | +0x20 | 0x7FF4E155628 | `ProcessSection` (base, `E_NOTIMPL`) |
| 5 | +0x28 | 0x7FF4E0B44A8 | base, returns 0 |
| 6 | +0x30 | 0x7FF4E0B563C | `IsOfType(t)`: `t == 21` (0x15) |
| 7 | +0x38 | 0x7FF4E0B44CC | base no-op |
| 8 | +0x40 | 0x7FF4E0B44B4 | `OnChanged` (base, returns 1) |

## Methods

### 0x7FF4E0E22C8 `CMilSlaveRenderData(CComposition *comp)`
`CMILCOMBase` init; `+0x10 = 0`, `+0x18 = 0`; vptr; `CMilDataStreamWriter` ctor at +0x30; `DynArrayImpl<1>` ctor at +0x60 (empty, element 8); `+0x28 = 0`; `+0x20 = comp`.

### 0x7FF4E0F0C20 `~CMilSlaveRenderData()`
vptr; `DestroyRenderData()`; `~DynArrayImpl<1>` (+0x60); `~CMilDataStreamWriter` (+0x30); `~CMilSlaveResource`.

### 0x7FF4E0DBC34 `DestroyRenderData()`
1. For `i` in `0 .. count-1`: `UnRegisterNotifierInternal(this, list[i])` (drops the reference), `list[i] = NULL`. Count is not reset inside the loop.
2. `count = 0`.
3. If `+0x28` (schedule record) is non-null: `CMilScheduleManager::Unschedule(comp + 152, &m_pScheduleRecord)`.
4. `CMilDataStreamWriter::Reset(+0x30)` (drops all blocks).

### 0x7FF4E0DBCC0 `ProcessUpdate(CMilSlaveHandleTable *handles, const MILCMD_RENDERDATA *cmd, const void *data, UINT cbData)` (opcode 25)
`cmd` layout: `UINT Type` (+0), `HMIL_RESOURCE Handle` (+4), `UINT cbData` (+8); the records start at `cmd + 12` (`data`, the caller passes `(char*)cmd + 12`), and `cbData` (the 4th argument) must equal `cmd->cbData`.
1. `DestroyRenderData()`.
2. If `cmd->cbData == 0`: skip to step 6 (empty content).
3. If the 4th argument `!= cmd->cbData`: `0x88980403`, `DoStackCapture(0x88980403, 84)`, then `DestroyRenderData()`, return.
4. `CMilDataStreamWriter::Reset(+0x30)`; `AddBlockData(+0x30, data, cbData)` (copies the bytes into one new data block; failure → line 92).
5. `GetHandles(this, handles)` (rewrites every handle field in the records to a resource-list index, see below; failure → line 98 and `DestroyRenderData`).
6. `NotifyOnChanged(this, 0)` (dependents, i.e. the visual, are marked dirty). Returns the HRESULT.

### 0x7FF4E0DEC8C `GetHandles(CMilSlaveHandleTable *handles)`
Walks every record of the stream and, for each handle-valued field, calls `CMilSlaveResource::AddHandleToArrayAndReplace` (see `CMilSlaveResource.md`), which resolves the channel handle through `handles`, registers this object as a dependent of the resource, appends it to the resource list (+0x60) and writes the new index back into the record. Procedure:
1. Walk the list block (`CMilDataBlockReader`), splicing the writer head into the pending list as in `CMilDataStreamWriter` (same relinking as in `Draw`).
2. Reserve index 0: `list[count] = NULL; count += 1` (grow via `DynArrayImpl<1>::AddMultipleAndSet` if full; failure → line 187).
3. Iterate the records (`GetFirstItemSafe`/`GetNextItemSafe`). Per record type (see "Instruction set") check the minimum length (`v26 < N` → `0x88980403` at the line in the table below) and convert each listed handle field with `AddHandleToArrayAndReplace(this, field, expected_type, &list, handles)`. A NULL handle (0) stays 0 (= index 0, the NULL resource).
4. Push/pop balance: instructions 116, 117, 118, 119 push (`balance++`), 120 pops (`balance--`). At the end `balance != 0` → `0x88980403`, line 294. An unknown record type is traced (`DoStackCapture(0x88980403, 49)`) and **skipped**: the walk goes on and the update succeeds (the first pass read it as a failure).
5. Errors from the reader: lines 35 and 275.

Failure codes: E_OUTOFMEMORY-style counter overflow at line 176 (`0x80070216`), `0x88980403` for each size/balance error.

### 0x7FF4E0B8974 `Draw(IDrawingContext *ctx)`
Interprets the stream into the context (see "Instruction set" for the mapping). Behaviour:
1. Move the writer's head into the pending list (same snapshot step as in `GetHandles`).
2. Create a `CMilDataBlockReader` on the list head. `GetFirstItemSafe`; failure → `DoStackCapture(hr, 0x1EE)`, return.
3. Loop over records. For each record: first call `ctx->ApplyRenderState()` (vtable +0x78), then dispatch on the record type (the `op` DWORD). Resource fields are read as `list[index]` from the resource list; immediate fields are read from the record payload (pointers into the stream, valid during the draw).
4. Depth counter `depth` (local, starts at 0): each push (116-119) does `depth++` (via the `IDrawingContext::Push*` call). Instruction 120 (pop): if `depth > 0`, `ctx->Pop()` (vtable +0x58) and `depth--`. If `depth == 0`, the pop closes a **bounding frame**: call `EndBoundingFrame(...)` (see below) and continue with the frame's parent context.
5. Each dispatch's failure: `DoStackCapture(hr, line)` and return `hr` (lines in the table).
6. End of stream (`GetNextItemSafe` returns 1): release the bounding frame if any, return 0. (The loop returns `S_OK` on normal end.)

The instruction methods are virtual on the context (table below). Context types: `CDrawingContext` (rendering), `COcclusionContext` (occlusion pass; several methods are no-ops there), and the content bounder's context. Slot offsets are those of `IDrawingContext`.

### (ours) `SetDrawVisual(CMilVisual *visual)`
PORT10 (`../../docs/dcomp-plan.md` D2h): dwmcore's own render data that draws a visual of another tree, for a window
node's clone (`CWindowNode::CopyDCompTargets`: the source's DirectComposition target). `DestroyRenderData`, then the one
record a client's `DrawVisual` is (`{12, 108, 1}`, as udwm's `CDrawVisualTreeInstruction` writes it), the resources
`{NULL, visual}` with the notifier registered as `GetHandles` registers it, and `NotifyOnChanged`. Failure: trace 40401,
nothing kept.

### 0x7FF4E0B9C00 `DrawGlass(ctx, resources, cResources, record)` (opcode 105, private)
1. Read three doubles from resources `payload[6]`, `payload[7]`, `payload[8]` (type 28; `GetCurrentValue<double>` with default 0). Clamp each to `[0, 1.2]` (negative → 0, > 1.2 → 1.2). Store them as the glass opacity/alpha parameters (`v28`, `v29`, `v30`).
2. Read the colour resource `payload[4]` (type 29, `GetCurrentValue<D3DCOLORVALUE>`, default black/zero) and call `CCapturedGlassColorizationParameters::SetscRGBGlassColor(params, colour)`.
3. Read the colour resource `payload[5]` and call `SetscRGBAfterglowColor(params, colour)`.
4. `ctx->DrawGlass(geom[payload0], geom[payload1], geom[payload2], geom[payload3], &params)` (vtable +0x08). Errors: lines 906, 914, 922, 942, 961, 976.

### 0x7FF4E14F9D4 `EndBoundingFrame(int *depth, CRenderDataDrawFrame **frame, IDrawingContext **ctxOut, IDrawingContext *baseCtx)`
Closes a bounding frame started by a nested draw (the frame object holds the parent frame link at +0x20 and the parent context at +0x08, and its bounds at +0x18). Steps:
1. Copy the 16-byte bounds from `*(frame+0x00) + 0x24` into the buffer that `*(frame+0x18)` points to (the bounds accumulator owned by the frame's bounder; a 4-float rectangle). If right < left or bottom < top, set the buffer to all zero.
2. `CDrawingContext::EndFrame(frame.ctx, 0)`.
3. Release the current frame; `*frame = frame.parent`; `*ctxOut = parent ? parent.ctx : baseCtx`; `*depth = frame.savedDepth`.
4. If the new context is non-null: create a solid white brush (`CMilSolidColorBrushDuce::CreateFromColor(&brush, comp, {1,1,1,1})`) and call `newCtx->DrawRectangle(bounds, brush, NULL)` (vtable +0x00), then release the brush. This records the child frame's bounds into the parent bounding context.

## Instruction set
Record = `DWORD cb` (total size incl. this word, multiple of 4, ≥ 8), `DWORD op` (character code), `payload` (`cb - 8` bytes). Offsets below are from the start of the record (`cb` word = +0). `payload[i]` is at `+8 + 4i`. Resource fields are DWORD indices into the resource list (converted from handles by `GetHandles`). "min" = the minimum of `op + payload` bytes checked by `GetHandles` (= `cb - 4`).

| op | char | min | Context method (vtable slot) | Resource fields (payload index: expected type) | Immediate data |
|---|---|---|---|---|---|
| 104 | `h` | 12 | `DrawBitmap(src)` (+0x28) | p0: 54 (bitmap) | none |
| 105 | `i` | 40 | `DrawGlass` (+0x08) via `CMilSlaveRenderData::DrawGlass` | p0-p3: 43 (geometries), p4, p5: 29 (colours), p6-p8: 28 (doubles) | none |
| 106 | `j` | 12 | `DrawMesh2D(geom2D, imageSource)` (+0x38) | p0: 11 (mesh geometry 2D category), p1: 36 (image source category) | none |
| 107 | `k` | 36 | `DrawOcclusionRect(data)` (+0x48) | none | 32 bytes at p0 (rect data; the drawing context body is a no-op in both contexts, so the payload is structural; guess) |
| 108 | `l` | 8 | `DrawVisual(visual)` (+0x40) | p0: 18 (visual) | none |
| 109 | `m` | 44 | `DrawRectangle(rect, brush, NULL)` (+0x00) | p8: 47 (brush category) | MilPointAndSizeD at p0 (32 bytes) |
| 110 | `n` | 44 | `DrawRectangle(rect, brush, rectRes)` (+0x00) | p8: 47 (brush), p9: 31 (rect value) | MilPointAndSizeD at p0 |
| 111 | `o` | 12 | `DrawGeometry(brush, geom)` (+0x10) | p0: 47 (brush), p1: 43 (geometry) | none |
| 112 | `p` | 44 | `DrawImage(source, rect, NULL)` (+0x18) | p8: 36 (image source) | MilPointAndSizeD at p0 |
| 113 | `q` | 44 | `DrawImage(source, rect, rectRes)` (+0x18) | p8: 36, p9: 31 (rect value) | MilPointAndSizeD at p0 |
| 114 | `r` | 12 | `DrawGlyphRun(brush, glyphRun)` (+0x20) | p0: 47 (brush), p1: 20 (glyph run) | none |
| 115 | `s` | 12 | `DrawScene3D(scene)` (+0x30) | p0: 1 (scene 3D) | none |
| 116 | `t` | 12 | `PushClip(geom)` (+0x50) — push | p0: 43 (geometry) | none |
| 117 | `u` | (none) | `PushOpacity(&value, NULL)` (+0x60) — push | none | double at p0 (8 bytes) |
| 118 | `v` | 20 | `PushOpacity(&value, opacityRes)` (+0x60) — push | p2: 28 (double value) | double at p0 |
| 119 | `w` | 12 | `PushTransform(transform)` (+0x68) — push | p0: 38 (transform category) | none |
| 120 | `x` | (none) | `Pop()` (+0x58) — pop; if the local depth is 0, `EndBoundingFrame` instead | none | none |

Before each record: `ApplyRenderState()` (+0x78). Once per draw: nothing else in this class (the bounding test `IsBounding` at +0x70 is used by the context, not here).

Type numbers in the table are the MIL resource types (`CResourceFactory.md`, `udwm/docs/udwm.md` §5). Category types 11, 36, 38, 43 and 47 are answered by the base classes' `IsOfType` (they are not creatable); 1, 18, 20, 28, 29, 31, 54 are exact types.

Dispatch line numbers used in `Draw` (for DoStackCapture): 597 (`p`), 624 (`h`), 537 (`i`), 650 (`j`), 662 (`k`), 674 (`l`), 553 (`m`), 569 (`n`), 583 (`o`), 612 (`q`), 688 (`r`), 636 (`s`), 758 (`t`), 724 (`v`), 741 (`w`), 786/778 (`x`), 704 (`u`), 812 (next item). Each of these is an `IDrawingContext` call error path.

## Stream format
Blocks: `CMilDataBlockReader` walks a linked list of blocks. Each block (written by `CMilDataStreamWriter::AddBlockData`) starts with a `LIST_ENTRY` (16 bytes: Flink, Blink), then a DWORD at +0x10 (unused by the reader), a DWORD `cbBlock` at +0x14 and the data at +0x18. The reader (`CMilDataStreamReader`) walks the records inside one block: a record's size word must be ≥ 8, a multiple of 4, and no larger than the remaining bytes (otherwise E_FAIL, 0x80004005 = 2147500037). `GetFirstItemSafe` returns `S_OK`, or `1` at the end of the list, or an error. Consecutive blocks are read in order; a block boundary with data left over returns `-2147467259` (0x80004005).

## Constants
- Instruction ids (character codes, decimal in the table): 104-120 as above.
- Clamp constant `DOUBLE_1_2` = 1.2 (`__real@3ff3333333333333`), glass parameter clamp.
- Offsets: list head +0x30, resource list +0x60 (count +0x78).
- Errors: `0x88980403` (bad record, size, balance), `E_FAIL` 0x80004005 (malformed stream, `-2147467259`), `2147500037` (0x80004005).
- Colour for bounding frames: (1,1,1,1).

## Relationships
- Created by: `CResourceFactory::Create` (type 0x15).
- Updated by: `CComposition` opcode 25 (`ProcessUpdate`, the record bytes come right after the 12-byte command header).
- Bound by: `CMilVisual::ProcessSetContent` (opcode 33; registers this as a notifier source; the visual's `+0x78` pointer); drawn by `CMilVisual::RenderContent` (slot +0x90), `CMilVisual::CollectOcclusion` (slot +0x88), `CMilVisual::GetContentBounds` (slot +0x80, via `CContentBounder::GetContentBounds`).
- Uses: `CMilDataStreamWriter`, `CMilDataBlockReader`, `CMilDataStreamReader`, `CMilSlaveResource::AddHandleToArrayAndReplace`, `CMilSlaveResource::RegisterNotifier` / `NotifyOnChanged`, `GetCurrentValue<T,V>` (`TMilSlaveValue.md`), `CMilSolidColorBrushDuce::CreateFromColor`, `CDrawingContext::EndFrame`, `CRenderDataDrawFrame` (group 2), `CMilScheduleManager::Unschedule`, `DoStackCapture`.

## Open questions
1. Instruction 107 (`k`, occlusion rectangle): the context slot +0x48 is a folded no-op in `CDrawingContext` and in `COcclusionContext`. Verify that it is really `DrawOcclusionRectangle` and that the payload is a MilRectF (16 bytes) or a MilPointAndSizeD (32 bytes); the pseudocode passes the payload pointer only.
2. Instructions 117/118 (push opacity): slot +0x60 `CDrawingContext::PushOpacity(double const &, TMilSlaveValue<double>*)` takes the immediate as a `double const &`; the payload is read as an 8-byte value at p0 (`*(QWORD*)(payload)`). Confirm the byte order and whether the same double is also used as an immediate in 118 when the resource is non-null.
3. `EndBoundingFrame` copies its bounds from `*(frame+0x00) + 0x24` (16 bytes). The first QWORD of the frame is the bounder object (not identified here; probably `CContentBounder`or `CRenderDataDrawFrame` state). Identify that object before implementing; see `CRenderDataDrawFrame` (group 2).
4. The block header's DWORD at +0x10 (unused by the reader) and the `CMilDataStreamWriter` layout (group 2): confirm there is no extra field needed by `Reset`.
5. Ordering: the stream is not copied on `Draw`; the list-splice step in `Draw` and `GetHandles` (writer head moved into the pending list at `+0x40`) implies a double-buffer across frames. Confirm with `CMilDataStreamWriter` (group 2).

## Re-implementation (layer 9)
A Mesh2D draw needs its colour array: a batch without one is rejected (line 1125). Its texture coordinates are in pixels. `EndBoundingFrame` returns `E_FAIL` with no frame open. `/src` adds that guard to the frame stack.
