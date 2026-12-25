# CSiblingFrostWindow

A frosted stand-in for a responsive window of a process that has a hung one, while the WER dialog is up. Type 3. Base: `CGhostWindow`, with no fields of its own. **Size:** `0xE8`. Vtable `0x1000150E0`.

| Method | Address | Behaviour |
|---|---|---|
| Constructor, destructor | `0x1000110F4`, `0x100011164` | |
| `RegisterGhost` | `0x10001117C` | `FrostBitmap`, `RegisterFrostWindow`. Not counted by the process |
| `HandleActivate` | `0x1000111B0` | Activation, while not reporting: gives the dialog up with `WerDlgTransfer`, destroys itself, unfrosts |
| `HandleButtonOrKeyDown`, `HandleClose` | `0x100006030` | The folded `return 0` the vtable shows as `_matherr` |

Open questions: none.
