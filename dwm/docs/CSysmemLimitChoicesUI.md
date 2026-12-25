# CSysmemLimitChoicesUI

The system memory dialog, from a click on balloon 9901. Base: `CTaskDialog`. Its thread is a wait handle, and `CDwmAppHost::Cleanup` leaves it alone.

**Size:** `0x20`. Vtable `0x100014E70`.

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| `GetLinkResourceID` | `0x10000E74C` | 1434 | |
| `GetSqmTopic` | `0x10000E764` | `DESKTOP_WINDOW_MGR_HOW_TO_DECIDE` | |
| `GetHelpLink` | `0x10000E774` | `mshelp://windows/?id=cba73645-…` | |
| `ThreadProc` | `0x10000FB90` | Command links, main 1432, content 1433, warning icon, buttons 1431, 1430 (`0x100015808`). On failure 1431. Sleeps 500 ms and returns the button | `0x1D2` |

The result goes to `CDwmAppHost::ProcessSysmemLimitUIChoice`: 1430 changes to Basic.

Open questions: none.
