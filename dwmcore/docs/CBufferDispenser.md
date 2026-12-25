# CBufferDispenser

**Base:** none · **Size:** 0x20 bytes: base (+0x00), bump pointer (+0x08), bytes remaining (+0x10), live count (+0x18, DWORD).
**Source:** `export/classes/CBufferDispenser.c` (7 functions: Allocate 0x7FF4E0C0290, AllocateFromBuffer 0x7FF4E0C02E0,
FreeInternal 0x7FF4E0C0490, FreeFromBuffer 0x7FF4E0C04B4, constructor 0x7FF4E0C0B1C, AllocateFromHeap 0x7FF4E172590,
FreeFromHeap 0x7FF4E1725CC).

## Purpose
A bump allocator for short-lived objects over a caller-supplied buffer (typically on the stack or in a per-frame buffer),
falling back to the process heap when the buffer is full. The fill-tessellator objects (0x18 bytes each, allocated by
CShapeBase::SetupFillTessellator) come from one of these per draw.

## Layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | uint64 | m_base | start of the 8-byte-aligned buffer |
| +0x08 | uint64 | m_bump | next free address |
| +0x10 | uint64 | m_remaining | bytes left in the buffer |
| +0x18 | DWORD | m_live | number of live buffer allocations |

## Allocation record
Every allocation has an 8-byte header immediately before the returned, 8-byte-aligned pointer:
- buffer allocation: the header holds the dispenser pointer (low bit 0);
- heap allocation: the header holds the heap block pointer with bit 0 set.

## Methods
- CBufferDispenser(void *buf, uint64 size) (0x7FF4E0C0B1C): m_live = 0; m_base = m_bump = align8(buf);
  m_remaining = (buf + size) - m_base.
- Allocate(uint64 size, uint64 align, flags) (0x7FF4E0C0290): need = size + 8 (returns 0 if it wraps). If this is non-null
  and m_remaining >= need: AllocateFromBuffer(need); otherwise AllocateFromHeap(need). The binary uses 8-byte alignment only;
  align is not used.
- AllocateFromBuffer(need) (0x7FF4E0C02E0): result = align8(m_bump + 8); result[-8] = this; m_bump += need; m_remaining -= need;
  m_live++. Returns result.
- AllocateFromHeap(size) (0x7FF4E172590): h = g_pProcessHeap->Alloc(size) (vtable +0x08); if non-null:
  result = align8(h + 8), result[-8] = h | 1. Returns result (0 on failure).
- FreeInternal(void *p) (0x7FF4E0C0490): reads the header at p - 8. If bit 0 is set: FreeFromHeap (frees header & ~1 through the
  process heap, vtable +0x20). Otherwise FreeFromBuffer(dispenser, header).
- FreeFromBuffer(hdr) (0x7FF4E0C04B4): m_live--; if it was 1 (last live allocation): m_bump = m_base and
  m_remaining += (old bump - base), so the whole buffer is reclaimed at once.

## Notes
- Individual frees do not reclaim space; space comes back only when the live count reaches zero.
- Alignment beyond the 8-byte rounding is not checked (buffers are 8-aligned here).

## Relationships
- CShapeBase::SetupFillTessellator (CShapeBase.md) allocates the fill tessellators from here.
- WPF::g_pProcessHeap (WPF.md) for the fallback.

## Open questions
1. The Allocate signature (size, align, flags) suggests a general alignment API; the binary only implements 8-byte alignment.
   Confirm that every caller in this export passes 8 (for example CShapeBase's three calls).
