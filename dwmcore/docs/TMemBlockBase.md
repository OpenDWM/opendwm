# TMemBlockBase<T> (with nested TMemBlock)

**Base:** none · **Template family:** `TMemBlockBase<T>` for T in {CScanner::CChain (96 B), CScanner::CVertex (80 B),
RobustIntersections::CLineSegmentIntersection (120 B), CTessellator::CVertexRef (24 B), COutline::CPreFigure (32 B)} ·
**Size:** 0x18 bytes (three words). **Source:** `export/classes/TMemBlockBase.c` (8 functions),
`TMemBlockBase__TMemBlock.c` (1 function, the block header ctor).

## Purpose
A **fixed-size element pool** with a free list, used for the scanner's and tessellator's many small objects (chains,
vertices, intersection records, vertex references, pre-figures). Elements are carved from **blocks** of about 4 KB
(4088 bytes including an 8-byte link), obtained from the process heap (`WPF::g_pProcessHeap`). Freed elements go on a
singly linked free list and are reused before a new block is taken. Nothing is returned to the heap until the pool is
destroyed, and the pool never shrinks while in use.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `void*` | m_blocks | head of the block chain. Each block's first QWORD is the link to the next block (the `TMemBlock` header). |
| +0x08 | `DWORD` | m_remaining | elements still unused in the current (head) block, counted down |
| +0x10 | `void*` | m_freeList | head of the free list. A free element's first QWORD is the next free element. |

Element capacity per block: `n = 4096 / elementSize` (integer division): 34 for 120-byte intersections, 42 for 96-byte
chains, 51 for 80-byte vertices, 170 for 24-byte vertex refs, 128 for 32-byte pre-figures. The block is `8 + n * size`
bytes (4088, 4040, 4088, 4088, 4104 respectively, read from the `Allocate` instances).
Elements are carved from the **end** of the block: element `k` (after `m_remaining` is decremented to `k`) lies at
`block + 8 + k * elementSize`.

## Methods
- `TMemBlockBase<T>()` (ctor, e.g. `0x7FF4E0D0BEC` for CChain): `m_blocks = 0; m_remaining = 0; m_freeList = 0`.
- `Allocate(T **out)` returns HRESULT (per instance; e.g. `0x7FF4E0D0850` for CChain, `0x7FF4E0D07B4` for CVertex, `0x7FF4E0D04E0` for
  CLineSegmentIntersection, `0x7FF4E0D15F4` for CVertexRef, `0x7FF4E0D24B0` for CPreFigure):
  ```c
  if (m_freeList) { p = m_freeList; m_freeList = *p; }        // pop
  else {
      if (m_remaining == 0) {                                  // head block exhausted: take a new one
          blk = g_pProcessHeap->Alloc(blockSize);              // vt+0x08
          if (!blk) return E_OUTOFMEMORY (line 0xF5 = 245);
          *blk = m_blocks; m_blocks = blk;                     // link into the chain
          m_remaining = n;                                     // 34 / 42 / 51 / 170 / 128
      }
      p = (char*)m_blocks + 8 + elementSize * (--m_remaining); // carve the next element
  }
  *out = p;  return 0;
  ```
  For CLineSegmentIntersection the caller then runs its constructor (`CLineSegmentIntersection::Initialize`); for chains
  `CChain::Initialize`.
- `Free(T *p)` (e.g. `0x7FF4E0D04CC` for CVertex, inline in the others): `*p = m_freeList; m_freeList = p`. Returns the old head.
  Nothing is destructed; callers reset the element as needed.
- `~TMemBlockBase()` (e.g. `0x7FF4E0CE8BC`): walks the block chain, unlinking and freeing each block with the process
  heap's free (`vt+0x20`). The free list is discarded with the blocks.
- `TMemBlock::TMemBlock(void *blk)` returns `blk`: the block header is only the link QWORD, so the constructor is empty.

## Notes
- Elements are not zeroed when reused; each allocation path initialises the object.
- The allocator does not check the element count against any maximum here; the `CVertexPool` limit (65534 vertices,
  CScanner.md) is enforced by the pool user.
- The same template code is instantiated for every T; the decompiled names differ only by the type argument.

## Relationships
- Owned by: `CScanner` (chains, intersections, vertices via CVertexPool/CChainPool/CIntersectionPool; CScanner.md),
  `CTessellator` (CVertexRefPool, CTessellator.md), `COutline` (CPreFigurePool, COutline.md), `CChainList`.
- Process heap: `WPF::g_pProcessHeap` (WPF.md).

## Open questions
None (the counts are read from each instance's `Allocate`; `m_remaining` is a DWORD).
