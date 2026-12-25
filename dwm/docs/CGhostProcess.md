# CGhostProcess

What the ghosts of one process share: the WER dialog, which belongs to one ghost at a time, and the frost windows over its other windows. Base: `CCountedObject`.

**Size:** `0x90`. Vtable `0x1000151F0`.

| Offset | Type | Name | Meaning |
|---|---|---|---|
| `+0x10` | `CLock` | `m_lock` | Recursive: a critical section, and the methods rely on it |
| `+0x38` | `DWORD` | `m_dwProcessId` | |
| `+0x3C` | `LONG` | `m_cGhosts` | Interlocked |
| `+0x40` | `BOOL` | `m_fEnding` | Crashed, or ended (guess: name) |
| `+0x44` | `BOOL` | `m_fSiblingsFrosted` | Also stops `EnumWindows` when cleared |
| `+0x48` | `CDynamicCountedObjectArray` | `m_rgSiblings` | |
| `+0x68` | `CGhostWindow *` | `m_pWerDlgOwner` | Holds a reference |
| `+0x70` | `BOOL` | `m_fHangReported` | `ReportHangInternal` succeeded |
| `+0x74` | `BOOL` | `m_fWerDlgHidden` | Starts as 1 (guess: name) |
| `+0x78` | `BOOL` | `m_fReportingStarted` | WER message 2, or a crash |
| `+0x7C` | `BOOL` | `m_fReportingDone` | WER message 5 |
| `+0x80` | `HWND` | `m_hWndWerDlg` | |
| `+0x88` | `BOOL` | `m_fInWerDlgChange` | During `ShowAndPositionWerDlg`, so that activation changes it causes are ignored |

**The dialog's protocol:** WER's window gets `s_uHangRepMsg` with wParam 6 set owner, 7 show, 8 position. It sends a ghost the same message with 2 reporting started, 3 inactive, 4 cancelled, 5 done (`CGhostWindow::OnWerDlgMsg`). `WerDlg_ShowWindow` and `WerDlg_PositionWindow` use `SendMessageW`, and the owner change a 3-second timeout.

PORT10: Windows 10's dialog (10240 and later) takes 6 show and 7 placed. The DWM sets its owner (`GWLP_HWNDPARENT`) and places it over the ghost itself (`WerHang::SetDialogOwner`, `ShowDialog`, `PlaceDialog` in `src/platform/WerHang.cpp`). It shows the dialog first and then places it, the other way round from Windows 7: the place is computed in pixels from the frame bounds, which need a visible window, and converted to the dialog's own coordinates, which differ at another scale. What it sends the ghost is the same.

| Method | Address | Behaviour |
|---|---|---|
| `NotifyHideGhost` | `0x100008410` | The owner gives the dialog up |
| `IsCurrentWerDlgOwner` | `0x100008470` | |
| `RemoveGhostWindow` | `0x1000084F4` | The last ghost destroys the frost windows, cancels a report, releases the owner |
| `DestroySiblingFrostWindows` | `0x100008530` | |
| `ReleaseCurrentWerDlgOwner` | `0x1000085E0` | |
| `IsValid` | `0x10000A0B4` | More than the array's reference |
| `AddGhostWindow` | `0x10000A248` | |
| `SetErrorReportingHwnd` | `0x100011F30` | Request 4. Posts `0x500` to the owner |
| `MarkAsCrashedProcess` | `0x100011FD0` | Once. Cancels a hang report first |
| `SetCurrentWerDlgOwner` | `0x100012060` | |
| `IsCurrentWerDlgOwnerValid` | `0x1000120DC` | |
| `WerDlg_SetWindowOwner`, `_ShowWindow`, `_PositionWindow` | `0x100012178`, `0x100012218`, `0x1000122A0` | |
| `SetWerDlgOwnerHwnd` | `0x1000122DC` | S_FALSE with no dialog. Owner null hides it, unless ending or reporting |
| `CallReportHang` | `0x100012354` | Only if the window is still hung and is this process's |
| `CancelHangReporting` | `0x1000123F4` | |
| `FrostSiblings` | `0x100012440` | Each visible window of the process: a ghost gets `WM_USER`, a window with a caption a frost window |
| `UnfrostSiblings` | `0x100012490` | Stops if a concurrent `FrostSiblings` sets the flag again |
| `ShowWerDlg` | `0x100012538` | Below |
| `IsWerDlgVisible`, `HasErrorReportingStarted` | `0x1000126BC`, `0x100012710` | |
| `ShowAndPositionWerDlg` | `0x100012748` | Outside the lock for the sends. With `fShow` it needs a valid owner |
| `FlashWerDlg` | `0x100012830` | A disabled dialog: flashes the window that it owns instead |
| `EndProcess` | `0x100012950` | `EndTask(hWnd, FALSE, TRUE)` |
| `s_FrostSiblingsEnumProc`, `s_FindWerDlgOwnerEnumProc` | `0x1000129BC`, `0x100012A54` | |
| `CreateSiblingFrostWindow` | `0x100012AA8` | Request 3 to the manager |
| `HandleWerDlgMsg` | `0x100012B74` | 2, 4, 5 |

**`ShowWerDlg`**, `WERDLGSHOW` 0 hide, 1 show, 2 show and report, 3 transfer (guess: names). With no dialog yet: if a report is under way the ghost becomes owner, else `E_FAIL`. After `m_fReportingDone`: nothing. While ending or reporting it stays shown, and only changes owner. Otherwise `m_fWerDlgHidden` passes only 2 and 3, 2 clears it, and 0 hides for the owner, 3 acts, 1 and 2 take ownership and show.

`Diff_GhostProcessWerMachine` compares every combination of the five flags, dialog, owner and visibility, for each operation.

Open questions: none.
