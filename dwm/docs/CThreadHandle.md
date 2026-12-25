# CThreadHandle

A thread. Base: `CSynchronizableHandle`. Size 8.

| Method | Address | Behaviour | Line |
|---|---|---|---|
| `Create(pfn, pv)` | `0x100010778` | `E_INVALIDARG` for a null function. `CreateThread(NULL, 0, pfn, pv, 0, NULL)`. The original has `CTaskDialog::RawThreadProc` built in, its only caller's argument, so the null test cannot fire there | `0x13D`, `0x141` |

Open questions: none.
