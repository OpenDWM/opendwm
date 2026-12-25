# CHwShaderCache

**Base:** `CMILRefCountBase` (vtable `CHwShaderCache::vftable` at `0x7FF4E175CB8`) · **Implements:** `CMILRefCountBase` · **Size:** 56 bytes (0x38, `WPF::g_pProcessHeap->Alloc(56)` in `Create`)
**Source:** `export/classes/CHwShaderCache.c` (6 functions, 218 lines)

## Purpose
`CHwShaderCache` maps a **pipeline description** (the list of its colour-source items, plus a vertex-type key) to the **`CHwPipelineShader`** that draws it. It is a small trie: four roots (one per vertex-type key 0..3), and one level per pipeline item, so a lookup walks the items of the pipeline and arrives at a leaf that holds the shader. A miss creates the nodes on the way and asks `CHwSurfaceRenderTargetSharedData::DerivePipelineShader` (group 5) to build the shader from the precompiled tables, then stores it in the leaf. The cache lives in the render-target shared data (one per device) and is found through `GetHwShaderCache`.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | | `CHwShaderCache::vftable` (`0x7FF4E175CB8`) |
| +0x08..+0x0F | `CMILRefCountBase` | base | refcount at +0x08 |
| +0x10 | `CD3DDeviceLevel1*` | m_device | the constructor argument. `GetHwShader` passes `device+0x18` (the shared data) to `DerivePipelineShader` |
| +0x18 | `CHwShaderCacheNode*` | m_root[0] | roots for vertex-type key 0 |
| +0x20 | `CHwShaderCacheNode*` | m_root[1] | key 1 |
| +0x28 | `CHwShaderCacheNode*` | m_root[2] | key 2 |
| +0x30 | `CHwShaderCacheNode*` | m_root[3] | key 3 |

## Vtable
`CHwShaderCache::vftable`: `CMILRefCountBase` slots (AddRef, Release, deleting dtor). No other virtuals.

## Methods

### CHwShaderCache(CD3DDeviceLevel1 *dev) `0x7FF4E10501C`
`CMILRefCountBase()`; sets the vptr; `m_root[0..3] = 0`; `m_device = dev`.

### Create(CD3DDeviceLevel1 *dev, CHwShaderCache **out) `0x7FF4E105538`
Allocates 56 bytes (line 0xA0 = 160 on `E_OUTOFMEMORY`), constructs, `Init()` (line 0xA4 = 164 on failure). On success `*out` is the cache.

### Init() `0x7FF4E1055C4`
Creates the four root nodes: for each `m_root[k]`, a `CHwShaderCacheNode` built from a default item (`{-1, -1}` key: the pipeline's "no items" root). On allocation failure `E_OUTOFMEMORY` (line 0x161 = 353).

### GetHwShader(CHwShaderCache *c, const ShaderPipelineItem *items, uint count, uint vertexKey, CHwPipelineShader **out) `0x7FF4E0C0784`
1. `*out = 0`.
2. `LocateNode(c, items, count, vertexKey, &leaf)` (line 216 on failure, `DoStackCapture(hr, 216)` → `0xD8`).
3. If the leaf holds a shader (its `+0x58` field): `*out = shader` (AddRef'd by the copy).
4. Else if the leaf holds a cached failure (its `+0x60` HRESULT, see open question 1): return it (`DoStackCapture(hr, 258)` = 0x102).
5. Else: `DerivePipelineShader(device+0x18, items, count, vertexKey, &shader)`; on success store it in the leaf (`+0x58`, AddRef) and return it; on failure store the HRESULT in the leaf (`+0x60`) and `DoStackCapture(hr, 241)`.

### LocateNode(CHwShaderCache *c, const ShaderPipelineItem *items, uint count, int vertexKey, CHwShaderCacheNode **leaf) `0x7FF4E0C0848`
Starts at `m_root[vertexKey]`. For each of the `count` items (56-byte records) in order: `GetChildNode(node, &items[k], &node)`; on failure `DoStackCapture(hr, 397)` (0x18D). Returns the last node in `*leaf`. (With `count == 0` the root itself is the leaf.)

## Constants
- Vertex key range 0..3 (the four roots, the same index as the vertex-type table).
- DoStackCapture lines: 160, 164, 216, 241, 258, 353, 397.

## Relationships
- Owned by the shared render-target data (`CHwSurfaceRenderTargetSharedData::GetHwShaderCache`, group 5); used by `CHwShaderPipeline::RealizeColorSources` (`CHwShaderPipeline.md`).
- Nodes: `CHwShaderCacheNode` (`CHwShaderCacheNode.md`). Results: `CHwPipelineShader` (`CHwPipelineShader.md`). Factory: `CHwSurfaceRenderTargetSharedData::DerivePipelineShader`.

## Open questions
1. The decompiled `GetHwShader` reads and writes `MEMORY[0x58]` and `MEMORY[0x60]`; these are the leaf node's `+0x58` (cached shader, `CHwPipelineShader*`) and `+0x60` (cached HRESULT) fields as relative to the leaf node (the decompiler lost the base pointer). Confirm on the asm of `0x7FF4E0C0784`.
2. Whether a cached failure is ever cleared (the code never resets `+0x60`); a device reset would keep returning the old error until the cache is destroyed. Check the callers (`CHwSurfaceRenderTargetSharedData`) for a reset path.

## Re-implementation (layer 7b)
`src/CHwShaderCache.h/.cpp`.

- 0x38 bytes: a tree root per vertex type. `GetHwShader` walks the item list through `CHwShaderCacheNode` children keyed by the whole `HwPipelineItem` and builds the shader with `DerivePipelineShader` on a miss; a build failure is cached in the node (`m_hrBuild`).

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.
