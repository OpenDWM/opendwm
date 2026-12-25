# CCountedObject

The reference-counted base of the ghost classes. Starts with one reference, owned by the creator.

**Size:** `0x10`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | vtable | | `0x1000149B8`, one slot: the scalar deleting destructor `0x100010F3C` |
| `+0x08` | `LONG` | `m_cRef` | Starts at 1 |
| `+0x0C` | `BOOL` | `m_fDestroying` | Set by the release that reaches 0. Nothing reads it in this binary, so the name is a (guess) |

| Method | Address | Behaviour |
|---|---|---|
| `CCountedObject` | `0x100003F00` | Protected |
| `~CCountedObject` | `0x100008150` | Protected, virtual |
| `AddRef` | `0x10000A0A8` | Interlocked. Returns nothing |
| `GetCount` | `0x10000A0D8` | |
| `Release` | `0x10000A460` | `InternalRelease`, and `delete this` at 0. Returns nothing |
| `InternalRelease` | `0x10000A47C` | The new count |

Differs from `CMILRefCountBase`, which starts at 0 and returns counts.

Open questions: none.
