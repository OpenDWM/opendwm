# CDummyDwmRedirectionClient

The two inert implementations of `IDwmRedirectionClient`. `src/CDummyDwmRedirectionClient.h`.

| Object | Address | Vtable | When it is the client |
|---|---|---|---|
| `g_dummyRedirectionClient` | `0x7FF7199C9E0` | `0x7FF71997A10` | From construction to `InitDwm`, and after `DeInitDwm` |
| `g_desktopControlRedirectionClient` | `0x7FF7199C9E8` | `0x7FF71997A10` | After `InitDwm` with a null client |

Both are 8 bytes, a vptr, statically initialized in `.data`. **They share one vtable,** folded by the linker, so the two objects differ only in address. That the second derives from the first is `(guess)`.

All 35 slots are two functions:

| Address | Function | Slots | Returns |
|---|---|---|---|
| `0x7FF7199459C` | `DisallowPeekChange`, as folded | All others | `S_OK` |
| `0x7FF719945A8` | `GetClientVideoMemory`, as folded | `+0xE0` `GetWindowBounds`, `+0xE8` `GetClientVideoMemory` | `E_NOTIMPL` |

So a message passed to an inert client succeeds, and `UpdateScene` runs on it.

`Diff4_DummyClients` calls all 35 slots of the original's vtable and of ours and compares the results.
