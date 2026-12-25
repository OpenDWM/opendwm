# CMILRefCountBase

The reference-counted base of `CMilWindowContext` (its second base, at `+8`) and of `CMrowReader<SharedBufferDataDwm>::CDataWrapper`. Starts with **no** reference: each user takes its own first one.

**Size:** `0x10`. `src/CMILRefCountBase.h`.

| Offset | Type | Meaning |
|---|---|---|
| `+0x00` | vtable | `0x7FF71997868` |
| `+0x08` | `LONG` | Count, starting at 0 |

| Slot | Function |
|---|---|
| `+0x00` | `AddRef` `0x7FF71981A30`: the new count |
| `+0x08` | `Release` `0x7FF71981A50`: the new count, calling the slot below with flag 1 at 0 |
| `+0x10` | Scalar deleting destructor `0x7FF71995F44`: frees through `WPF::g_pProcessHeap` |

Constructor `0x7FF719824DC`, destructor `0x7FF71981DC8`.

The slot order is why the destructor is declared last in the header. It is a contract: dwmcore calls `AddRef` and `Release` of a wrapper's readers by slot, and `CMilWindowContext`'s vtable for this base (`0x7FF71997850`) reuses both, with its own destructor thunk in the third slot.

Open questions: none.
