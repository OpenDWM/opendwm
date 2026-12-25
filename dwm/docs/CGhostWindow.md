# CGhostWindow

The window that stands in for a hung one. Class `Ghost`, a system class that `SuperclassGhosts` gives this window procedure. It lives on the `CGhostThread` of the hung window's desktop. It shows a DWM thumbnail of the hung window with composition, and a copy of its image without. Base: `CCountedObject`. Subclasses: `CCrashFrostWindow`, `CSiblingFrostWindow`.

**Size:** `0xE8`. Vtable `0x100015168`: `+0x00` destructor, `+0x08` `RegisterGhost`, `+0x10` `HandleButtonOrKeyDown`, `+0x18` `HandleActivate`, `+0x20` `HandleClose`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x10` | `CGhostProcess *` | `m_pProcess` | Holds a reference |
| `+0x18` | `int` | `m_nType` | 1 ghost, 2 crash frost, 3 sibling frost |
| `+0x1C` | `GHOSTSTATE` | `m_state` | 0 not created, 1 creating, 2 active, 3 destroying, 4 destroyed (guess: names) |
| `+0x20` | `BOOL` | `m_fInProcess` | Counted by the process |
| `+0x28` | `HWND` | `m_hWndHung` | |
| `+0x30` | `HWND` | `m_hWndGhost` | |
| `+0x38` | `DWORD` | `m_dwGhostThreadId` | |
| `+0x40` | `HWND` | `m_hWndTerminateDlg` | |
| `+0x48` | `WINDOWINFO` | `m_hungInfo` | |
| `+0x88` | `HBITMAP` | `m_hBitmap` | |
| `+0x90` | `HTHUMBNAIL` | `m_hThumbnail` | Never unregistered here: it goes with the window |
| `+0x98` | `BOOL` | `m_fThumbnailRectPending` | |
| `+0xA0` | `UINT_PTR` | `m_uFadeTimer` | Id 100, 20 ms |
| `+0xA8` | `BYTE` | `m_bOpacity` | 255 down to 100, by 15 |
| `+0xAC`, `+0xB0` | `int` | `m_cxBitmap`, `m_cyBitmap` | |
| `+0xB8`, `+0xC0` | `HICON` | `m_hIconSmall`, `m_hIconBig` | |
| `+0xC8` | `BOOL` | `m_fCanClose` | The hung window's close button is there |
| `+0xCC`, `+0xD0` | `BOOL` | `m_fStartButton`, `m_fTray` | Never frosted |
| `+0xD4` | `BOOL` | `m_fFrosted` | |
| `+0xD8`, `+0xDC` | `BOOL` | `m_fInSizeMove`, `m_fMinimized` | |
| `+0xE0` | `BOOL` | `m_fWarningAdded` | |

**Messages** (`GhostWndProcWorker`, `0x100007E90`): only in state 2, except as noted.

| Message | Action |
|---|---|
| `WM_DESTROY` | `CleanupGhost`, any state |
| `WM_SIZE` | Tracks minimized, and sets the thumbnail's rectangle |
| `WM_ACTIVATE` | Deactivation: `HandleActivate`. Activation, also in state 1: posted to itself as `0x406`, after `DefWindowProc` |
| `WM_PAINT`, `WM_ERASEBKGND` | `PaintGhost`. Black behind a thumbnail, white otherwise |
| `WM_CLOSE` | Reporting: shows and flashes the dialog. Otherwise `HandleClose` |
| `WM_SHOWWINDOW` | Hidden: gives the dialog up |
| `WM_WINDOWPOSCHANGING` | `SWP_NOSIZE` unless minimized. No z-order for the tray |
| `WM_KEYDOWN`, `WM_LBUTTONDOWN`, `WM_RBUTTONDOWN` | Reporting: shows and flashes. Otherwise `HandleButtonOrKeyDown` |
| `WM_SYSCOMMAND` | No size or maximize, no restore unless iconic, no move of a full-size zoomed window |
| `WM_TIMER` | The fade |
| `WM_EXITSIZEMOVE` | Shows the dialog, frosts siblings |
| `WM_USER` | `FrostBitmap` |
| `0x406` | The deferred activation |
| `0x500` | Show and report, frost siblings: the dialog's window has arrived |
| `s_uHangRepMsg` | `OnWerDlgMsg` |

| Method | Address | Behaviour |
|---|---|---|
| Constructor, destructor | `0x100009FA0`, `0x1000080D8` | |
| `s_GhostWndProc` | `0x100007DE0` | The object in window extra 0, from `WM_CREATE`. Cleared at `WM_DESTROY` |
| `CreateGhostWindow` | `0x100009044` | On the ghost thread. Same place, title, masked styles (`0x86CF0000`, `0x085777FF`), the owner's ghost as owner. No title bar: drops `WS_CAPTION`. Then `GetHungWindowStuff`, and `RegisterGhost` |
| `GetHungWindowStuff` | `0x100009390` | Thumbnail, else a copy of the window without its frame, leaving out the area it needs to repaint. Then the icons |
| `DestroyGhostWindow` | `0x10000A158` | Any thread. If `DestroyWindow` fails from the wrong thread, the worker retries on state 3 |
| `CleanupGhost` | `0x1000083BC` | State 4, wakes the worker |
| `RegisterGhost`, `AddGhostToProcess`, `RemoveGhostFromProcess` | `0x10000A1E0`, `0x10000A220`, `0x1000084BC` | |
| `HandleButtonOrKeyDown` | `0x1000113E4` | Frost, and the dialog: with a close button only if one exists already |
| `HandleActivate` | `0x100011428` | Activation adds the title text and shows the dialog. Deactivation hides it, unless going to its own dialog or another ghost of the process |
| `HandleClose` | `0x1000114F0` | The dialog, or `EndProcess` |
| `OnWerDlgMsg` | `0x100011560` | |
| `UpdateThumbnailRect` | `0x1000115D8` | Sizes the window to the source |
| `ShowErrorReportingDlg` | `0x100011730` | S_FALSE if not active or while sizing. Show-and-report calls `CallReportHang`, and a failure shows the terminate dialog, for type 1 |
| `IsErrorReportingDlgVisible` | `0x1000117E4` | |
| `FrostBitmap` | `0x100011810` | Fade, or alpha 100 over white |
| `AddWarningText` | `0x100011A90` | Appends user32's string `0x2EE`, " (Not Responding)" |
| `s_TerminateDlgProc`, `TerminateDlgProcWorker`, `ShowTerminateDlg` | `0x100011B54`, `0x100011C00`, `0x100011C70` | Dialog 1000 of the `.mui`. OK is `EndProcess` |

`ShowTerminateDlg` returns `E_FAIL` when `ShowWindow` says that the window was hidden before, and then `HandleClose` would end the process at once. Dialog 1000's style is `0x90C802CC`, which has `WS_VISIBLE`, so it does not happen.

Open questions: none.
