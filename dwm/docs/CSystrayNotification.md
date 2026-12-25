# CSystrayNotification

A tray icon with a balloon, owned by `CDwmAppHost::s_hWndNotify`, which gets `WM_USER` with the icon id and the mouse or balloon message (`OnTaskbarNotify`). Subclasses: `CDisqualifiedNotification`, `CDisabledCompositionNotification`, `CSysmemLimitNotification`.

**Size:** `8`, the vtable. One slot, `OwnsIconId`, pure here.

| Static | Address | |
|---|---|---|
| `s_hInstance` | `0x10001A218` | Set by `InitializeWindow` |
| `s_hwndParent` | `0x10001A220` | The same |

| Method | Address | Behaviour |
|---|---|---|
| `ShowNotification` | `0x1000078AC` | `NIF_MESSAGE \| NIF_ICON \| NIF_TIP \| NIF_INFO`, message `WM_USER`, 60 seconds, large info or warning icon by the system icon asked for. All three strings must load, or nothing is shown. `NIM_ADD` |
| `RemoveNotification` | `0x10000F224` | `NIM_DELETE` |
| `Clicked` | `0x10000F29C` | `WM_LBUTTONDOWN`, `WM_LBUTTONDBLCLK`, `NIN_SELECT`, `NIN_KEYSELECT`, `NIN_BALLOONUSERCLICK` |
| `TimedOut` | `0x10000F2D0` | `NIN_BALLOONTIMEOUT` |

`Shell_NotifyIconW` is SHELL32, delay-loaded. `NOTIFYICONDATAW` is 976 bytes.

Open questions: none.
