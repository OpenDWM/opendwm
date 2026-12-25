# CLocalMrowWriter

**Template family:** `CLocalMrowWriter<T>`. **Base:** `CMrowWriter<T>`, then `CMrowReader<T>`. **Size:** `0x10`. `src/CMrowReader.h`.

The MROW writer whose rows live in this process's heap, as opposed to a shared section. It creates the wrapper and hands out readers that share it.

**Vtable** `0x7FF71997BA0`: the reader's six slots (`CMrowReader.md`), then `+0x30` `GetReader`. The deleting destructor `0x7FF71989C00` is the reader's: it resets the vptr to the reader's, releases and nulls the wrapper, and frees on flag 1.

| Address | Function | Behaviour |
|---|---|---|
| `0x7FF7198AEFC` | `Create(pInitial, &pWriter)` | The writer, 16 bytes, line `0x215`. The wrapper, 80 bytes, line `0x219`, after which the writer is deleted. On failure `*ppWriter` is not touched. Wrapper: one reference, `m_cbData` 64, Read 0, Pending `NoData`, no readers, rows zeroed. **`pInitial` is ignored**, unlike dwmcore's timing instance |
| `0x7FF7198AFCC` | `GetReader(&pReader)` | Null output `E_INVALIDARG` (584). A new `CMrowReader<T>`, with a wrapper reference if there is a wrapper. `*ppReader` is written before the failure, line 588. The caller deletes it through slot `+0x00` |

**Used by:** `CDxSharedHandleManager::Initialize`, which keeps the writer at `+0x08` and gives a reader to dwmcore in `FlipChain_InitializeSharedHandleDataObjects` (layer 7).

**Tests:** `CMrowReader.md`.
