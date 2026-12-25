# CReleaseCountedObjectCB

The `CDynamicArrayCallback` of `CDynamicCountedObjectArray`'s destructor. Lives on the stack. **Size:** 8, the vtable `0x1000151E0` with one slot.

| Method | Address | Behaviour |
|---|---|---|
| `Callback(pvElement, index)` | `0x100010FFC` | Releases and returns `TRUE`, to continue |

**The original has a bug here, fixed in ours:** it passes `pvElement`, the slot's address, to `CCountedObject::Release` (`dwm.md` §10.2).

Open questions: none.
