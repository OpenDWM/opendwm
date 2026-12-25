# CTaskDialog

A task dialog on a thread of its own, the base of the three dialogs in `CDwmAppHost`: `CDisabledCompositionUI`, `CShutdownCompositionUI`, `CSysmemLimitChoicesUI`. Text comes from the `.mui` by resource id, never from the EXE. A dialog ends with its thread: the shutdown and system memory threads are wait handles of `CDwmAppHost`, and their exit code is the button. Nothing waits for the disabled dialog.

**Size:** `0x20`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x00` | vtable | | `0x100015010`, abstract |
| `+0x08` | `HWND` | `m_hWnd` | Set in `TDN_CREATED`, cleared by `Deactivate` |
| `+0x10` | `HINSTANCE` | `m_hInstance` | |
| `+0x18` | `CThreadHandle` | `m_hThread` | |

**Vtable:** `+0x00` `Cleanup`, `+0x08` `ThreadProc`, `+0x10` `GetHelpLink`, `+0x18` `GetSqmTopic`, `+0x20` `GetLinkResourceID`, `+0x28` `OnTimer`. The middle four are pure here.

| Method | Address | Behaviour | Lines |
|---|---|---|---|
| Constructor | `0x100006114` | | |
| `Deactivate` | `0x100003A94` | If active, posts `WM_CLOSE` to `m_hWnd` and clears it. A dialog between `CreateThread` and `TDN_CREATED` gets a post to null, which is lost | |
| `IsActive` | `0x100003AC0` | Has a handle, and `GetExitCode` says `STILL_ACTIVE` | |
| `Activate` | `0x10000F6EC` | Nothing if active. Otherwise a new thread. Uses `s_hInstance`, whatever is passed | `0xA2` |
| `GetExitCode` | `0x10000F760` | `GetExitCodeThread` | `0xD9` |
| `Cleanup` | `0x10000F7E0` | `Deactivate`. A thunk in the original | |
| `RawThreadProc` | `0x10000F6DC` | `ThreadProc` through the vtable | |
| `InitializeConfig` | `0x10000F670` | Size 160, title 1100, `TDF_ENABLE_HYPERLINKS \| TDF_ALLOW_DIALOG_CANCELLATION`, footer from `GetLinkResourceID`, the callback with `this` | |
| `TaskDialogCallback` | `0x10000F5BC` | `TDN_CREATED`: `m_hWnd`, then `SetWindowPos` topmost with `SWP_HIDEWINDOW` and not-topmost with `SWP_SHOWWINDOW`, which brings it up over everything once. `TDN_HYPERLINK_CLICKED`: `InvokeHelpTopic`. `TDN_TIMER`: `OnTimer` | |
| `OnTimer` | `0x10000E784` | Empty | |

`TaskDialogIndirect` is COMCTL32 ordinal 345, delay-loaded. The structures in `commctrl.h` are packed to 1, so `TASKDIALOG_BUTTON` is 12 bytes in `.rdata`.

**Known bug, fixed:** `dwm.md` §10.6, `Activate` overwrites the handle of a finished thread.

Open questions: none.
