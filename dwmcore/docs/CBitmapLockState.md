# CBitmapLockState
**Base:** none (embedded value type) · **Implements:** none · **Size:** 4 bytes (one `int` state word; embedded at `CBitmap+0xE0`, so the containing object reserves 4 bytes there)
**Source:** export/classes/CBitmapLockState.c (6 functions)

## Purpose
The reader/writer lock state of a bitmap, embedded in `CBitmap` (`+0xE0`, see `CBitmap.md`). It is a single interlocked `int`:
- `0`: free.
- `1 .. 0x7FFFFFFF`: number of read locks.
- `0x80000000` (bit 31): one write lock.

`CBitmap::HrLock` / `HrLockUnaligned` call `LockRead`/`LockWrite` before creating the `CBitmapLock`, and `CBitmap::Unlock` calls `UnlockRead`/`UnlockWrite` for the flags of the lock. `CheckNoLocks` is called by the bitmap destructor (an outstanding lock at destruction is a `WRONGSTATE` error that is returned, not asserted here).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | `int` | m_state | the state word above; interlocked |

## Vtable
None.

## Methods
### 0x7FF4E0DCAE8 `CBitmapLockState::CBitmapLockState(void)`
`m_state = 0`.

### 0x7FF4E0C5448 `HRESULT LockRead(void)`
```
loop {
    v = m_state & 0x7FFFFFFF                 // strips the write bit: a writer makes v = 0 (or the count)
    if (v + 1 < 0) break                     // count would overflow 0x7FFFFFFF
    if (CAS(&m_state, v + 1, v) == v) return S_OK
}
DoStackCapture(0x88982F0D, 0x50A)            // line 1290; WIC/MIL "too many readers" error (name not verified)
return 0x88982F0D
```
Important: `LockRead` does not wait for a writer. When bit 31 is set, `v = m_state & 0x7FFFFFFF` is 0 and the CAS (comparing with the full value) keeps failing, so the caller **spins** until the writer releases. The code has no `SleepEx`.

### 0x7FF4E0C5628 `void UnlockRead(void)`
`InterlockedAdd(&m_state, -1)`.

### 0x7FF4E10E01C `HRESULT LockWrite(void)`
```
if (CAS(&m_state, 0x80000000, 0) != 0) {     // fails when anybody holds the lock
    DoStackCapture(0x88982F0D, 0x52E);        // line 1326
    return 0x88982F0D
}
return S_OK
```
No spinning: a write lock fails at once if any reader or writer is present.

### 0x7FF4E10D500 `void UnlockWrite(void)`
`m_state = 0` (plain store).

### 0x7FF4E0DC984 `HRESULT CheckNoLocks(void)`
`return m_state != 0 ? 0x88982F04 : 0` (`WINCODEC_ERR_WRONGSTATE`).

## Constants
- `0x80000000` write-lock value; `0x7FFFFFFF` reader-count mask.
- `0x88982F0D` (lock-acquire failure, name not verified; WIC error space), `0x88982F04` (`WINCODEC_ERR_WRONGSTATE`).
- `DoStackCapture` lines: 1290 (0x50A) for read overflow, 1326 (0x52E) for write failure.

## Relationships
- Used by `CBitmap` (`HrLock`, `HrLockUnaligned`, `Unlock`, dtor). `CBitmapLock` objects release their state through the bitmap's `Unlock` (see `CBitmapLock.md`).

## Open questions
1. `LockRead` spins while a writer holds the lock (no back-off). Confirm the intended behaviour: a reader blocking on a writer is only safe if the writer is short. The re-implementation may add a `SleepEx(0, 1)` back-off (behaviour-equivalent for correct callers).
2. The HRESULT `0x88982F0D` returned on lock failure: its WIC/MIL name is not verified.
