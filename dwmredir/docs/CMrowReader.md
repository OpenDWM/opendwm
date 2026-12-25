# CMrowReader

**Template family:** `CMrowReader<T>`, with `CMrowReader<T>::CDataWrapper`. **Instance here:** `CMrowReader<SharedBufferDataDwm>`, the only one with code in this binary. **Derived:** `CMrowWriter<T>`, then `CLocalMrowWriter<T>`. **Size:** `0x10`. `src/CMrowReader.h`, which has all three templates. From `d:\w7rtm\windows\dwm\common\shared\mrow.h`, the same header as `../dwmcore/docs/CMrowReader.md`.

## Purpose

"Multiple readers, one writer": a two-row buffer that publishes a structure without locks. There are two of them per shared surface manager, one in each direction:

| Row type | Written by | Read by | Code in this binary |
|---|---|---|---|
| `SharedBufferDataDwm` | dwmredir, `CDxSharedHandleManager::SendUpdatedDwmData` | dwmcore's `CFlipChain`, through the reader's vtable | All of it |
| `SharedBufferDataFlipChain` | dwmcore | dwmredir, through the vtable of a reader dwmcore gave it | None: `GetUpdatedFlipChainData` calls slots |

A reader of this binary's type runs on dwmcore's threads, so it must be right under concurrency, and slots `+0x00` to `+0x10` are a contract (`IFlipChainClientRow` in `../dwmcore/src/CFlipChain.h`).

## `SharedBufferDataDwm`

Layer 0 settled this: it is dwmcore's `FLIPCHAIN_CLIENT_DATA`. **24 bytes** here, copied as three qwords; dwmcore's struct names the first 16. The manager's own copy of the row is at its `+0x10`. Fields (layer 7, from what dwmcore's `ProcessInitializeSharedDataObjects` writes into them): `+0x00` `token`, the update count, of which only the low half moves; `+0x08` `iRead`, the buffer to show; `+0x0C` `iNextWrite`, the buffer the client writes next; `+0x10` `tokenLast`, the last update's token. `CDxSharedHandleManager.md` has how each moves.

## `CDataWrapper`

`CMILRefCountBase`, vtable `0x7FF71997880`, deleting destructor `0x7FF71989C58`. 80 bytes.

| Offset | Type | Name | Notes |
|---|---|---|---|
| `+0x00` | vptr, count | | |
| `+0x10` | `UINT64` | `m_cbData` | 64, set by `Create` and read by nothing. dwmcore's two instances store `sizeof(rows)`; here that would be 48 |
| `+0x18` | `WORD` | `m_read` | The readers' row \ one DWORD for the CASs |
| `+0x1A` | `WORD` | `m_pending` | The row last finished, or `NoData` (`0xFFFF`) / |
| `+0x1C` | `LONG` | `m_cReaders` | Readers holding a row, or `WriteLock` (`0x80000000`) |
| `+0x20` | `T[2]` | `m_rows` | |

## Layout and vtable

`+0x00` vptr, `+0x08` the wrapper, a reference.

| Slot | Method | Address |
|---|---|---|
| `+0x00` | Deleting destructor, shared with the writer | `0x7FF71989C00` |
| `+0x08` | `GetReadPointer(fWait, &p)` | `0x7FF719897B4` |
| `+0x10` | `ReleaseReadPointer(p)` | `0x7FF71989830` |
| `+0x18` | `GetReadPointerInternal(fWait, &p)` | `0x7FF71989884` |
| `+0x20` | `UpdateReadPointer()` | `0x7FF71989920` |
| `+0x28` | `UpgradeToWriteLock()` | `0x7FF7198A18C` |

Vtable `0x7FF71997BD8`. Not virtual: `IsUpdatePending` `0x7FF71989950`, `ReleaseWriteLock` `0x7FF7198A690`.

## Methods

- **`GetReadPointer`**: `GetReadPointerInternal`, and a failure is checked at line 139 against a list of one code, `0x88980097` (`0x7FF71998DF8`), so a held write lock is quiet. With a row and `UpdateReadPointer()` true, takes it again, line 146. `*p` is written in every case.
- **`ReleaseReadPointer`**: no wrapper `0x88982F0C` (259), null `E_INVALIDARG` (244). When `p` is the current Read row, one reader less and a wrapper release. Any other row is ignored with `S_OK`, which leaks that reader's lock.
- **`GetReadPointerInternal`**: no wrapper (180), no output (183). A read lock is a CAS of `m_cReaders` to `n + 1`, when `n >= 0` and that does not overflow. With `fWait`, `Sleep(0)` and retry; else `0x88980097` (220). A lock holds a wrapper reference.
- **`UpdateReadPointer`**: with a Pending row and `UpgradeToWriteLock()`, CAS `{read, pending}` to `{pending, NoData}`, then `ReleaseWriteLock`. Returns whether it upgraded. **The read lock is gone after a true return,** which is why `GetReadPointer` reads again.
- **`UpgradeToWriteLock`**: CAS `m_cReaders` 1 to `WriteLock`: only the sole reader can.
- **`ReleaseWriteLock`**: CAS `WriteLock` to 0 and a wrapper release, for the read lock the upgrade replaced.

## Tests

- `Diff_MrowSequences`: **every** sequence of 7 operations over the writer and two readers (78,125), comparing result, row, indices, reader count and reference count after each step.
- `Diff_MrowForgedStates`: write lock held, reader count at its limit, Pending with two readers in, a stale row, no wrapper, no output.
- `Diff_MrowAllocationFailures`.
- `Mrow_NoTornRows`: threads, on ours only. One writer and two readers on 200,000 rows: no row mixes two updates and the sequence never goes back. It is a sample of interleavings, not a proof.

The sequences are single threaded. The protocol model of layer 7 adds a stepped fake compositor, for what happens between the CASs. The three asserts in `UpdateData` cannot fire single threaded, so nothing here reaches them.

The protocol model of layer 7 (`Seq7_RingProtocol`) reads this binary's reader from a fake flip chain between the ring's steps, on both sides, so the rows published are compared too; it is single threaded like the rest.

Open questions: none.
