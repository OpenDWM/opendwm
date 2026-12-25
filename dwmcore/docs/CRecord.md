# CRecord
**Base:** none (template `CRecord<T>`; the only instance in the binary is `CRecord<unsigned int>`) · **Implements:** none · **Size:** 0x30 bytes (guess: four DWORDs + `DynArrayImpl<0>` (0x20) would be 0x30 + pad; check the containing object's allocation)
**Source:** export/classes/CRecord.c (5 functions, all `CRecord<unsigned int>`)

## Purpose
A fixed-capacity ring buffer of `UINT` samples with a running sum, used to keep a sliding window of measurements (the average is `sum / count`). `RecordSample` overwrites the oldest sample when the window is full and keeps the sum exact by subtracting the overwritten value.

## Field layout (CRecord<unsigned int>)
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `UINT` | m_count | number of valid samples (<= capacity) |
| +0x04 | `UINT` | m_capacity | window size (set by `Initialize`) |
| +0x08 | `UINT` | m_next | index of the next slot to write (ring position) |
| +0x0C | `UINT` | m_sum | sum of the samples currently in the window (wraps on overflow, unsigned) |
| +0x10 | `DynArrayImpl<0>` (0x20 bytes) | m_samples | the sample array; data pointer at +0x10, inline/capacity/count fields per the common dyn-array header (see `CVisual.md`) |
| +0x28 | `UINT` | m_reserved | copy of `m_capacity` made by `Initialize` once the array has grown |

## Vtable
None.

## Methods
### 0x7FF4E101DA4 `CRecord<UINT>::CRecord(void)` (ctor)
`DynArrayImpl<0>(this+0x10, NULL, 0)`; `m_count = m_capacity = m_sum = 0`; `m_next = 0`.

### 0x7FF4E11A32C `CRecord<UINT>::~CRecord(void)`
`m_reserved = 0`; `DynArrayImpl<0>::ShrinkToSize(this+0x10, 4)`; `DynArrayImpl<1>::~DynArrayImpl<1>(this+0x10)`.

### 0x7FF4E0E42A4 `HRESULT CRecord<UINT>::Initialize(UINT capacity)`
```
m_capacity = capacity
hr = DynArrayImpl<0>::Grow(this+0x10, 4, capacity, 1)           // DoStackCapture 0x7E (126) on failure
if (hr >= 0) m_reserved = m_capacity
return hr
```

### 0x7FF4E1471CC `void CRecord<UINT>::Reset(void)`
`m_count = 0; m_next = 0; m_sum = 0`. (Keeps the array and capacity.)

### 0x7FF4E0D6E90 `HRESULT CRecord<UINT>::RecordSample(UINT sample)`
```
if (m_reserved < m_capacity) { DoStackCapture(0x80004005 (E_FAIL), 0xA6); return E_FAIL }   // line 166
if (m_count == m_capacity) m_sum -= samples[m_next]             // evict the oldest
samples[m_next] = sample
m_sum += sample
m_next = (m_next + 1) % m_capacity
if (m_count < m_capacity) m_count++
return S_OK
```
The decompile tests `m_count == m_capacity` as "window full"; it subtracts the overwritten value only in that case, and increments `m_count` up to capacity (the check `v6 < a1[1]` there). `m_reserved` (+0x28) is the grown size: the record refuses to run until `Initialize` has grown the array.

## Constants
- `0x80004005` (E_FAIL) when the array is not sized.
- `DoStackCapture` lines: 126 (0x7E, Initialize), 166 (0xA6, RecordSample).

## Relationships
- Used by a timing/statistics owner (the caller is outside this group; check the callers of `CRecord<unsigned int>::RecordSample` in the other classes' pseudocode to name the owner).
- Uses `DynArrayImpl<0>::Grow`, `DynArrayImpl<0>::ShrinkToSize`, `DynArrayImpl<1>::~DynArrayImpl` (dyn-array template, see `DynArrayImpl.md` when written).

## Open questions
1. Name of the owner of the record: find the callers of `RecordSample` (`0x7FF4E0D6E90`).
2. Size of the containing object is not known from this file.
