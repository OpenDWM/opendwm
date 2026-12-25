# CSysmemLimitNotification

The two system memory balloons. Base: `CSystrayNotification`. Warning icon. **Size:** `0x10`, vtable `0x1000154B8`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x08` | `UINT` | `m_uCurrentId` | The icon shown last, removed before the next one. 0 at first, and `NIM_DELETE` for 0 is sent anyway |

`Action` (guess: names): 0 icon 9900, strings 1400..1402, composition was turned off. 1 icon 9901, strings 1410..1412, a click offers the choices.

| Method | Address | Behaviour |
|---|---|---|
| `ShowMemoryLimitNotification` | `0x10000F2E0` | Tables at `0x100015390`, `0x100015398`, `0x1000153A0` |
| `ProcessNotificationAction` | `0x10000F34C` | A click on 9901 returns true, and `OnTaskbarNotify` opens `CSysmemLimitChoicesUI`. A click on 9900 opens the help topic. A click or a timeout removes the icon |
| `OwnsIconId` | `0x10000F3C0` | 9900, 9901 |

Open questions: none.
