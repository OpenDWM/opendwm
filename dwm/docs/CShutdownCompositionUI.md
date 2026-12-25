# CShutdownCompositionUI

The performance dialog, for `MIL_MESSAGE` 7. Base: `CTaskDialog`. The host calls it `s_resourceBasedShutdownUI`, and its thread is a wait handle. `DisableDynamicShutdownUI`, a previous "don't show again" and a previous change keep it away (`CDwmAppHost::OnTriggeredInfoNotification`). PORT10: on builds after Windows 7 it is never shown, and slow composition stays on.

**Size:** `0x28`. Vtable `0x100014E40`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x20` | `ULONGLONG` | `m_ullLastCheck` | `GetTickCount64` |

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| `GetLinkResourceID` | `0x10000E758` | 1205 | |
| `GetSqmTopic`, `GetHelpLink` | `0x10000E764`, `0x10000E774` | Folded with `CSysmemLimitChoicesUI`'s, which the vtable shows | |
| `ThreadProc` | `0x10000FA34` | Command links, callback timer, main 1200, content 1201, warning icon, buttons 1202, 1203, 1204 (`0x1000157E0`). On failure 1202. Sleeps 500 ms, so that the window is gone before composition is, and returns the button | `0x17D` |
| `OnTimer` | `0x10000FB10` | Every 15 seconds asks `IsCompositionBackOnSchedule`. If so, moves the window off screen and deactivates: the dialog goes by itself when the scene recovers | |

The result goes to `CDwmAppHost::ProcessModalUIThreadResult`: 1202 changes to Basic, 1204 stops asking.

Open questions: none.
