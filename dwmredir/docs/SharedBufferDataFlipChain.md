# SharedBufferDataFlipChain

What dwmcore's flip chain publishes through a row. The layout is dwmcore's: `../dwmcore/docs/SharedBufferDataFlipChain.md` has the meaning of each field. dwmredir reads the row through a reader dwmcore gave it, and keeps a local copy in `CDxSharedHandleManager`. This binary has only that side: the default constructor, the destructor and `Copy`. `src/SharedBufferDataFlipChain.h`.

**Size:** `0x68`. Entries are 88 bytes each, with handles for up to 8 buffers.

| Offset | Field |
|---|---|
| `+0x00` | Token id, buffers, display and retire indices, pending count |
| `+0x18`, `+0x20` | Pending and complete tokens |
| `+0x28`, `+0x30` | QPC of completion and of the frame |
| `+0x38` | Owner |
| `+0x40` | Flags: bit 0 device lost, bit 1 wrong monitor |
| `+0x44`, `+0x50` | Adapter LUID, monitor |
| `+0x58` | Entries count |
| `+0x60` | Entries, in the process heap, owned by this record |

| Address | Function | Behaviour |
|---|---|---|
| `0x7FF7198B0C4` | Constructor | `+0x58` and `+0x60` zero. The rest stays uninitialized |
| `0x7FF71989DF0` | Destructor | `Free` of the entries |
| `0x7FF71989E08` | `Copy(source)` | Reallocates only when the source has more entries than this record's count, line 127 through `DoStackCapture`. Then the first `0x60` bytes, then the entries. On failure this record is unchanged |

**A count that went down costs a reallocation later.** The test is against the count, not the buffer's size, so going 2, 1, 2 reallocates a buffer that was large enough. This is harmless.

Open questions: none here.
