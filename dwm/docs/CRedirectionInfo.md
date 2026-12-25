# CRedirectionInfo

What the lifecycle owns besides its state: the contract `CompositionInfo` at the head, and three tables of `{pid, count}`. The one instance is `CRedirectionState::m_info`, at `CRedirectionState+0x60`. Everything but the destructor is private to `CRedirectionState`.

**Size:** `0x128`. No vtable.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | `HMIL_CONNECTIONMANAGER` | `hConnectionManager` | Set by `DwmInitializeTransport`, cleared by `DwmShutdownTransport` |
| `+0x08` | `HMIL_CONNECTION` | `hConnection` | The same |
| `+0x10` | `MIL_CHANNEL *` | `pChannel` | `StartTransport`, `StopTransport` |
| `+0x18` | `HANDLE` | `hSessionEvent` | `CSessionPort::m_hEvent` |
| `+0x20` | `bool` | `fHasComposition` | From the start of bring-up to the end of teardown |
| `+0x28` | function | `pfnStartup` | `uDWM.dll` ordinal 101 |
| `+0x30` | function | `pfnStopRedirection` | Ordinal 102 |
| `+0x38` | function | `pfnShutdown` | Ordinal 103 |
| `+0x40` | `RTL_GENERIC_TABLE` | `m_overrides` | Processes that hold composition off. Pid 4 stands for the kernel |
| `+0x88` | `RTL_GENERIC_TABLE` | `m_mmcss` | |
| `+0xD0` | `RTL_GENERIC_TABLE` | `m_video` | |
| `+0x118` | `HMODULE` | `m_hUdwm` | Kept once its exports are found |
| `+0x120` | `bool` | `m_fReserved` | Cleared by the constructor, read by nothing |

`+0x00` to `+0x3F` are `CompositionInfo` (`../udwm/docs/CDesktopManager.md`). udwm and dwmredir use `+0x00` to `+0x10`. The rest of that range is `dwm.exe`'s.

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| Constructor | `0x100005B0C` | The three tables. The original leaves the other fields to zeroed static storage; `/src` writes them | |
| Destructor | `0x10000F02C` | Empties video, MMCSS, overrides, in that order | |
| `IsDesktopCompositionOverridden` | `0x1000026DC` | `m_overrides` not empty, and the `CompositionOverriden` event | |
| `EnsurexDWM` | `0x1000036D0` | Once: `uDWM.dll` from dwm.exe's folder (the original: by name) and its ordinals 101-103. A missing one unloads it (see below) | `0x38`, `0x3C`, `0x40`, `0x44` |
| `KernelRedirectionStartup` | `0x1000039DC` | `0x40000022`, `DwmStartRedirection(1)`, `0x40000023`; if the last fails, `KernelRedirectionShutdown` (the original leaves the kernel's redirection on) | `0x66`, `0x68`, `0x6A` |
| `KernelRedirectionShutdown` | `0x100006CA4` | `DwmStopRedirection` | `0x86` |
| `EnableMMCSS` | `0x1000061A8` | Tells dwmredir on empty to not empty and back. dwmredir's result is dropped | `0xDD`, `0xFD` |
| `PlayingVideo` | `0x10000620C` | The same on `m_video` | `0x18F`, `0x1AF` |
| `ProcessRequestEnableChange` | `0x1000064B0` | Below | `0x12F`, `0x149`, `0x157` |
| `ProcessRedirectionGetTransportAttributes` | `0x10000F0DC` | `{0x4000000F, 1, marshal type is 4}`. dwmapi reads `+4` as connected and ignores `+8` | |

`/src` has `EnableMMCSS` and `PlayingVideo` share one helper, because they differ only in the dwmredir call and two line numbers. Both tables' counts, and the failed-count value `0xFFFFFFFF`, behave as in the original, and `Diff_CountTablesAndDisconnect` compares them.

**`ProcessRequestEnableChange(pid, action, fRemoveAll, pfNotify)`.** The lookup comes before `s_csRun`; only the port thread writes the table.

| Action | Element | Effect | `*pfNotify` |
|---|---|---|---|
| 1 | None | Nothing | false |
| 1 | Count stays above 0, no `fRemoveAll` | One less | false |
| 1 | Count reaches 0, or `fRemoveAll` | Removed. If the table is now empty, `RemoveDisabledNotificationAsync` | True if the table is now empty |
| 1 | Count already 0 | Count becomes `0xFFFFFFFF`, `0x80070216`, line `0x12F` | false |
| Other | Exists | One more; overflow gives `0x80070216`, line `0x149` | false |
| Other | None | Inserted with count 1. `NotifyAppDisabledCompositionAsync(pid, composing && table was empty && action == 0)` | `fHasComposition` |

So a second process that disables composition still asks for input 5 while composing. `ProcessInput` then finds the table not empty and evaluates, and the override turns composition off through the normal path.

**`EnsurexDWM` after a partial failure.** In the original, with a `uDWM.dll` that lacks an ordinal, the first call fails at the lookup, `StartDesktopComposition` unwinds, and the next attempt finds `m_hUdwm` set and returns success. If 101 was the one missing, the next call is through a null pointer. Ours unloads the library and clears its entry points, so every attempt fails the same way.

Open questions: none.
