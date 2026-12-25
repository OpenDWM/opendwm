# CDynamicCountedObjectArray

A `CDynamicArray` of `CCountedObject *`, holding a reference to each. Used by `CGhostMgr`, `CGhostThread` and `CGhostProcess`.

**Base:** `CDynamicArray`. **Size:** `0x20`, no new fields.

| Slot (vtable `0x1000149E0`) | Function |
|---|---|
| `+0x00` | Vector deleting destructor `0x100007FFC` |
| `+0x08` | `CDynamicArray::Add` |
| `+0x10` | `Remove(ULONG)` `0x10000828C` |
| `+0x18` | `CDynamicArray::Remove(const void *)`, which drops an element **without** releasing it |

| Method | Address | Behaviour |
|---|---|---|
| Constructor | `0x100003DE0` | Element size 8 |
| Destructor | `0x10000803C` | `Iterate` with `CReleaseCountedObjectCB` when a buffer exists, then the base destructor. See `dwm.md` §10.2 |
| `Add(pObject)` | `0x10000A26C` | Not virtual, hides the base's. `AddRef`, and `Release` again when the add fails |
| `Get(index)` | `0x100008340` | Null when out of range. Takes no reference |
| `Remove(index)` | `0x10000828C` | Releases, then removes |

Open questions: none.
