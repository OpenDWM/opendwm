# DynArrayImpl

A growable array whose element size is passed to each call, from the same library as `../udwm/docs/DynArrayImpl.md`. This binary has one instantiation, `DynArrayImpl<0>`, with pointer elements only. It has two users: `DynArrayUntracked<void *> CDwmAppHost::s_rgWaitHandles` at `0x10001A2A0`, and `CPortBase`'s list of `PORT_CONTEXT *` at `+0x20`. So LTCG built in what they share: `Grow` has size 8 and `cAdd` 1. `ShrinkToSize` and the out-of-line `DynArrayUntracked::Add` serve only the wait handles, so they use the global instead of `this`, and `CPortBase::PortCompleteConnect` has `Add` inlined, with the same check lines. `src/` keeps the general form, and the differential test runs on the global.

**Size:** `0x20`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | `void *` | `m_pData` | Current buffer |
| `+0x08` | `void *` | `m_pInline` | Inline buffer, null here |
| `+0x10` | `UINT` | `m_cInline` | 0 here |
| `+0x14` | `UINT` | `m_cCapacity` | |
| `+0x18` | `UINT` | `m_cCount` | |

| Method | Address | Behaviour | Lines (`DoStackCapture`) |
|---|---|---|---|
| Constructor | `0x100005F40` | Four arguments, all zero at both calls: buffer, inline capacity, then capacity and count (guess, from the signature) | |
| Destructor | `0x1000104F0` | Frees a heap buffer. The elements are not destroyed | |
| `Grow(cb, cAdd, unused)` | `0x10000573C` | Grows by `max(16, capacity)`, at most 8092 elements per step, and at least by what is needed. The third argument is not read | 228, 237, 263, 270, 295 |
| `AddMultipleAndSet(cb, cAdd, pv)` | `0x1000056F0` | | |
| `ShrinkToSize(cb)` | `0x100010520` | To the count, or back to the inline buffer, which at a count of 0 frees the block. A failed reallocation keeps the array | |
| `DynArrayUntracked<void *>::Add` | `0x100005230` | Appends in place while it fits, otherwise `AddMultipleAndSet` | `MilInstrumentationCheckHR` `0xB0`, `0xBB` |

Line 263 cannot be reached with element size 8: `cbNeeded` already limits the count to `0x1FFFFFFF`.

Open questions: none.
