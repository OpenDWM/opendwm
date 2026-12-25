# CHwTVertexBuffer&lt;T&gt; (T = CD3DVertexXYZDUV2 | CD3DVertexXYZDUV8) and its nested `Builder`

**Base:** `CHwVertexBuffer` (primary, vptr at +0x00). Sub-objects: `ITriangleSink<PointXYA>` at +0x30, `ILineSink<PointXYA>` at +0x38 · **Implements:** `CHwVertexBuffer`, `ITriangleSink<PointXYA>`, `ILineSink<PointXYA>` · **Size:** 0xA0 (guess: the V2 and V8 instances are 0xA0 apart inside `CD3DDeviceLevel1`, V2 at +0x1368 (4968), V8 at +0x1408 (5128))
**Source:** `export/classes/CHwTVertexBuffer.c` (11 functions), `export/classes/CHwTVertexBuffer__Builder.c` (75 functions, nested `Builder`), `export/classes/CHwVertexBuffer__Builder.c` (2 functions, factory; section at the end)

Two instantiations exist. **V2** = `CD3DVertexXYZDUV2` (32-byte vertex, two texture-coordinate pairs). **V8** = `CD3DVertexXYZDUV8` (80-byte vertex, eight pairs). The template is the same; stride, expansion table and mapping size differ. Where addresses differ the form is `V2 / V8`.

## Purpose
`CHwTVertexBuffer<T>` is the CPU-side geometry accumulator of the hardware path. The pipeline (`CHwPipeline`, group 6) asks `CHwVertexBuffer::Builder::Create` for a builder for a set of vertex attributes. The factory picks V2 when the requested attributes are a subset of `0x30B` (XY, Z, Diffuse, UV0, UV1); otherwise V8 when they are a subset of `0xFF0B` (XY, Z, Diffuse, UV0..UV7); otherwise it returns `E_FAIL` (`0x80004005`, line 431). The builder is allocated from `CBufferDispenser` (`0x120` bytes for V2, `0x258` for V8, align 8; `E_OUTOFMEMORY` = `0x8007000E` on failure, line 0x337). The vertex buffer object it writes into is embedded in the device (`CD3DDeviceLevel1`), so its lifetime is the device's. Threading: composition thread, under the device's enter/leave lock.

The vertex buffer owns three accumulators. The builder fills them; `DrawPrimitive` draws them with `CD3DDeviceLevel1::DrawPrimitiveUP`:

| Accumulator | DynArray base | Filled by | Drawn as |
|---|---|---|---|
| triangles | `this+0x40` | `ITriangleSink::AddTriangle` (3 vertices per call) | `TRIANGLELIST`, `count` vertices |
| strip | `this+0x60` | `Builder::AddParallelogram`, `AddLineAsTriangleStrip` (6 vertices per call) | `TRIANGLESTRIP` from data + 1 vertex, `count-2` triangles |
| lines | `this+0x80` | `ILineSink::AddLine` (2 vertices per call) | `LINELIST` |

Each accumulator is a `DynArrayImpl<1>` with base B: data pointer at B+0x00, capacity (DWORD) at B+0x14, count (DWORD) at B+0x18. Grow with `DynArrayImpl<1>::Grow(&base, stride, extraElements)`, which returns an HRESULT. Element stride is 0x20 (V2) or 0x50 (V8).

## Field layout
Offsets are from the start of the `CHwTVertexBuffer<T>` object. A call on the ITS sub-object passes `this+0x30`; on ILS, `this+0x38` (`ILineSink::AddLine` calls `AddLineAsTriangleStrip(this-0x38)`, the builder calls ITS slot 0 with `this+0x30`).

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `void*` | vptr | primary vtable (see Vtable) |
| +0x20 | `DWORD` | m_pending (guess) | zeroed by `BeginBuilding` and `FlushInternal`; tested by `IsEmpty`; never written elsewhere in this class |
| +0x28 | `Builder*` | m_pActiveBuilder | `Builder::BeginBuilding` stores `this` here; `ILS::AddLine` reads the builder's clip bottom through it |
| +0x30 | vptr | ITS sub-object | `ITriangleSink<PointXYA>` vtable |
| +0x38 | vptr | ILS sub-object | `ILineSink<PointXYA>` vtable |
| +0x40 | `void*` | triangle data | DynArray base `this+0x40` |
| +0x54 | `DWORD` | triangle capacity | |
| +0x58 | `DWORD` | triangle vertex count | zeroed by `BeginBuilding`/`FlushInternal`; drawn by `DrawPrimitive` |
| +0x60 | `void*` | strip data | DynArray base `this+0x60` |
| +0x74 | `DWORD` | strip capacity | |
| +0x78 | `DWORD` | strip vertex count | zeroed by `BeginBuilding`/`FlushInternal` |
| +0x80 | `void*` | line data | DynArray base `this+0x80` |
| +0x94 | `DWORD` | line capacity | |
| +0x98 | `DWORD` | line vertex count | zeroed by `BeginBuilding`/`FlushInternal` |

Derivation of the sub-object offsets: ITS base `a1+0x10` = `this+0x40`, ITS capacity `a1+0x24` = `this+0x54`, ITS count `a1+0x28` = `this+0x58`. ILS base `a1+0x48` = `this+0x80`, capacity `a1+0x5C` = `this+0x94`, count `a1+0x60` = `this+0x98`. Strip (`Builder::AddParallelogram`, via `this`): base `+0x60`, capacity `+0x74`, count `+0x78`.

## Vertex formats (contract for `/src`)
The input layouts are created in `CHwSurfaceRenderTargetSharedData::InitStateObjects` (not in this group) from `g_rgVertexTypeInputLayouts` (`0x7FF4E18F470`, 16-byte entries `{D3D10_INPUT_ELEMENT_DESC *desc, UINT count}`). The created layout is stored in the device at `+0xB70 + 8*i`. V2 uses `+0xB70` (i = 0), V8 uses `+0xB80` (i = 2). Each `D3D10_INPUT_ELEMENT_DESC` is 32 bytes (`LPCSTR SemanticName; UINT SemanticIndex; DXGI_FORMAT Format; UINT InputSlot; UINT AlignedByteOffset; D3D10_INPUT_CLASSIFICATION InputSlotClass; UINT InstanceDataStepRate`). All elements use input slot 0, per-vertex, step 0.

| i | Vertex | Stride | Desc array (rdata) | Elements (semantic: format @ offset) | Device slot | VS signature (`g_rgVertexShaders` index) |
|---|---|---|---|---|---|---|
| 0 | CD3DVertexXYZDUV2 | 32 | `0x7FF4E17FF80` (4) | POSITION0 R32G32B32_FLOAT @0; TEXCOORD0 R8G8B8A8_UNORM @12; TEXCOORD1 R32G32_FLOAT @16; TEXCOORD2 R32G32_FLOAT @24 | +0xB70 | 4 |
| 1 | CD3DVertexXYZDUV6 | 64 | `0x7FF4E17FB80` (8) | POSITION0 float3 @0; TEXCOORD0 UNORM4 @12; TEXCOORD1..6 float2 @16..56 | +0xB78 | 5 |
| 2 | CD3DVertexXYZDUV8 | 80 | `0x7FF4E17FE00` (10) | POSITION0 float3 @0; TEXCOORD0 UNORM4 @12; TEXCOORD1..8 float2 @16..72 | +0xB80 | 6 |
| 3 | CD3DVertexXYZWDUV8 | 84 | `0x7FF4E17FC80` (10) | POSITION0 float4 @0; TEXCOORD0 UNORM4 @16; TEXCOORD1..8 float2 @20..76 | +0xB88 | 7 |

The last column is `g_rgVertexTypeInputLayoutShaderEntries` (`0x7FF4E18F9A0` = `{4,5,6,7}`), indices into `g_rgVertexShaders` (`0x7FF4E18A160`). Index 3 (XYZW, 84 bytes) is not used by this class; `CHw3DGeometryRenderer` reads the slots by index (`device+2928+8*i`).

Vertex structs as this class writes them (offsets verified by the stores in `AddTriangle`, `ExpandVerticesFast` and `TransferAndExpandVerticesGeneral`):
```
struct CD3DVertexXYZDUV2 {     // 32 bytes
    float x, y, z;             // +0x00 +0x04 +0x08; z = 0.5f when generated
    DWORD diffuse;             // +0x0C  bytes R,G,B,A (premultiplied)
    float u0, v0;              // +0x10 +0x14   texture 0 (mapping at builder+0x80)
    float u1, v1;              // +0x18 +0x1C   texture 1 (mapping at builder+0x98)
};
struct CD3DVertexXYZDUV8 {     // 80 bytes
    float x, y, z;             // +0x00 +0x04 +0x08
    DWORD diffuse;             // +0x0C
    float uv[8][2];            // +0x10 .. +0x4F   texture k at +0x10 + 8k
};
```
The staging vertices that `AddTriangle`, `AddLine` and `AddParallelogram` write before expansion use the same stride with different meanings: `+0x00 x`, `+0x04 y` are the source (untransformed) position; `+0x08` is written only by expansion; `+0x0C` is the per-vertex coverage alpha `A` as a float (the third member of `PointXYA`, `1.0f` for parallelograms); `+0x10..` are source UVs when they are supplied by the caller. After expansion `x, y` are device-space positions, `+0x0C` is a premultiplied colour, and the UVs are generated from the transformed position.

## Vtable
Primary (`CHwVertexBuffer`): V2 `0x7FF4E17B120`, V8 `0x7FF4E17E238`.

| Slot | Offset | V2 | V8 | Method |
|---|---|---|---|---|
| 0 | +00 | `0x7FF4E0BB380` | `0x7FF4E0C9840` | `SendVertexFormat(CD3DDeviceLevel1*)` |
| 1 | +08 | `0x7FF4E0BF334` | `0x7FF4E0C97C0` | `DrawPrimitive(CD3DDeviceLevel1*)` |
| 2 | +10 | `0x7FF4E156820` | (folded to the V2 body) | `IsEmpty()` |

ITS (`ITriangleSink<PointXYA>`): V2 `0x7FF4E17E2E8`, V8 `0x7FF4E17F658`; slot 0 `AddTriangle(PointXYA const&, PointXYA const&, PointXYA const&)` = `0x7FF4E0D1F30` / `0x7FF4E1158A0`.

ILS (`ILineSink<PointXYA>`): V2 `0x7FF4E17FDC8`, V8 `0x7FF4E17FDC0`; slot 0 `AddLine(PointXYA const&, PointXYA const&)` = `0x7FF4E158E80` / `0x7FF4E1590E4`.

Builder vtable: V2 `0x7FF4E17A9C0`, V8 `0x7FF4E17DA50`. Slot list in the Builder section.

## Methods (CHwTVertexBuffer&lt;T&gt;)

### SendVertexFormat(CD3DDeviceLevel1 *dev)  `0x7FF4E0BB380` / `0x7FF4E0C9840`
`rsm = dev+0x0F98` (`CHwRenderStateManager*`). If `rsm+0x20` (cached input layout) != `dev+0xB70` (V2) or `dev+0xB80` (V8), call `rsm->ForceSetInputLayout(layout)`. No return value.

### DrawPrimitive(CD3DDeviceLevel1 *dev)  `0x7FF4E0BF334` / `0x7FF4E0C97C0`
Stride `s` = 0x20 (V2) or 0x50 (V8).
1. If triangle count (+0x58) != 0: `dev->DrawPrimitiveUP(TRIANGLELIST, +0x40 data, count, s)`. Failure: `DoStackCapture(hr, 357)`, return hr.
2. If strip count (+0x78) != 0: `dev->DrawPrimitiveUP(TRIANGLESTRIP, (+0x60 data) + s, count-2, s)`. Failure line 389.
3. If line count (+0x98) != 0: `dev->DrawPrimitiveUP(LINELIST, +0x80 data, count, s)`. Failure line 403.
Returns the last hr (0 if nothing was drawn). The strip is drawn from its second vertex, so the first vertex of each strip is a leading vertex that is skipped.

### IsEmpty()  `0x7FF4E156820`
Returns 1 when `dword[+0x20] == 0 && dword[+0x98] == 0 && dword[+0x78] == 0 && dword[+0x58] == 0`, else 0.

### ITS::AddTriangle(PointXYA const &a, b, c)  `0x7FF4E0D1F30` / `0x7FF4E1158A0`
`DynArrayImpl<1>::Grow(this+0x40, stride, 3)` when the array is full (failure: `DoStackCapture(hr, 0x133)`), then count += 3. The three staging vertices are written at `base+0`, `base+s`, `base+2s`: for each `PointXYA` (three dwords `x, y, A`), `x -> +0x00`, `y -> +0x04`, `A -> +0x0C`. `+0x08` and the UV slots are left for expansion. Returns the grow hr (`DoStackCapture(hr, 0xA9)` on error).

### ILS::AddLine(PointXYA const &a, b)  `0x7FF4E158E80` / `0x7FF4E1590E4`
`this = ILS - 0x38`. Let `bottom = *(int*)(builder+0x18)` where `builder = this->m_pActiveBuilder (+0x28)`. Test `(float)(bottom + 1) <= a.y` (the FIRST endpoint's y, `a+0x04`):
- true: two staging vertices (`a`, then `b`) are appended to the line array (`+0x80`, count `+0x98`, grow by 2, failure line 0x15A). `DoStackCapture(hr, 214)` on grow errors.
- false: the same two staging vertices go into a stack scratch buffer and `AddLineAsTriangleStrip(this, v0, v1)` is called (its errors are line 226).

### AddLineAsTriangleStrip(vertex const *a, vertex const *b)  `0x7FF4E158F90` / `0x7FF4E1591FC`
Appends six vertices to the strip array (`+0x60`, count `+0x78`, cap `+0x74`; grow by 6, failure line 0x10E; outer error 0x623). Constant `s = g_fTranslucent_Draw_Scale` (`0x7FF4E18CF58`, value **0.5**). Let `ax = a.x - s`, `ay = a.y - s`, `ay2 = a.y + s`, `bx = b.x - s`, `col = a.+0x0C` (copied to all six vertices as the diffuse-slot DWORD). Vertices in order: `(ax, ay)`, `(ax, ay)`, `(ax, ay2)`, `(bx, ay)`, `(bx, ay2)`, `(bx, ay2)`. Only `a.y` is used for the Y coordinates, so the path is correct for horizontal runs (see open question 2).

## Builder (nested class `CHwTVertexBuffer<T>::Builder`)
The builder turns one batch of primitives into the accumulators of its vertex buffer. The steps:
1. **Collect.** `AddTriangle(MilPoint2F*)`, `AddParallelogram(MilPoint2F const*)`, `AddIndexedVertices` and `AddLine` store staging vertices (`x, y, A`).
2. **Choose the expansion.** `SetupConverter(src, want, format)` picks one routine (stored at `+0x30`) from the attributes that are missing (`want & ~src`) and from `format & 8`.
3. **Finalize mappings.** `FinalizeMappings` fills the default z (0.5f) and the packed constant diffuse (or white).
4. **Expand.** `EndBuilding` (or `FlushInternal`) runs the routine over each accumulator. Per vertex it writes the missing attributes: z, diffuse (the constant colour multiplied by the vertex alpha `A`), and UVs from texture-mapping matrices applied to the transformed position. When waffling is enabled for a stratum, `ViewportToPackedCoordinates` then rewrites the UVs.
5. **Hand over or draw.** `FlushInternal` gives the built buffer to the owning pipeline (vtable +0x10 of `builder+0x08`), or, for an indexed batch, draws it with `RenderPrecomputedIndexedTriangles`, or draws the accumulators with `DrawPrimitive`.

### Builder layout (V2; V8 differences in brackets)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `void*` | vptr | V2 `0x7FF4E17A9C0`, V8 `0x7FF4E17DA50` |
| +0x08 | `CHwPipeline*` | m_pPipeline | set by `CHwVertexBuffer::Builder::Create`. (guess) owner; `FlushInternal` calls its vtable +0x10 with the vertex buffer, then clears this field |
| +0x10 | `CD3DDeviceLevel1*` | m_pDevice | set by the factory. Used for `dev+0x0F98` (render-state manager), `dev+0x14A8` (`CHwD3DIndexBuffer*`, dev+5288), `dev+0x14B0` (`CHwD3DVertexBuffer*`, dev+5296) |
| +0x18 | `int` | m_clipBottom | copied in `BeginBuilding` from `rsm+0x114` (second dword of the 16-byte block at `rsm+0x110`) |
| +0x1C | `DWORD` | m_srcAttribs | `SetupConverter` arg `src` |
| +0x20 | `DWORD` | m_missingAttribs | `src`-complement: `want & ~src` |
| +0x24 | `DWORD` | m_formatAttribs | `SetupConverter` 3rd arg (MVFA); bit 0x8 selects the table column |
| +0x28 | `CHwTVertexBuffer<T>*` | m_pVB | target; the `this` of the parent |
| +0x30 | fn ptr | m_pfnExpand | chosen by `SetupConverter`; called as `(builder, count, data)` |
| +0x38 | `void*` | m_pIndexVertices | `AddIndexedVertices` arg 2 |
| +0x40 | `DWORD` | m_indexVertexCount | `AddIndexedVertices` arg 1 |
| +0x48 | `uint*` | m_pIndices | `AddIndexedVertices` arg 6 |
| +0x50 | `DWORD` | m_indexCount | `AddIndexedVertices` arg 5 |
| +0x54 | `CHwTVertexMappings<T>` | m_mappings | 136 bytes (V2) / 400 bytes (V8), see Mappings |
| +0xE4 | `float` | m_defaultZ | V2: set to 0.5f in `FinalizeMappings` when `missing & 2` and the mapping has no z constant (`mapping flags & 2` clear) |
| +0xE8 | `DWORD` | m_packedDiffuse | V2: packed constant (see FinalizeMappings), or -1 (white) |
| +0xFC | `BYTE` | m_flushed | set by `BeginBuilding` (0), `FlushInternal` (1) |
| +0xFD | `BYTE` | m_hasOutsideBounds | set by `SetOutsideBounds` |
| +0xFE | `BYTE` | m_outsideInside | set by `SetOutsideBounds` (arg); ctor sets 1 |
| +0x100 | `MilRect(int)` | m_outsideBounds | left, top, right, bottom ints at +0x100..+0x10F (V2) |
| +0x110 | `float` | m_stratumY0 | running stratum state; ctor FLT_MAX (0x7F7FFFFF) |
| +0x114 | `float` | m_stratumY1 | ctor -FLT_MAX (0xFF7FFFFF) |
| +0x118 | `float` | m_stratumY2 | ctor -FLT_MAX |

The V8 builder has the same layout for +0x00..+0x53 and then its own offsets: z at +0x1EC, packed diffuse at +0x1F0, flushed byte at +0x234, outside-bounds byte at +0x235 (guess from the offsets in the V8 code: `+492`, `+496`, `+564`, `+565`).

Builder-relative addresses used by the code: position transform `+0x68`, texture-0 matrix `+0x80`, texture-1 matrix `+0x98`, constant colour `+0x58`, mapping flags `+0x54`.

### Mappings (CHwTVertexMappings&lt;T&gt;, at builder+0x54 = Builder+84)
Constructor sets: flags = 0, constant colour at +0x04 (unset), position transform identity at +0x14 (`[1,0,0,1,0,0]`), `+0x18 = 0`, `+0x1C = 0`... The verified fields (mapping-relative):

| Offset | Size | Field | Notes |
|---|---|---|---|
| +0x00 | DWORD | flags | bits: 0x2 (z constant), 0x8 (diffuse constant), 0x100 << k (texture k mapped) (`SetTextureMapping` ORs `256 << k`) |
| +0x04 | 16 | constant colour (MilColorF) | written by `CHwConstantColorSource` (vtable +0x60) via `SetConstantMapping` |
| +0x14 | 24 | position transform (MILMatrix3x2) | `SetPositionTransform` (`memcpy 0x18`); default identity |
| +0x2C + 24k | 24 | texture k matrix | `SetTextureMapping(k, _, matrix)` (`memcpy 0x18` to `&a1[6*k + 11]`) |
| V2 +0x5C / +0x6C | 16 | waffle rect 0 / 1 (CMilPointAndSizeF) | `SetWaffling(stratum, rect, mode)`: `+0x5C + 16*stratum` |
| V2 +0x7C / +0x80 | 4 | waffle mode 0 / 1 | `+0x7C + 4*stratum`; bit 0 = waffle enabled for the stratum; bit 1 = U mirror on odd tiles; bit 2 = V mirror on odd tiles (verified in `ViewportToPackedCoordinates`) |
| V2 +0x84 | 1 | waffling enabled | any stratum with mode bit 0 set |

The V8 mapping has eight texture matrices (`+0x2C + 24k`, k = 0..7, ending at +0xEC), eight waffle rects at +0xEC + 16k (ending +0x16C), eight waffle modes at +0x16C + 4k (ending +0x18C), and the enable byte at +0x18C (mapping +396, builder +480).

### Builder methods (vtable order)

| Slot | Offset | Method | V2 | V8 |
|---|---|---|---|---|
| 0 | +00 | `AddIndexedVertices(uint count, void const *verts, uint, ulong, uint indexCount, uint const *indices)` | `0x7FF4E0D41E0` (folded) | same |
| 1 | +08 | `SetTransformMapping(MILMatrix3x2 const&)` | `0x7FF4E0D454C` (folded) | same |
| 2 | +10 | `AddTriangle(MilPoint2F *)` | `0x7FF4E0D1FE0` | `0x7FF4E11595C` |
| 3 | +18 | `AddParallelogram(MilPoint2F const *)` | `0x7FF4E0BB670` | `0x7FF4E0C9A28` |
| 4 | +20 | `IsEmpty()` | (folded) | `0x7FF4E159AA8` |
| 5 | +28 | scalar deleting destructor | `CHwVertexBuffer::Builder` `0x7FF4E0C0460` | same |
| 6 | +30 | `DrawPrimitive(CD3DDeviceLevel1*)` | `0x7FF4E159370` | `0x7FF4E1599E0` |
| 7 | +38 | `SetConstantMapping(MVFA, CHwConstantColorSource const*)` | `0x7FF4E0D8138` (V8 folded) | `0x7FF4E0D8138` |
| 8 | +40 | `SetTextureMapping(ulong, ulong, MILMatrix3x2 const*)` | `0x7FF4E0C03CC` | same |
| 9 | +48 | `SetWaffling(ulong, CMilPointAndSizeF const*, WaffleModeFlags)` | `0x7FF4E1593CC` | `0x7FF4E159A3C` |
| 10 | +50 | `FinalizeMappings()` | `0x7FF4E0BB5E4` | `0x7FF4E0C999C` |
| 11 | +58 | `SetOutsideBounds(MilRect const*, bool)` | `0x7FF4E159400` | `0x7FF4E159A70` |
| 12 | +60 | `HasOutsideBounds()` | `0x7FF4E15B824` | `0x7FF4E15B840` |
| 13 | +68 | `BeginBuilding()` | `0x7FF4E0BB61C` | `0x7FF4E0C99D4` |
| 14 | +70 | `EndBuilding(CHwVertexBuffer **out)` | `0x7FF4E0C0304` | `0x7FF4E0CA9F8` |
| 15 | +78 | (unnamed; the V8 vtable shows `CBitmapOfDeviceBitmaps::SourceState` folded here) | | |
| 16 | +80 | `FlushInternal(CHwVertexBuffer **out)` | `0x7FF4E0BB740` | `0x7FF4E159ABC` |

Note: the V2 vtable also lists `AddIndexedVertices` and `SetTransformMapping` from V8 because the bodies are folded.

### Builder methods: behaviour

**Create (factory, `CHwTVertexBuffer<T>::Builder::Create`)** `0x7FF4E0C00BC` (V2), `0x7FF4E0CA380` (V8). `*out = 0`; allocate; `Builder(mem, vb)`; `SetupConverter(builder, src, want, format)`; `*out = builder`. The `CHwVertexBuffer::Builder::Create` wrapper sets `builder+0x08 = pipeline` and `builder+0x10 = device` (see the factory section).

**Builder ctor** `0x7FF4E0C01CC` (V2) / `0x7FF4E0CA928` (V8). Zeroes +0x1C, +0x24, +0x08, +0x10; sets vptr; constructs the mappings at +0x54; zeroes +0x38..+0x50 (indexed batch); `+0x28 = vb`; `+0xFD = 0`; `+0xFE = 1`; `+0x110 = FLT_MAX`, `+0x114 = -FLT_MAX`, `+0x118 = -FLT_MAX`.

**SetupConverter(src, want, format)** `0x7FF4E0C0158` (V2) / `0x7FF4E0CA41C` (V8). Sets `+0x30 = 0`, `+0x1C = src`, `+0x24 = format`, `+0x20 = missing = want & ~src`. If `missing & ~0x10A != 0` (i.e. it contains a bit other than Z=0x2, Diffuse=0x8, UV0=0x100):
- if `missing == 0xFF02` and (`src == 1`, or `src == 9 && format == 8`): `+0x30 = ExpandVerticesFast<65282,0>`.
- otherwise `+0x30` stays 0 and falls through to `ExpandVerticesGeneral`.

Otherwise (missing is a subset of 0x10A) it selects from the table:
`fn = table[(format & 8)] [ ((missing>>1)&1) + ((missing>>6)&4) + ((missing>>2)&2) ]`, i.e. index = Z + 2·Diffuse + 4·UV0.

Table `sc_pfnExpandVerticesTable` (V2 `0x7FF4E18D600`, V8 `0x7FF4E195280`, 16 entries each, 8 per column; column 0 = `format & 8` clear, column 1 = set):

| Index (Z, D, UV0) | V2 column 0 | V2 column 1 | V8 column 0 | V8 column 1 |
|---|---|---|---|---|
| 0 (none) | `sub_7FF4E15A5BC` (counting loop, no-op) | same | same | same |
| 1 (Z) | `<2,0>` `0x7FF4E15A43C` | `<2,0>` | `<2,0>` `0x7FF4E15AE14` | `<2,0>` |
| 2 (D) | `<8,0>` `0x7FF4E15A45C` | `<8,8>` `0x7FF4E15A5CC` | `<8,0>` `0x7FF4E15ABB8` | `<8,8>` `0x7FF4E15AE34` |
| 3 (Z+D) | `<10,0>` `0x7FF4E0EC3B4` | `<10,8>` `0x7FF4E15A6FC` | `<10,0>` `0x7FF4E15AC04` | `<10,8>` `0x7FF4E15AF64` |
| 4 (UV0) | `<256,8>` `0x7FF4E15A4B0` | `<256,8>` | `<256,8>` `0x7FF4E15AC60` | same |
| 5 (Z+UV0) | `<258,8>` `0x7FF4E0BD940` | `<258,8>` | `<258,0>` `0x7FF4E15B0A4` | same |
| 6 (D+UV0) | `<264,0>` `0x7FF4E15A51C` | `<264,8>` `0x7FF4E15A83C` | `<264,0>` `0x7FF4E15ACCC` | `<264,8>` `0x7FF4E15B11C` |
| 7 (Z+D+UV0) | `<266,0>` `0x7FF4E0D83C4` | `<266,8>` `0x7FF4E15A9C4` | `<266,0>` `0x7FF4E15AD6C` | `<266,8>` `0x7FF4E15B2A4` |

The template arguments are `ExpandVerticesFast<attributesToExpand, diffuseFlag>`; the second argument is the same as the column in most rows but not in all (see open question 5). The expansion routines are template functions on `Builder`, called as `fn(builder, count, data)`. The `<n,m>` is what Hex-Rays prints in the demangled name.

**ExpandVerticesFast<A,B>(count, data)** (per vertex; `count` must be >= 1). Writes only the attributes in A, all other fields stay as staged:
- Z (0x2): `+0x08 = builder+0xE4` (0.5f; raw dword).
- Diffuse (0x8): `+0x0C = packedDiffuse` (`builder+0xE8` if the mapping has the diffuse constant, else `0xFFFFFFFF`), after swapping R and B for the R8G8B8A8 layout.
- UV0 (0x100): with the texture-0 matrix `M` (MILMatrix3x2 at `builder+0x80`: `_11,_12,_21,_22,_31,_32` at +0,+4,+8,+12,+16,+20): `u = x*_11 + y*_21 + _31`, `v = x*_12 + y*_22 + _32`, where `x, y` are the **staged** (source) coordinates. The fast routines do not apply the position transform (open question 13).
- UV1 (0x200), UV2..UV7 (V8 only, 0x400..0x8000): same with the matrix at `+0x98` (UV1), `+0xB0` (UV2), ...

For V8, `ExpandVerticesFast<65282,0>` (XY-only sources, `+0x0C` not written) writes z and eight UV pairs (texture matrices at +0x80, +0x98, +0xB0, +0xC8, +0xE0, +0xF8, +0x110, +0x128); the diffuse slot is left as staged (for a parallelogram that is `0x3F800000`, see open question 4).

**ExpandVerticesGeneral** (V2 `0x7FF4E158C24`, V8 `0x7FF4E158164`, in place). Same per-attribute rules as `TransferAndExpandVerticesGeneral` (below). (guess: identical semantics, in place.)

**TransferAndExpandVerticesGeneral(count, src, dst)** (V2 `0x7FF4E0D441C`, V8 `0x7FF4E158650`). The demangled name ends in `bool`, but the body uses the last argument as the destination pointer. For each vertex (`count` times, stride `s`):
- `x' = x*m104 + y*m112 + m120`, `y' = x*m108 + y*m116 + m124` (position transform at `builder+0x68..0x7F`).
- `z`: constant `0.5f` if `missing & 2`, otherwise copied from source `+0x08`.
- Diffuse at `+0x0C`:
  - if diffuse is present in the source (`missing & 8` clear): copy source `+0x0C`.
  - else if the output does not want diffuse (`format & 8` clear): packed constant (`builder+0xE8`, or white).
  - else the constant colour premultiplied by the vertex coverage alpha `A` (source `+0x0C` as float): `A == 0` gives 0, `A == 1` gives the constant, otherwise each channel is scaled by `a = round(A*256)` clamped to 0xFF with the 8-bit multiply rounding used in the code (lines 1085-1099). A small cache keeps the last `A` and its result.
- UV0: if `missing & 0x100`, `u0 = x'*m[0] + y'*m[2]...` from texture matrix 0 applied to the **transformed** position (`dst.x`, `dst.y`); else copy source `+0x10`.
- UV1: if `missing & 0x200`, from texture matrix 1 (`builder+0x98`) on the transformed position; else copy source `+0x18`.

**AddTriangle(MilPoint2F *p)** `0x7FF4E0D1FE0` (V2), `0x7FF4E11595C` (V8). Converts six floats (three `MilPoint2F`) to three `PointXYA` with `A = 1.0f`. If waffling is off (`builder+0xD8 == 0`, V2 check `*(a1+216)`): calls ITS slot 0 at `builder->vb+0x30`. If waffling is on: builds a `TriangleWaffler<PointXYA>` chain (`BuildWafflePipeline`) and sends the triangle through it, with errors 1515 and 1523.

**AddParallelogram(MilPoint2F const *q)** `0x7FF4E0BB670` (V2), `0x7FF4E0C9A28` (V8). Corners `q[0]`, `q[1]`, `q[2]`, `q[3]` (each `MilPoint2F` as one qword, low dword x, high dword y, `A = 1.0f`):
- Non-waffled: appends six staging vertices to the strip (`+0x60`, count `+0x78`, grow by 6): `[q0, q0, q1, q3, q2, q2]`, all with `A = 1.0f` at `+0x0C`. Drawn as a strip starting at vertex 1, the strip covers triangles `(q0, q1, q3)` and `(q1, q3, q2)`, i.e. the quad `q0, q1, q3, q2` (diagonal `q1`-`q2`).
- Waffled (`*(a1+216)` non-zero): builds the waffle chain and sends the two triangles `(q0, q1, q2)` and `(q2, q1, q3)` through `BuildWafflePipeline`.
- Errors: 1646, 1647 (waffle chain), 1657 (grow), 0x10E (grow via `DoStackCapture`).

**AddIndexedVertices(count, verts, _, _, indexCount, indices)** `0x7FF4E0D41E0` (V8 version folded in V2). Stores `+0x38 = verts`, `+0x40 = count`, `+0x48 = indices`, `+0x50 = indexCount`. Returns 0.

**SetTextureMapping(ulong index, ulong flag, MILMatrix3x2 const *m)** `0x7FF4E0C03CC`. Forwards to `CHwTVertexMappings::SetTextureMapping(mapping, index, flag, m)`. `flag` must be `-1` (0xFFFFFFFF) and `m` must be non-null; otherwise `E_NOTIMPL` (`0x80004001`) with `DoStackCapture(hr, 622)` or `623`. Copies 24 bytes to mapping `+0x2C + 24*index` and ORs `0x100 << index` into the flags.

**SetConstantMapping(MVFA, CHwConstantColorSource const *src)** `0x7FF4E0D8138`. Forwards to the mapping: `src->vtbl[+0x60](src, &mapping.+4)` writes the MilColorF, then `flags |= MVFA`. Error 0x456.

**SetWaffling(stratum, rect, mode)** `0x7FF4E1593CC`. Stores the rect at `mapping+0x5C + 16*stratum` and `mode` at `mapping+0x7C + 4*stratum`. The enabled byte (`mapping+0x84`) is set when `mode` bit 0 is set; when it is clear, the byte becomes 1 only if the other stratum's mode has bit 0 set (`enabled = OR over strata of mode bit 0`). Error 0x486 on failure.

**FinalizeMappings()** `0x7FF4E0BB5E4` (V2) / `0x7FF4E0C999C` (V8). If `missing & 2` and the mapping has no z constant (`mapping flags & 2` clear), `builder+0xE4 = 0.5f`. If `missing & 8`: `builder+0xE8 = Convert_MilColorF_scRGB_To_Premultiplied_MilColorB_sRGB(&mapping.+4)` when the mapping has the diffuse constant, else `-1`.

**SetOutsideBounds(MilRect const *r, bool inside)** `0x7FF4E159400`. If `r`: copy the rect to `+0x100`, set `+0xFD = 1`, `+0xFE = inside`. Else `+0xFD = 0`, `+0xFE = 1`.

**HasOutsideBounds()** `0x7FF4E15B824`. Returns `+0xFD`.

**BeginBuilding()** `0x7FF4E0BB61C` / `0x7FF4E0C99D4`. Let `vb = +0x28`. `+0xFC = 0` (not flushed); `vb+0x20 = 0`, `vb+0x78 = 0`, `vb+0x98 = 0`, `vb+0x58 = 0`; `vb+0x28 = builder` (active builder); `+0x18 = rsm+0x114` (clip bottom).

**EndBuilding(CHwVertexBuffer **out)** `0x7FF4E0C0304` / `0x7FF4E0CA9F8`. Calls `EndBuildingOutside` (`PrepareStratumSlow` if `+0xFD` is set). On error: `DoStackCapture(hr, 0x7F0)`. Else `ExpandVertices()`, then `*out = vb` when `out != 0`.

**ExpandVertices()** `0x7FF4E0C0354` / `0x7FF4E0CAA48`. Runs only when there is no indexed batch (`if (builder+0x40 == 0)`, the index-vertex count):
- triangles: `if (vb+0x58) { m_pfnExpand(builder, vb+0x58, vb+0x40); if waffle: ViewportToPackedCoordinates(builder, count/3, data, 3) }`
- strips: `if (vb+0x78) { m_pfnExpand(builder, count, vb+0x60); if waffle: ViewportToPackedCoordinates(builder, count/6, data, 6) }`
- lines: `if (vb+0x98) { m_pfnExpand(builder, count, vb+0x80); if waffle: ViewportToPackedCoordinates(builder, count/2, data, 2) }`

The `ViewportToPackedCoordinates(builder, nPrims, data, verts, stratum)` form is at `0x7FF4E159790` (V2); the outer form that loops over the two strata (V2) is at `0x7FF4E159710`. The V8 counterparts are `0x7FF4E15A0E0` and `0x7FF4E15A060`.

**ViewportToPackedCoordinates** (inner, per stratum `s`; `0x7FF4E159790`). Used only for UVs whose missing bit (`0x100 << s`) is set and whose waffle enable (`mapping+0x7C + 4*s` bit 0) is set. For each primitive: average the `verts` vertices' UV (sum divided by `verts`), take `ix = floor(avgU)`, `iy = floor(avgV)` (clamped to int32), subtract `ix`, `iy` from every vertex UV; if the mode's mirror bit is set, use `1 - frac`. Then every UV is transformed by the stratum rect (`{offU, offV, scaleU, scaleV}`, the waffle rect at `mapping+0x5C + 16*s`): `u = u*scaleU + offU`, `v = v*scaleV + offV`.

**FlushInternal(CHwVertexBuffer **out)** `0x7FF4E0BB740` / `0x7FF4E159ABC`. If `builder+0x08` (pipeline) is set: `hr = pipeline->vtbl[+0x10](pipeline, vb)`; on failure `DoStackCapture(hr, 2186)` and return; then clear it. Then `EndBuilding(0)` (vtable +0x70; error 2190). Then if the index array is present (`+0x48 != 0`): `RenderPrecomputedIndexedTriangles(count=+0x40, src=+0x38, indexCount=+0x50, indices=+0x48)` (errors 2199); else `vb->DrawPrimitive(device)` via `vb->vtbl[+8](vb, device)` (error 2203). Then if `out != 0`: `if (!flushed) *out = vb`; else (out == 0): `flushed = 1`, zero the vb counters, `vb+0x28 = builder`, and clear the index fields (+0x38..+0x50).

**RenderSmallPrecomputedTriangles** (OpenDWM). A mesh of at most `c_cMaxSmallVertices` vertices (16 KB of them) and twice as many
indices (a window's frame has 440 and 660) is expanded into a triangle list and drawn without indices: the same triangles in the
same order, from the vertex buffer alone. The indexed path maps two buffers, and mapping the index buffer took a kernel lock for each
draw in VMware's driver, 12% of the DWM's processor time while a window moved. Larger meshes go on to:

**RenderPrecomputedIndexedTriangles(count, src, indexCount, indices)** `0x7FF4E0D45A0` (V2) / `0x7FF4E159EB0` (V8). Uses the device's dynamic buffers: `vbuf = dev+0x14B0` (`CHwD3DVertexBuffer`), `ibuf = dev+0x14A8` (`CHwD3DIndexBuffer`).
1. `CHwD3DVertexBuffer::Lock(vbuf, count, 0x20, &p, &firstVertex)` (line 990; V8 stride 0x50).
2. `CHwD3DIndexBuffer::Lock(ibuf, indexCount, &pIdx, &firstIndex)` (line 0x3E5; on failure unlock the vb).
3. `TransferAndExpandVerticesGeneral(count, src, p)` (the staging-to-final transform above).
4. `CHwVertexBuffer::Builder::TransferUIntIndicesAsWords(indices, pIdx, indexCount)`.
5. Unlock both.
6. If `rsm+0xD0` (cached vertex buffer) != `vbuf+0x68`, or the cached stride/offset differ: `rsm->ForceSetStreamSource(vbuf+0x68)`. The same check against `ibuf+0x68` and `rsm+0xE0` gives `ForceSetIndices`.
7. `dev->DrawIndexedTriangleList(firstVertex, firstIndex, indexCount/3)` (error 1033).

**TransferUIntIndicesAsWords(uint const *in, ushort *out, uint n)** (`CHwVertexBuffer::Builder`, `0x7FF4E0D4720`). Copies `n` 32-bit indices to 16-bit. If `out` is 4-byte-misaligned (`out & 2`), one index is copied first. Then pairs of indices are packed into one dword (`lo | (hi << 16)`), and a trailing odd index is written as a word.

**DrawPrimitive(device)** `0x7FF4E159370` / `0x7FF4E1599E0`. If `+0x48 != 0`: `RenderPrecomputedIndexedTriangles` (error 1068). Else `vb->vtbl[+8](vb, dev)` (error 1075).

**PrepareStratumSlow(float a2, float a3, ...)** `0x7FF4E159438` (V2) / `0x7FF4E159BC0` (V8). Emits the "outside bounds" strata when the new y coordinate moves past the stored clip rect: uses `+0x100..+0x10F` (clip rect ints) and the running `+0x110..+0x118` state. Emits six-vertex strip pieces (for V2 with `count+6`, errors 1908, 1867, 0x10E). (The full stratum algorithm is not fully reconstructed here: open question 6.)

### Builder: `ExpandVerticesFast` tables and the factory: see above.

## Factory
The `CHwVertexBuffer::Builder::Create` factory that picks V2 or V8, and `TransferUIntIndicesAsWords`, are documented in `CHwVertexBuffer.md`.

## Constants
- `g_fTranslucent_Draw_Scale` = `0.5f` (`0x7FF4E18CF58`), used as the half-pixel offset in `AddLineAsTriangleStrip`.
- `0x7F7FFFFF` = FLT_MAX, `0xFF7FFFFF` = -FLT_MAX (ctor sentinels).
- `0x3F000000` = 0.5f (default z), `0x3F800000` = 1.0f (alpha of parallelograms).
- `1056964608` = 0x3F000000 (0.5f) as written in `FinalizeMappings`.
- `6291456.25` = 1.5 * 2^22, the rounding trick for the premultiply path (line 1089).
- `0xFF00FF00` / `0x00FF00FF` masks: the R/B channel swap used when converting the packed colour.
- `E_FAIL` 0x80004005 (factory), `E_OUTOFMEMORY` 0x8007000E (builder allocation).
- DoStackCapture line numbers (V2 builder): 357, 389, 403 (`DrawPrimitive`); 214, 226 (`AddLine`); 0x10E, 0x133, 0x15A, 0x623 (strip/triangle growth); 0xA9 (`AddTriangle` error); 404, 420, 431 (factory); 0x337 (alloc); 0x46A, 0x456, 0x486 (mapping setters); 622/623 (mapping `SetTextureMapping` argument checks); 1515, 1523, 1646, 1647, 1657 (waffle and `AddParallelogram`); 1867, 1908 (`PrepareStratumSlow`); 1033, 1068, 1075 (draw); 2186, 2190, 2199, 2203 (`FlushInternal`); 0x7F0 (`EndBuilding`); 990, 0x3E5 (locks).

## Relationships
- `CD3DDeviceLevel1` (owner; holds the two vertex buffers at +0x1368 and +0x1408, the dynamic buffers at +0x14A8 and +0x14B0, the render-state manager at +0x0F98, input layouts at +0xB70..+0xB88, and provides `DrawPrimitiveUP`, `DrawIndexedTriangleList`).
- `CHwRenderStateManager` (`ForceSetInputLayout`, `ForceSetStreamSource`, `ForceSetIndices`).
- `CHwD3DVertexBuffer`, `CHwD3DIndexBuffer` (locking the dynamic buffers).
- `CHwPipeline` (owner of the builder; its vtable +0x10 receives the finished buffer). Group 6.
- `CHwConstantColorSource` (`SetConstantMapping` calls its vtable slot 12, `+0x60`).
- `CHwTVertexMappings<T>` (the mapping at builder+0x54).
- `TriangleWaffler<PointXYA>` and `ITriangleSink`/`ILineSink` (waffle chain; not reconstructed here).
- `CHwSurfaceRenderTargetSharedData::InitStateObjects` (creates the input layouts; not in this group).
- `CHw3DGeometryRenderer` and `CBlurEffect`/`CD3DGlyphRunPainter` (use the device input-layout slots).

## Open questions
1. **Object layout of CHwTVertexBuffer.** The sizes of the V2/V8 objects (0xA0 apart) are inferred from the device offsets, and the fields at +0x08..+0x1F and +0x24..+0x2F are not referenced in this class. Check against `CD3DDeviceLevel1::Init`'s construction code.
2. **AddLineAsTriangleStrip is horizontal-only?** (`0x7FF4E158F90`, `0x7FF4E1591FC`). Only `a.y` is used for all six Y values; `b.y` is never read. Either the caller guarantees `a.y == b.y` (horizontal run) or the decompilation dropped the `b.y` use; check `.asm` lines near the `*(v11+100)` stores.
3. **Diffuse slot for XY-only parallelograms.** For `src == 1` the staging `+0x0C` is `1.0f` (bits `0x3F800000`), and the V8 fast path `<65282,0>` does not overwrite it. The diffuse slot then reads as bytes `00 00 80 3F`. Check whether the vertex shader ignores TEXCOORD0 in that case (it probably uses the constant colour, see `CHwConstantColorSource`).
4. **Template argument B of `ExpandVerticesFast`.** Column 1 (`format & 8`) uses B = 8 in some rows and 0 in others, with identical bodies (`<256,8>` and `<258,8>` appear in both columns). Address pairs: `<264,0>` `0x7FF4E15A51C` (V2), `<264,8>` `0x7FF4E15A83C` (V2), `<266,0>` `0x7FF4E0D83C4`, `<266,8>` `0x7FF4E15A9C4`. Confirm what B changes (guess: whether the diffuse slot is written from the constant or from the mapping).
5. **V2 `ExpandVerticesFast<65282,0>` at `0x7FF4E15A36C`** writes eight UV pairs in a 32-byte stride (the V2 struct has two). Verify the store offsets; it may be dead code (only the V8 instance is reached through `SetupConverter` for `src == 1`).
6. **PrepareStratumSlow** (`0x7FF4E159438`, `0x7FF4E159BC0`). The stratum state machine (`+0x110..+0x118`, the clip rect `+0x100`) is only partly reconstructed. Work out what a stratum is (outside-bounds strips that keep geometry inside the clip rect) and the exact six-vertex layout of each emitted strip.
7. **TriangleWaffler chain.** `BuildWafflePipeline<TriangleWaffler<PointXYA>>` (`0x7FF4E15B434` V2, `0x7FF4E15B62C` V8) builds one sink object per stratum (`TriangleWaffler` vtable, 0x20 bytes each in the stack); the sink types and their vtables are not documented here.
8. **Mirror semantics.** Bits 1 and 2 of the waffle mode select U and V mirroring of odd tiles in `ViewportToPackedCoordinates` (verified); check the intended meaning against the waffler's coverage output.
9. **`ExpandVerticesGeneral`** (`0x7FF4E158C24` V2, `0x7FF4E158164` V8) was not read in full; the in-place version is assumed to match `TransferAndExpandVerticesGeneral`.
10. **Demangled name of `TransferAndExpandVerticesGeneral`** ends in `bool`, but the 4th argument is a destination pointer (`dst`). Document as a pointer in `/src`.
11. **`builder+0x08` pipeline vtable slot +0x10** (`FlushInternal`). Identify the method on `CHwPipeline` (group 6) and record its signature in the pipeline doc.
12. **Slot +0x78 of the Builder vtable** is `CBitmapOfDeviceBitmaps::SourceState` in the V8 table (folded identical body). Confirm the Builder never calls it.
13. **Position transform on the fast path.** `ExpandVerticesFast<A,B>` reads the staged `x, y` directly and never applies the position transform (`builder+0x68`). Only `TransferAndExpandVerticesGeneral` applies it. Either the caller only uses the fast table when the transform is identity, or the transform is applied earlier. Verify in the pipeline (group 6, `CHwPipelineBuilder`) which path can carry a non-identity transform.

## Re-implementation (layer 7a)
`src/CHwTVertexBuffer.h/.cpp` · tests: Device_VertexBuilderDraws; Diff_VertexBuilderV2 / V8 (an original-made builder and ours, 5,000 random scenarios with constant colours, texture stages, waffling and outside bounds: identical vertices and fields).

The field comments and `static_assert`s in `src/CHwTVertexBuffer.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- Builder layout (V2 / V8): +0x08 pipeline, +0x10 device, +0x18 viewport top (the RSM viewport's Y, not the clip bottom), +0x1C mvfIn, +0x20 mvfGenerated, +0x24 the anti-alias scale location; +0x28 the vertex buffer, +0x30 the expansion member pointer, +0x38..+0x50 the precomputed indexed batch, +0x54 `CHwTVertexMappings` (0x88 / 0x190), `m_vStatic` +0xDC / +0x1E4, flags +0xFC..+0xFE / +0x234..+0x236, the outside bounds +0x100 / +0x238, the stratum floats after them. Sizes 0x120 / 0x258.
- The fast expansions are indexed `[(aa & 8) + Z + 2*Diffuse + 4*UV1]` (`sc_pfnExpandVerticesTable`); `<Z|UV8, 0>` is chosen for XY-only (or AA-diffuse) input. Coverage scaling uses the `(float)((double)(a*256) + 6291456.25)` bit trick; coverage 0 and 1 are recognised by integer compares. The fast and general expansions take UVs from the staged position; `TransferAndExpandVerticesGeneral` from the transformed one.
- `AddParallelogram` unwaffled writes six strip vertices `[p0, p0, p1, p3, p2, p2]` with coverage 1.0; waffled it sends the triangles (p0, p1, p3) and (p3, p1, p2) (not (p0,p1,p2),(p0,p2,p3)). `AddLine` compares with the viewport top (+0x18) + 1.
- `PrepareStratumSlow` (open question 6): the only caller is `EndBuildingOutside` (no trapezoid), so it emits the outside geometry (coverage 0) of the rows not yet covered down to the bounds' bottom; the trapezoid arguments are unused in the binary.
