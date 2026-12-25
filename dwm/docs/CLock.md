# CLock

A critical section, with no vtable. **Size:** `0x28`, `+0x00 CRITICAL_SECTION`.

| Method | Address |
|---|---|
| `CLock` | `0x100003F20` |
| `~CLock` | `0x100012C3C` |
| `Acquire` | `0x10000A2A8` |
| `Release` | `0x10000A44C` |

Used by the ghost classes. `CDwmAppHost::s_csRun` is a separate class, `CDwmCS` (layer 5).

Open questions: none.
