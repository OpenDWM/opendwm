# CBitRecord
**Base:** none · **Implements:** none · **Size:** 0x20 bytes (fields +0x00..+0x1C; the bit buffer is a separate heap block)
**Source:** export/classes/CBitRecord.c (5 functions)

## Purpose
A **sliding window of boolean samples** stored one bit each in a packed DWORD buffer, with a running count of the set bits. It is the 1-bit counterpart of `CRecord<unsigned int>` (`CRecord.md`): `RecordSample(bool)` writes the next bit (overwriting the oldest once the window is full) and keeps the number of ones up to date. Used for cheap frame statistics (for example, "fraction of frames that missed the deadline" over the last N frames); the owner is outside this group.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `UINT` | m_word | index of the current 32-bit word in the buffer |
| +0x04 | `UINT` | m_mask | current bit mask inside `m_word` (1, 2, 4 …, 0x80000000); reset to 1 |
| +0x08 | `UINT` | m_ones | number of set bits in the window |
| +0x0C | `UINT` | m_nBits | window size in samples (`*a2` of `Initialize`, 1..0x800) |
| +0x10 | `UINT` | m_nWords | `ceil(m_nBits / 32)` (`(n + 31) >> 5`) |
| +0x14 | `UINT` | m_samples | number of samples recorded so far, saturating at `m_nBits` |
| +0x18 | `UINT*` | m_bits | the packed bit buffer: `m_nWords` DWORDs (`WPF::HrMalloc(0, 4, m_nWords, &buf)`) |

## Methods
### 0x7FF4E0B46A4 `HRESULT RecordSample(bool bit)`
```
if (!m_bits) { hr = E_FAIL (0x80004005); DoStackCapture(hr, 168 (0xA8)); return hr }
old = (m_bits[m_word] & m_mask) != 0
if (bit != old) {
    if (bit) { m_bits[m_word] |= m_mask; m_ones++ }
    else     { m_bits[m_word] &= ~m_mask; m_ones-- }
}
m_mask <<= 1
if (m_mask == 0) { m_mask = 1; m_word = (m_word + 1) % m_nWords }      // wrap to the next word
m_samples = min(m_samples + 1, m_nBits)
return S_OK
```
The ring position is the pair (`m_word`, `m_mask`), i.e. the bit index `m_word*32 + log2(m_mask)`. Note that the window is the whole bit buffer (`m_nWords*32` bits), while `m_nBits` only caps the sample count; the bits beyond `m_nBits` in the last word are written too (the decompile does not mask them), so the effective window is `m_nBits` only when `m_nBits` is a multiple of 32. (Open question 1.)

### 0x7FF4E0E37E0 `HRESULT Reset(void)`
`m_samples = 0`; if the buffer exists: `m_ones = 0`, zero the buffer (`4*m_nWords` bytes), `m_word = 0`, `m_mask = 1`. Without a buffer returns `E_FAIL` with `DoStackCapture` 123 (0x7B).

### 0x7FF4E0E3A58 `HRESULT Initialize(UINT const *pBits)`
```
n = *pBits
if (n == 0 || n > 0x800) -> E_INVALIDARG (0x80070057), DoStackCapture 69 (0x45)
if (n != m_nBitsCurrent) { GpFree(m_bits); m_bits = NULL }     // re-size only when the size changes
m_nBits = n
m_nWords = (n + 31) >> 5              // (overflow check; 85 = 0x55, 89 = 0x59)
m_bits = WPF::HrMalloc(0, 4, m_nWords, ...)                    // DoStackCapture 96 (0x60) on failure
```
(The decompile keeps the old buffer when the size matches; the ring state is reset by `Reset`, which the caller calls after `Initialize`.)

## Constants
- Maximum window `0x800` samples (64 words).
- `DoStackCapture` lines: 69 (0x45, bad size), 85 (0x55, count overflow), 89 (0x59, byte-size overflow), 96 (0x60, buffer allocation), 123 (0x7B, Reset), 168 (0xA8, RecordSample).
- `E_FAIL` `0x80004005`, `E_INVALIDARG` `0x80070057`, `E_OUTOFMEMORY` on allocation failure.

## Relationships
- Sibling of `CRecord<unsigned int>` (`CRecord.md`).
- Uses `WPF::HrMalloc`, `GpFree`, `DoStackCapture`.

## Open questions
1. The window size vs. bit buffer size: `RecordSample` does not mask the bits past `m_nBits` in the last word, and `m_ones` counts all written bits. Check the caller's expectations (it may rely on `m_nBits` being a multiple of 32).
2. The destructor path was not read in full (it is the buffer release); the `Initialize` error-path ordering is as decompiled.
