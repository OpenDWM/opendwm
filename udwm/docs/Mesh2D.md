# Mesh2D

**Base:** none (value type, no vtable) · **Implements:** none · **Size:** at least 0x84 bytes (4 DynArrays at +0x00..+0x7F plus the float at +0x80); the allocation size is not visible in this file (see Open questions).
**Source:** `../shared/dll/udwm/export/classes/Mesh2D.c` (1 function: `Mesh2D::Reset`)

## Purpose
`Mesh2D` is the CPU-side accumulator for a 2D triangle mesh that udwm builds before sending it to dwmcore: positions, per-vertex attribute records, a per-vertex DWORD list and an index list. It is not heap-allocated by itself. Owners (`CMeshImage`, `CMeshButton`, `CMesh2DVisual` update paths) keep it on the stack or inside their own object and pass it by reference (`struct Mesh2D &`) to `AppendMesh`, `AppendMeshRect`, `AppendMeshNineGrid`. `Reset` empties it and frees its buffers so the next frame starts clean. The mesh is then written to a dwmcore resource (`CMeshImage::EnsureMeshResource`, `CMesh2DVisual::UpdateMesh`).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `DynArrayImpl<0>` (0x20) | positions | element size 12 (`D2DVector3`, x/y/z floats); count at +0x18 |
| +0x20 | `DynArrayImpl<0>` (0x20) | texcoords | element size 16 per vertex: a `{double u, double v}` pair in source texels (4 per quad, `CMeshImage::AppendMeshRect`); the UV block that `CMeshImage` streams as "UVs (16 B)" under opcode 128; count at +0x38 |
| +0x40 | `DynArrayImpl<0>` (0x20) | **indices** | element size 4; count at +0x58. `AppendMeshRect` appends 6 per quad: `firstVertex + {1,0,3,3,2,1}` (table `unk_7FF72FE33A0`), one `AddMultipleAndSet(…, 1, …)` at a time. `CMeshImage::Validate` grows it by the **index** count |
| +0x60 | `DynArrayImpl<0>` (0x20) | **per-vertex colours** | element size 4 (premultiplied ARGB, e.g. `CMeshImage+0x44` = `alpha·0x01010101`); 4 per quad (`AddMultiple(+0x60, 4, 4, …)`). `CMeshImage::Validate` grows it by the **vertex** count |
| +0x80 | `float` | m_z | the z of every position `AppendMeshRect` writes (`D2DVector3.z`); `0.5f` (`0x3F000000`) after `Reset` |
| +0x88 | `const RECT*` | m_pClip | clip rectangle in visual coordinates applied by `CMeshImage::AppendMeshRect`: `CMeshImage::Validate` sets it to `&image->m_marginClip` (+0x88) when `image->m_fHasMarginClip` (+0x98) is set, else NULL (not touched by `Reset`). Found while re-implementing (layer 3); earlier read as a colour override |

Each `DynArrayImpl` occupies exactly 0x20 bytes (see `DynArrayImpl.md`): data pointer @+0, inline pointer @+8, inline cap @+0x10, capacity @+0x14, count @+0x18. Mesh2D relies on this stride.

Evidence for the layout: `Mesh2D::Reset` writes the counts at +0x18, +0x38, +0x58, +0x78 (`*((_DWORD*)this + 6/14/22/30)`) and the `0.5f` at +0x80 (`*((_DWORD*)this + 32)`); `CMeshImage` declares four consecutive `void *[3]+int` locals (`v28`, `v30`, `v32`, `v34`, 0x20 apart) that it passes to `Mesh2D::Reset` and to `DynArrayImpl::Grow` with element sizes 12, 16, 4, 4.

## Vtable
None.

## Methods

### `void Mesh2D::Reset(void)` — 0x7FF72FA84A8
```c
this->arrays[0].count = 0;            // +0x18
DynArrayImpl::ShrinkToSize(&this->arrays[0], 12);     // +0x00, element size 12
this->arrays[1].count = 0;            // +0x38
DynArrayImpl::ShrinkToSize(&this->arrays[1], 16);     // +0x20, element size 16
this->arrays[2].count = 0;            // +0x58
DynArrayImpl::ShrinkToSize(&this->arrays[2], 4);      // +0x40, element size 4
this->arrays[3].count = 0;            // +0x78
DynArrayImpl::ShrinkToSize(&this->arrays[3], 4);      // +0x60, element size 4
*(float*)((char*)this + 0x80) = 0.5f; // 1056964608 = 0x3F000000
```
Effect: every array is emptied and, because the count is zero, `ShrinkToSize` frees its heap block and returns the array to its inline (NULL) state. So `Reset` releases all of the mesh's memory, not just the elements. The 0.5f default is written last.

## Constants, strings, registry values, messages
- `0x3F000000` (0.5f) default at +0x80.
- Element sizes 12, 16, 4, 4 are the strides passed to `ShrinkToSize` and to the `AppendMesh*` functions.
- No strings, no HRESULTs in this file.

## Relationships
- **Writers:** `CMeshImage::AppendMesh` (`CMeshImage.c:311`, virtual slot +0x10 of the CMeshImage vtable), `CMeshImage::AppendMeshRect` (`CMeshImage.c:443`, `0x7FF72FA8614`), `CMeshImage::AppendMeshNineGrid` (virtual slot +0x18, `0x7FF72FA8A78`), `CMeshButton::AppendMesh` (`CMeshButton.c:26`, `0x7FF72FA9554`), and the `CMeshImage` update path that calls `Mesh2D::Reset` (`CMeshImage.c:91`).
- **Readers:** the mesh-building function in `CMeshImage.c` that calls `Reset` (around lines 60-200: it grows the four arrays, then uploads them) and `CMesh2DVisual::UpdateMesh` (`CMesh2DVisual.c:289`); the `CTopLevelMesh2DVisual` override is in its own file. Those files document the upload.
- **Dependencies:** `DynArrayImpl<0>` (`ShrinkToSize`, `AddMultiple`, `AddMultipleAndSet`, `Grow`), `WPF::g_pProcessHeap` (indirect, through DynArrays).

## Re-implementation notes
- Keep the four arrays at +0x00, +0x20, +0x40, +0x60 with the element sizes 12, 16, 4, 4, and the float at +0x80. `static_assert(offsetof(Mesh2D, defaultValue) == 0x80)`.
- `Reset` must free memory (via `ShrinkToSize` with count 0), not only clear counts. Clearing counts alone would keep the allocations.
- Do not reorder the `Reset` steps: it sets the counts before each `ShrinkToSize` (the ShrinkToSize result depends on `count`).
- The struct is copied by reference only. Do not add copy semantics that would double-free the DynArray buffers (the original has no copy constructor; the DynArray dtor frees heap data and nothing else).

## Open questions
None open.

Resolved:
- ~~`sizeof(Mesh2D)`~~ resolved: **0x90**. In `CMeshImage::Validate` the local spans `rsp+0x50..rsp+0xDF`: four DynArrays at +0x00/+0x20/+0x40/+0x60, the float at +0x80, and a pointer at +0x88 (`v36`).
- ~~Array meanings~~ resolved: +0x20 texcoords (16 B/vertex), +0x40 indices, +0x60 per-vertex colours. The earlier draft had +0x40 and +0x60 swapped.
- ~~Meaning of the float at +0x80~~ resolved: it is the z written into every position by `AppendMeshRect`.
