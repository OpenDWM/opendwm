# CDisabledCompositionUI

Says why the color scheme changed. Base: `CTaskDialog`. Opened from tray icon 9905. Its thread is not in the wait list.

**Size:** `0x718`. Vtable `0x100014E10`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x20` | `bool` | `m_fHasInfo` | `m_szInfo` is formatted |
| `+0x24` | `DISABLEREASON` | `m_reason` | 0 application, 1 mirror driver (guess: names) |
| `+0x28` | `WCHAR[0x378]` | `m_szInfo` | String 1301 with program, publisher and pid |

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| `GetLinkResourceID` | `0x10000E790` | 1306 | |
| `GetSqmTopic` | `0x10000E79C` | `DESKTOP_WINDOW_MGR_WHY_SOME_VISUAL` | |
| `GetHelpLink` | `0x10000E7AC` | `mshelp://windows/?id=50688f80-…` | |
| `SetInfo` | `0x10000F7EC` | Reason 0: strings 1304 (`<Unavailable>`, for a missing program or publisher) and 1301, `FormatMessageW` | |
| `ThreadProc` | `0x10000F934` | OK button, main 1300, information icon, verification 1305. Content: 1303 for reason 1, else `m_szInfo`, else 1302. A checked box writes `SuppressDisableCompositionUI` = 1 under HKCU. Returns 0 | `0x144` |

**Known bug, fixed:** `dwm.md` §10.5, `SetInfo` drops reason 1.

Open questions: none.
