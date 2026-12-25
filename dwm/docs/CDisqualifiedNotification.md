# CDisqualifiedNotification

The balloon after the assessment turned composition or transparency off. Base: `CSystrayNotification`. Icon 9906, information icon. **Size:** `8`, vtable `0x100015228`.

| Method | Address | Behaviour |
|---|---|---|
| `Show` | `0x10000784C` | Strings 1460..1462 for transparency, else 1450..1452 |
| `Remove` | `0x10000F45C` | |
| `OwnsIconId` | `0x10000F474` | 9906 |

A click opens the help topic `WHY_SOME_VISUAL`, and removes the icon, as a timeout does (`CDwmAppHost::OnTaskbarNotify`).

Open questions: none.
