# CMILRefCountBase

The reference-counted base of `CPortMessage`. Starts with **no** reference, unlike `CCountedObject`.

**Size:** `0x10`.

| Offset | Type | Meaning |
|---|---|---|
| `+0x00` | vtable | `0x100014A28` |
| `+0x08` | `LONG` | Count, starting at 0 |

| Slot | Function |
|---|---|
| `+0x00` | `AddRef` `0x100002050`: the new count |
| `+0x08` | `Release` `0x1000069DC`: the new count, deleting at 0 |
| `+0x10` | Scalar deleting destructor `0x10001368C` |

Constructor `0x100001F4C`, destructor `0x100006A70`.

The slot order is why the destructor is declared last in `src/CMILRefCountBase.h`, and it is part of the `IPortMessage` contract with dwmredir (`docs/CPortMessage.md`).

Open questions: none.
