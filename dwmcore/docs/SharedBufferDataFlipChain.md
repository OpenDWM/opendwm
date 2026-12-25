# SharedBufferDataFlipChain

**Base:** none (plain data record) · **Implements:** none · **Size:** 0x60 bytes of header (`copy` moves 0x60 bytes) followed by a heap array of 88-byte entries (`SharedSurfaceEntry`) at +0x60 (the array pointer is at +0x60, see Field layout) · **Source:** export/classes/SharedBufferDataFlipChain.c (4 functions)

## Purpose
The **shared-memory record of a flip chain** that dwmcore writes for the DWM side (uDWM / dwm.exe) through a `CMrowWriter<SharedBufferDataFlipChain>` row (see `CFlipChain::WriteSharedDataToDwm`). It describes the flip chain's buffers: the token of the present, sizes and formats, the LUID and HMONITOR of the display the flip chain is on, the state flags, the timing reference, and one entry per buffer and display that has a shared surface. The DWM reads it back (`CMrowReader`) to know which DXGI shared handle to open for each buffer.

Lifetime: the record is a temporary on the stack in `WriteSharedDataToDwm`; `Copy` (the row writer's UpdateData) copies the header and, when the entry count fits, the entries into the row's storage; the entry array is process-heap memory released by the destructor.

## Field layout
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `DWORD` | m_token (a2 from `WriteSharedDataToDwm`, `this[108]` of CFlipChain) | the flip chain token id |
| +0x04 | `DWORD` | m_width (`this[1]`) | from the ctor argument 3 (`CFlipChain+0x28`-style width) `(guess)` |
| +0x08 | `DWORD` | m_height (`this[2]`) | ctor argument 4 `(guess)` |
| +0x0C | `DWORD` | m_bufferCount (`this[3]`) | ctor argument 5 (`CFlipChain::this[55]`-based count) `(guess)` |
| +0x10 | `DWORD` | m_format (`this[4]`) | ctor argument 6 (`DXGI_FORMAT`) |
| +0x18 | `ULARGE_INTEGER` | m_timestamp0 | ctor argument 7 (CFlipChain's 8-byte timestamp) |
| +0x20 | `ULARGE_INTEGER` | m_timestamp1 | ctor argument 8 |
| +0x28 | `QWORD` | m_present0 | ctor argument 9 (zero in the call from `WriteSharedDataToDwm`) |
| +0x30 | `QWORD` | m_present1 | ctor argument 10 (zero) |
| +0x38 | `QWORD` | m_pOwnerFlipChain (`this[7]`) | ctor argument 11: `CFlipChain *` (not dereferenced by the record) |
| +0x40 | `BYTE` | m_flags | bits: 0x01 = argument 12 (first flag), 0x02 = argument 13 (second flag); bits 2..7 cleared by the ctor (`& 0xFC`) |
| +0x44 | `LUID` | m_adapterLuid | ctor argument 14 |
| +0x4C | `HMONITOR` | m_monitor | ctor argument 15 (`(QWORD)`) |
| +0x58 | `QWORD` | m_entryCount/ (`this[22]`) | `Copy` reads the entry count at `Src+88` (`*(Src+22*4)`) |
| +0x60 | `void *` | m_pEntries | heap array of entries (`this[12]`); `Copy` reallocates it to `88 * count` bytes |

Argument mapping in `WriteSharedDataToDwm` (for the record's constructor): token (`CFlipChain+432`), `this[90]`, `this[55]`, `this[61]`, `this[66]`, `CFlipChain+376` (8-byte timestamp), zeros, the `CComposition+472` pointer, `CFlipChain` itself, the flags from `CFlipChain+856` bits 0 and 1, the LUID (+496) and the HMONITOR (+504). Names are `(guess)` where the call site does not say.

Entry (`SharedSurfaceEntry`, 88 bytes, `CFlipChain::AddSharedSurfaceEntry` builds them): one per buffer and display, holding the DXGI shared handle identity, the display and adapter, and the surface index (`SurfaceIndexFromDisplayIds`). Field layout of the entry is in `CFlipChain` (open question there).

## Methods

### 0x7FF4E112C30 `SharedBufferDataFlipChain(uint, uint, uint, uint, uint, ULARGE_INTEGER, ULARGE_INTEGER, UINT64, UINT64, void *, bool, bool, LUID, HMONITOR)` (the 15-argument constructor)
Stores the arguments into the fields above; `m_flags` bits 0 and 1 are set from the two bools (`| a12 | (2 * a13)`); `m_pEntries = NULL`, `m_entryCount = 0`.

### 0x7FF4E115828 `SharedBufferDataFlipChain()` (default)
`m_entryCount = 0`, `m_pEntries = NULL`.

### 0x7FF4E112E20 `~SharedBufferDataFlipChain()`
Frees `m_pEntries` through the process heap (`vtable +32 = Free`).

### 0x7FF4E112F38 `Copy(SharedBufferDataFlipChain const &src)`
`bytes = 88 * src.entryCount`. If `src.entryCount > this.entryCount` (capacity grow): `ProcessHeap->ReAlloc(&this.m_pEntries, bytes)` (error line 127 = 0x7F). Then `memcpy(this, src, 0x60)` (the header) and `memcpy(this.m_pEntries, src.m_pEntries, bytes)`.

## Constants
| Value | Meaning |
|---|---|
| 0x60 (96) | header size |
| 88 (0x58) | entry size |
| 0xFC (`& 0xFC`) | clears the two low flag bits before setting them |
| 127 (0x7F) | `Copy` stack-capture line |
| 0x754 (1876) | `WriteSharedDataToDwm` stack-capture line on the row writer's `UpdateData` failure (in CFlipChain) |

## Relationships
- Created by: `CFlipChain::WriteSharedDataToDwm` (0x7FF4E112CB4), once per update.
- Written by: `CMrowWriter<SharedBufferDataFlipChain>::UpdateData` (shared-memory row, other group).
- Read by: uDWM / dwm.exe through the row reader, which opens the DXGI shared handles for each entry.
- Entries come from `CFlipChain::AddSharedSurfaceEntry` / `CacheSharedHandle` (see CFlipChain).

## Open questions
1. Names of the header fields 0x04..0x38 (width, height, buffer count, format and the two timestamps): inferred from the call order in `WriteSharedDataToDwm` and from the CFlipChain fields; confirm against the DWM-side reader (uDWM `CFlipChain`-equivalent or dwm.exe) and against `CFlipChain::ReadSharedDataFromDwm` (which reads the other row).
2. The meaning of the two bits in `m_flags` (the two bool arguments): probably "is primary" and "is blocked" (CFlipChain `+856`); not confirmed.
3. The 88-byte entry layout (defined by `SharedSurfaceEntry`, see CFlipChain.md open question 6).

## Re-implementation (layer 10)

`src/SharedBufferDataFlipChain.{h,cpp}`: 0x68 bytes, with a `MrowRowTraits` specialization. Entries live in the process heap and grow with `Realloc`.
