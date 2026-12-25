// PORT10: the message table of Windows 10 builds 19041-19045 (Translate.h; docs/win10-19041-plan.md §7 Q1, P2).
// Included once, by Translate.cpp, which defines the row format and lists this table with the builds it covers.
//
// Offsets are from the message id (+0x28 of the PORT_MESSAGE), as in Messages10240.inl. Read from the LTSC 2021 VM's
// binaries (shared/dll/win10_19041/, 19041.4894 win32kfull, .4717 dwmredir); 19045's later servicing sends the
// same ids and layouts (docs/win10-19041-plan.md §7, Revisions), so one table covers the range.
//
// 19041 addresses: win32kfull 0x1C007C50C DwmAsyncCreateSprite, 0x1C00D3DAC InitializeMiniWinInfo, 0x1C0104D40
// DwmAsyncUpdateSprite, 0x1C00A47E4 DwmAsyncChildCreate (its callers 0x1C003B41A, 0x1C00A470F), 0x1C00CB6EC
// DwmChildRectChange (ChildMoveSize, inlined), 0x1C009280C DwmSyncCaptureSurfaceBits; dwmredir 0x180005280
// ProcessKernelOnlyAsyncLpc, 0x180004910 ProcessKernelOnlySyncLpc. A sender not named here has 10240's layout with
// another id (each compared with 10240's sender).
//
// The kernel's messages, and the user ones of Windows' own 19041 dwmapi and of dwminit (P3): our dwmapi's skip the
// table (docs/protocol.md §3). What DirectComposition (P4) sends the stack does not take is dropped, with the handle
// the kernel opened in this process closed.
//   { source, kind, 19041 id, 19041 DataLength, Win7 id, Win7 DataLength, op[, arg[, arg2]] }

const Row c_rgMessages19041[] =
{
    // ---- Kernel, async ----
    // CreateSprite: tagMINIWINDOWINFO (+40) is 136 bytes (10240: 56). Its +0..+39 (two RECTs, style, ex style) are
    // Windows 7's; +40 is new, the window's flags (19041's tagWND +0x28 -> +0xE8, 10240's tagWND +0x120: the same word,
    // xxxSetLayeredWindow 0x1C007B8C4 tests and sets its bits as 10240's 0x1C00968A3 does), and the foreground bit Windows 7
    // has at +40 is at +44. Cut the new DWORD, then Windows 7's 84 bytes. (On the s1 tape +80 is 0x38100018 and the like:
    // a plain cut to 84 bytes would make every new window a foreground one.) Its flags (+36) are 19041's sprite flags.
    { K, A, 0x40000002, 180, 0x40000002,  84, OpSprite, 80, 4, 36 },
    { K, A, 0x40000003,  12, 0x40000003,   0, OpRename },      // DestroySprite
    { K, A, 0x40000004,  24, 0x40000004,   0, OpRename },      // DirtySprite
    { K, A, 0x40000005,  20, 0x40000005,   0, OpRename },      // ZorderSprite
    // UpdateSprite: the window info at +20 is the whole 136-byte tagMINIWINDOWINFO (Windows 7, 10240: its first 40 bytes),
    // so the cached attributes, HLSURF, redirection style and surface size follow at +156..+187 (Windows 7: +60..+91), and a
    // resize DComp SynchronizationObject handle (win32kfull CheckAndProcessWindowResizeComplete 0x1C0269ECC ->
    // DwmAsyncUpdateSprite 0x1C0104D40) at +188 (arg4: read by ResizeSyncOf before the tail is truncated, then committed
    // and closed by Imports.cpp). The flags (+12) are 19041's sprite flags; the sender clears 0x100, which
    // DwmAsyncProcessSurfaceComplete sets on the UpdateSprites a resize held back (the same message).
    { K, A, 0x40000006, 196, 0x40000006,  92, OpSprite, 60, 96, 12, 188 },
    { K, A, 0x40000007,  16, 0x40000007,   0, OpRename },      // ShowSprite
    { K, A, 0x40000008,  28, 0x40000008,   0, OpRename },      // IconChange -> udwm (guess, as on 10240: same layout)
    { K, A, 0x40000009,  12, 0x40000009,   0, OpRename },      // TextChange -> udwm
    { K, A, 0x4000000A,   4, 0x4000000A,   0, OpRename },      // wallpaper -> dwm.exe NotifySettingsChange(2)
    { K, A, 0x4000000B,   4, 0x4000000B,   0, OpRename },      // window shadows -> dwm.exe
    { K, A, 0x4000000C,  16, 0x4000000C,   0, OpRename },      // ActivationChange
    // Desktops, as on 10240 (Messages10240.inl). Every sender names a desktop by ***(tagDESKTOP + 8) (19041's
    // DesktopCreate 0x1C009F8A0, DesktopFree 0x1C00A0531, DesktopSwitch 0x1C00B0DA7, ChildCreate 0x1C003B37C); 10240 by
    // tagDESKTOP+0x28. On the s1 tape the three desktops' ids agree across DesktopCreate, ChildCreate and ShellWindowChange.
    { K, A, 0x4000000D,  20, 0x4000000E,  12, OpShellWindowChange, 12 },
    { K, A, 0x4000000E,  12,          0,   0, OpDrop },        // DesktopCreate
    { K, A, 0x40000010,  12,          0,   0, OpDesktopFree }, // DesktopFree
    // ChildCreate: +0..+99 as 10240's (the window flags at +96, the desktop id at +88), then the creating process's id at
    // +100 and its sequence number at +104, which Windows 7 has no field for.
    { K, A, 0x40000011, 112, 0x4F000023,  56, OpChildCreate, 96, 88 },
    { K, A, 0x40000012,  32, 0x40000011,  28, OpResize },      // ChildLink: + ZBID at +28
    { K, A, 0x40000013,  20, 0x40000012,   0, OpRename },      // ChildUnlink
    { K, A, 0x40000014,  12, 0x40000013,   0, OpRename },      // ChildDestroy
    { K, A, 0x40000015,  64, 0x40000014,   0, OpRename },      // ChildMoveSize = Win7 DwmChildRectChange
    { K, A, 0x40000016,  20, 0x40000015,   0, OpRename },      // ChildStyleChange
    // 19041 has no ChildClipRgnChange (10240's 0x17); it sends visible regions instead (0x81, 0x82 below).
    { K, A, 0x40000017,  16,          0,   0, OpDrop },        // ChildZBandChange
    { K, A, 0x4000001B,  12, 0x4000001A,   0, OpRename },      // TopLevelMouseLeave -> udwm MouseLeaveWindow
    // SetChildRootVisual (win32kbase NtDCompositionSetChildRootVisual 0x1C01C7D90): the window at +4 and, at +12, a
    // visual's handle that CompositionObject::OpenDwmHandle opened in this process (or 0). DirectComposition: P4.
    { K, A, 0x4000001D,  20,          0,   0, OpDropHandle, 12 },
    { K, A, 0x4000002A, c_cbAny, 0x40000029, 0, OpAttribute }, // SetCompositionAttribute (10240's layout)
    { K, A, 0x4000002B,  96, 0x4F00001E,   0, OpRename },      // SetTransition (10240's layout; Messages10240.inl)
    { K, A, 0x4000002C,  16, 0x4000002C,   0, OpRename },      // AnimationChange -> udwm
    { K, A, 0x40000031,   4,          0,   0, OpDrop },        // NotifySessionConnected
    // GhostChange (win32kfull DwmAsyncGhostChange 0x1C0004AF0, its caller xxxShowGhostWindow 0x1C0004016): the hung
    // window at +4 and its ghost at +12, as Windows 7's.
    { K, A, 0x40000032,  20, 0x40000034,   0, OpRename },
    // SignalGhost (win32kfull DwmAsyncSignalGhost 0x1C0003AE8; sync 0x1C027224C, a crashed window): Windows 7's
    // GHOSTINFO (dwm.md section 7), read at the same offsets by 19041's dwmghost CGhostMgr::HandleRequest 0x180006024.
    { K, A, 0x40000034,  40, 0x40000036,   0, OpRename },
    { K, A, 0x40000035,  20, 0x40000037,   0, OpRename },      // OwnerChange
    { K, A, 0x40000036,   4, 0x4000003A,   0, OpRename },      // DisplayModeChange -> dwm.exe OnDisplayChange
    { K, A, 0x40000037,   8,          0,   0, OpDrop },        // NotifyRotationModeChange
    // DxBindSwapChain (win32kfull CSwapChainProp::NotifyDwm 0x1C0159300): {hwnd +4, a handle that
    // DxgkOpenDwmHandleForCompositionObjectReference opened in this process +12}, 10240's layout. OpenDWM's own message
    // (dwmredir/src/RedirectionCommands.h, c_uOpenDwmDxBindCompositionSurface), as on 10240.
    { K, A, 0x4000003A,  20, 0x4F000019,   0, OpRename },
    // SendTouchContacts. Dropped explicitly: Windows 7's 0x4000003F is another message.
    { K, A, 0x4000003F, c_cbAny,      0,   0, OpDrop },
    // DirectComposition (P4). CreateDCompositionHwndTarget's +16 (0x1C011D07C, 0x1C0195088) and the shared visuals' handles
    // (RegisterSharedThumbnailVisual's +81, win32kbase NtDCompositionRegisterThumbnailVisual 0x1C0003C00;
    // RegisterSharedVirtualDesktopVisual's +20, NtDCompositionRegisterVirtualDesktopVisual 0x1C01C7C50) were opened in this
    // process by CompositionObject::OpenDwmHandle. Same layouts as 10240 (Messages10240.inl).
    { K, A, 0x40000044,  24, 0x4F000011,   0, OpRename },      // CreateDCompositionHwndTarget
    { K, A, 0x40000045,  16, 0x4F000012,   0, OpRename },      // DestroyDCompositionHwndTarget
    { K, A, 0x4000004F,  89, 0x4F000013,   0, OpRename },      // RegisterSharedThumbnailVisual
    { K, A, 0x40000050,  28, 0x4F000015,   0, OpRename },      // RegisterSharedVirtualDesktopVisual
    // Dropped explicitly because Win7 gives the id another meaning (dwm.exe's fatal OnTriggeredInfoNotification).
    { K, A, 0x40000046, c_cbAny,      0,   0, OpDrop },
    { K, A, 0x40000049, c_cbAny,      0,   0, OpDrop },        // UpdateDefaultDesktopThumbnail
    // NotifySpriteDPIChange (win32kfull DwmAsyncNotifySpriteDPIChange 0x1C00D3854): the sprite at +4, then tagDPIINFO
    // (InitializeDPIINFO 0x1C00D36F4). OpenDWM's window DPI, which is it without the monitor's DPI at +20.
    { K, A, 0x40000052,  52, 0x4F000026,  48, OpExcise, 20, 4 },
    { K, A, 0x40000055,  12,          0,   0, OpDrop },        // NotifyDigitizerActiveContacts
    { K, A, 0x40000056,  16,          0,   0, OpDrop },        // NotifyInputActivity
    // EditionUpdateCursorAsync -> udwm MitHitTest::RequestCursorUpdate (signals NtMITGetCursorUpdateHandle).
    { K, A, 0x40000057,   4, 0x4F000024,   0, OpRename },
    // The magnifier (docs/magnifier-plan.md §9): 10240's messages (Messages10240.inl, docs/magnifier-plan.md §3), each
    // up by one, in 10240's layouts (win32kfull DwmAsyncMagn* 0x1C02709D4-0x1C02714C4; 19041 udwm
    // CMagnifierControl::OnMagnifierApiMessage 0x18008C07C reads them at 10240's offsets). The sender's desktop id is
    // cut, as on 10240.
    { K, A, 0x4000005F,  24, 0x40000047,  16, OpExcise, 12, 8 },     // MagnCreate: the flag follows at +20
    { K, A, 0x40000060,  20, 0x40000048,  12, OpExcise, 12, 8 },     // MagnDestroy
    { K, A, 0x40000061, 120, 0x40000049, 112, OpExcise, 12, 8 },     // MagnSetWindowColorTransform
    { K, A, 0x40000062, 232, 0x4000004A, 232, OpExcise, 224, 8 },    // MagnSetWindowFilterList: the desktop id in slot 26
    // MagnSetWindowSharedTextures and MagnSetSlicerDestinationTextures (0x1C0271394, 0x1C027103C): 10240's entries.
    { K, A, 0x40000063, 232, 0x4000004B, 224, OpMagnifierTextures, 32, 32 },
    { K, A, 0x40000066, 112, 0x4000004E, 104, OpExcise, 4, 8 },      // MagnSetDesktopColorTransform
    { K, A, 0x40000067,  28, 0x4000004F,  20, OpExcise, 4, 8 },      // MagnSetDesktopTransform: factor, x, y follow
    // MagnSetWindowSlicer: OpenDWM's slicer (udwm DwmMessages.h, DWMCMD_OPENDWM_MAGNIFIER_SETSLICER), as on 10240.
    // 19041's own udwm only checks the window: its DWM no longer slices (sliceprobe on the VM: 0 slices, the textures
    // an ordinary capture; docs/magnifier-plan.md §9).
    { K, A, 0x40000069,  44, 0x4F000017,  36, OpExcise, 12, 8 },
    // SetDesktopColorTransform (win32kfull 0x1C0271D00, from user32's function of that name, which the colour filters
    // use): the desktop id at +4, then the 5x5 matrix, as MagnSetDesktopColorTransform. The filter holds beside the
    // magnifier's own effect, so it is OpenDWM's own message (udwm DwmMessages.h, DWMCMD_OPENDWM_SETDESKTOPCOLORFILTER).
    { K, A, 0x4000006C, 112, 0x4F000025, 104, OpExcise, 4, 8 },
    // New in 19041 and dropped: the lens's and the desktop's sampling mode (MagSetLensUseBitmapSmoothing,
    // MagSetFullscreenUseBitmapSmoothing: linear, Windows 7's, or an edge-smoothing xBR shader, dwmcore
    // CResampleLayer::RenderXBR 0x180192EE0), and the offsets the DWM updates itself (Magnify.exe UpdateDWMRenderMode
    // 0x14000E218: in its "mouse pointer centred" mode 19041's udwm follows the software cursor; Magnify.exe sends its
    // own offsets all the same, which OpenDWM applies).
    { K, A, 0x4000006A,  24,          0,   0, OpDrop },        // MagnSetSamplingMode
    { K, A, 0x4000006B,  16,          0,   0, OpDrop },        // MagnSetDesktopSamplingMode
    { K, A, 0x4000006D,  16,          0,   0, OpDrop },        // MagnSetDesktopMagnifierOffsetsDWMUpdated
    { K, A, 0x4000006E,  24,          0,   0, OpDrop },        // MagnSetFullscreenMagnifierOffsetsDWMUpdated
    { K, A, 0x40000068,  40, 0x40000050,   0, OpRename },      // SendWindowArrangingData -> udwm (guess, as on 10240)
    { K, A, 0x40000070,   4,          0,   0, OpDrop },        // CancelRotationDelay
    // Visible regions (CVisRgnTrackerProp::UpdateTrackerRegion): 19041 removed ChildClipRgnChange (10240's 0x17) and
    // sends type 2 (the window's hrgnClip, from SelectWindowRgn 0x1C007A934 -> DirtyVisRgnTrackers) through
    // UpdateVisRgn (28 + 16n bytes: hwnd +4, iFirst +12, cTotal +16, type +20, cChunk +24) and UpdateLargeVisRgn
    // (24 bytes: hwnd +4, HRGN +12 whose owner win32k set to this process at 0x1C01A814F, type +20) instead
    // (19041 dwmredir UpdateVisRgnClip 0x180003924). Once the final chunk arrives, types 0 and 1 (the visible region of
    // the window's topmost and bottom DComp target) become OpenDWM's 0x4F000027, with the region unless it is in several
    // chunks or an HRGN (more than 27 rectangles), and type 2 Windows 7's ChildClipRgnChange (0x40000016, 12 bytes).
    // UpdateLargeVisRgn's region (+12) is always deleted by Imports.cpp (RegionToDelete).
    { K, A, 0x40000081, c_cbAny, 0x40000016, 12, OpVisRgn, 20, 2,  0, 12 },
    { K, A, 0x40000082,  24,     0x40000016, 12, OpVisRgn, 20, 2, 12,  0 },
    { K, A, 0x80000008,  12, 0x8000000A,   0, OpRename },      // SnapshotWindow
    // 10240's RecreateDisplaySet (0x8000000B) has no receiver in 19041's dwmredir, udwm or dwm.exe: no row.

    // ---- Kernel, sync (LpcSendWaitReceivePort(port, 0x20000, ...): the sender blocks until the reply, and its buffer
    // holds the request's size, so every reply below is no longer than its request) ----
    { K, S, 0x40000001,  12, 0x40000001,  12, OpSyncToAsync }, // NotifyMinimizing -> udwm WindowMinimizing (async on Win7)
    { K, S, 0x4000000F,  16, 0x4F000010,  16, OpDesktopSwitch },
    { K, S, 0x40000018,  52, 0x40000017,   0, OpRename },      // HitTestQuery -> udwm (10240's layout)
    { K, S, 0x40000019, 156, 0x40000018,   0, OpRename },      // GetTitleBarInfo -> udwm (10240's layout)
    { K, S, 0x4000001C,   4,          0,   0, OpAnswerEcho },  // queue flush: the reply is the point
    { K, S, 0x4000002A, c_cbAny, 0x40000029, 0, OpAttribute }, // GetCompositionAttribute -> udwm GetWindowAttribute
    { K, S, 0x40000034,  40, 0x40000036,   0, OpRename },      // SignalGhost: a crashed window (see the async row)
    // CaptureSurfaceBits: 10240's request without its flags at +48 (+4 the scale, +12 x, y, cx, cy, format, +32 the
    // driver's value, +40 a window). Windows 7's request and reply as on 10240 (Messages10240.inl); the sender reads a
    // 20-byte reply's +4, +8 and +12.
    { K, S, 0x80000006,  48, 0x80000007,  20, OpCaptureBits, 12, 40 },
    { K, S, 0x80000009,   8, 0x80000011,   4, OpResize },      // FlushForceRenderAndWaitForBatch -> AsyncFlush
    // MagnUpdateWindowSharedTextures (0x1C0272020): 10240's request and reply (Messages10240.inl), so OpenDWM's
    // capture (udwm DWMCMD_OPENDWM_MAGNIFIER_CAPTURERTBITS), as on 10240. 19041's udwm writes a 44-byte reply too
    // (CMagnifierControl::OnMagnifierSyncApiMessage 0x18008C994), no longer than the request.
    { K, S, 0x40000064,  76, 0x4F000018,  68, OpExcise, 56, 8 },
    // Later servicing (after 19041.4894; seen in 19045.6328) relays five dwmapi requests through the kernel:
    // win32kbase NtDCompositionSendDwmLpcMessage (19045 0x1C00CDE80) sends a client's request of at most 32 bytes, its
    // handles duplicated into this process, as a kernel sync request with the client's id (docs/win10-19041-plan.md
    // §7, Revisions). 19041's dwmapi sends the same ids itself, which a user request without a row answers E_NOTIMPL;
    // relayed, they get the same answer instead of an echo: RegisterSwapchainRenderTarget (its reply's 4 bytes),
    // AddSharedProjectedShadowCaster and Begin{Window,Display,VirtualMonitor}Capture. (guess) The relay hands the reply
    // back as it would a DWM's; the LTSC VM's kernel has no relay, so this is not seen yet.
    { K, S, 0x4000004A, c_cbAny,      0,  12, OpAnswerNotImpl },
    { K, S, 0x40000076, c_cbAny,      0,   8, OpAnswerNotImpl },
    { K, S, 0x40000079, c_cbAny,      0,   8, OpAnswerNotImpl },
    { K, S, 0x4000007A, c_cbAny,      0,   8, OpAnswerNotImpl },
    { K, S, 0x4000007E, c_cbAny,      0,   8, OpAnswerNotImpl },

    // ---- User (Windows' own 19041 dwmapi), sync or async ----
    // 10240's rows (Messages10240.inl) with 19041's ids and sizes (docs/win10-19041-plan.md §7 Q4), each compared with
    // 10240's sender (19041 dwmapi.dll, 19041.4355; the thumbnail rows also with the LTSC VM's 19041.7811, whose ids
    // and sizes are the same). A user request's payload follows the 8-byte id and HRESULT and
    // starts with the id again (the s1 tape: 0x1A, 0x21, 0x53, 0x80000009). A row named "(guess)" has 10240's size,
    // and its layout is taken to be 10240's.
    { U, S, 0x4000001A,  36, 0x40000019,   0, OpRename },      // DwmExtendFrameIntoClientArea (0x180002C90; s1)
    { U, S, 0x40000021,  36, 0x40000020,   0, OpRename },      // DwmEnableBlurBehindWindow (s1)
    { U, AS, 0x40000018, c_cbAny, 0x40000017, 0, OpRename },   // DwmDefWindowProc 0x180002100: 10240's 52 bytes
    { U, AS, 0x4000001B, c_cbAny, 0x4000001A, 0, OpRename },   // DwmDefWindowProc: 10240's 12 bytes
    { U, AS, 0x4000001E, c_cbAny, 0x4000001D, 0, OpRename },   // DwmpRegisterThumbnail 0x180014D90: 10240's 36 bytes
    { U, AS, 0x4000001F, c_cbAny, 0x4000001E, 0, OpRename },   // DwmUpdateThumbnailProperties 0x180014940: 57
    { U, AS, 0x40000020, c_cbAny, 0x4000001F, 0, OpRename },   // DwmUnregisterThumbnail 0x180003900: 12
    { U, AS, 0x40000022, c_cbAny, 0x40000021, 0, OpRename },   // DwmQueryThumbnailSourceSize 0x180014090: 20
    // DwmpSetColorizationParameters (0x180002740): seven DWORDs after the id, the last two not Windows 7's (udwm
    // CWindowList::SetColorizationParameters), and an eighth that 19041's udwm reads as a mode (0x18003DA5C: +32), where
    // Windows 7 has the "do not save" flag: cut, and the flag is 0.
    // 19041's dwmapi has no DwmpGetColorizationParameters (10240's 0x29).
    { U, AS, 0x40000028,  44, 0x40000027,  44, OpExcise, 40, 4 },
    { U, AS, 0x4000002D, c_cbAny, 0x4000002D, 0, OpRename },   // DwmEnableMMCSS
    { U, AS, 0x40000033, c_cbAny, 0x40000035, 0, OpRename },   // DwmpGetGlobalState
    { U, S, 0x40000023,  32, 0x4F000014,   0, OpRename },      // DwmpQueryWindowThumbnailSourceSize 0x1800062A0
    { U, S, 0x40000051,  60, 0x4F000016,   0, OpRename },      // DwmpUpdateSharedVirtualDesktopVisual 0x1800157F0
    { U, S, 0x40000072,  36, 0x4F00001B,   0, OpRename },      // DwmpUpdateAccentBlurRect 0x180001D30
    { U, S, 0x40000047,  56, 0x4F00001C,   0, OpRename },      // DwmpBeginTransitionRequest* (guess)
    { U, A, 0x40000048,  16, 0x4F00001D,   0, OpRename },      // DwmpEndTransitionRequest (guess)
    { U, S, 0x4000006F,  72, 0x4F000020,   0, OpRename },      // DwmpTransitionBitmap (guess)
    // DwmpSetImmersiveIconic without a bitmap (0x180015110: the id from __xmm@...40000054, 16 bytes after the id and
    // HRESULT); with one it sends 0x40000039, DwmSetIconicThumbnail's.
    { U, S, 0x40000054,  24, 0x4F000021,   0, OpRename },
    { U, A, 0x40000053,  20, 0x4F000022,   0, OpRename },      // DwmpSetImmersiveIconicNotifyWindow (s1)
    { U, AS, 0x40000038,  56, 0x4000003D,  40, OpResize },     // DwmpActivateLivePreview 0x180012110
    { U, AS, 0x40000039, c_cbAny, 0x4000003E, 0, OpRename },   // DwmSetIconicThumbnail
    { U, AS, 0x4000003C, c_cbAny, 0x40000041, 0, OpRename },   // DwmSetIconicLivePreviewBitmap
    { U, AS, 0x4000003D, c_cbAny, 0x40000042, 0, OpRename },   // DwmInvalidateIconicBitmaps
    { U, S, 0x80000009,  16, 0x80000011,  12, OpResize },      // DwmFlush 0x180003850 (s1) -> AsyncFlush
    // Not here: 10240's DwmpEnableDDASupport (dcomp.dll's on 19041), DwmpGetColorizationParameters, and the DX
    // redirection's 0x80000001 and 0x80000003-5 (19041's dwmapi sends only 0x80000002, which 10240's table has no row
    // for either). A request without a row is answered E_NOTIMPL, a datagram dropped.

    // ---- User (dwminit, in winlogon): 10240's three (docs/win10-19041-plan.md §7 Q4; Messages10240.inl) ----
    { U, A, 0x20000002, c_cbAny, 0x4000002F, 16, OpSettingsChange, 0x11B, 12 },
    { U, S, 0x20000003, c_cbAny, 0x4000002F, 16, OpSettingsChange, 0x11B, 0 },
    { U, S, 0x20000001, c_cbAny, 0xF0000000, 8, OpSyncToAsync },
};

// The sprite flags (_DWMREDIR_SPRITEFLAGS: CreateSprite +36, UpdateSprite +12), 19041's bit -> Windows 7's. 19041
// has no bit for Windows 7's 0x08 (the sprite clipped out: CMilWindowContext::RefreshSpriteClip; 19041's
// CWindowContext::RefreshSpriteClip 0x180003D90 reads no flag), and the bits above it are one lower: 19041's dwmredir
// reads 0x08 as a new surface (CWindowContext::UpdateSprite 0x180006120; Windows 7: 0x10), 0x10 as a write-to-screen
// sprite (CWindowContext::DirtySprite 0x180008B90; 0x20), 0x20 as the compositing mode (UpdateSprite; 0x40) and 0x40 as
// protected content (CWindowManager::CreateSprite 0x180003064, UpdateSprite; 0x80). 0x100 (an UpdateSprite a resize held
// back until the window's paint was in) and 0x200 (a layout-synchronized window starts a resize; nothing else in the
// message counts) are new, and become OpenDWM's own (dwmredir/src/RedirectionCommands.h, OpenDwmSpriteFlags). Read as
// Windows 7's, the flags gave no window but the desktop its redirection surface (takeover g1, 2026-12-13): on the s1 tape
// 0x10 is set only in the desktop's UpdateSprites, where it is 19041's write-to-screen bit.
const BYTE c_rgSpriteBits19041[] =
{
    0, 1, 2,                                // 0x01 visible, 0x02 non-client rendering, 0x04 (guess: read by neither)
    4, 5, 6, 7,                             // 0x08-0x40: up by one
    0xFF,                                   // 0x80: none
    30, 31,                                 // 0x100 OpenDwmSpriteFlags::SurfaceComplete, 0x200 SynchronizedLayout
};

// The kernel composition attributes (WCA_*), 19041's number -> Windows 7's. 1-22 are 10240's (19041 dwmredir
// CWindowContext::SetWindowAttribute; docs/win10-19041-plan.md §7 Q7), so the map is 10240's. 19041's new 23
// (holographic), 24 (exclude from DDA), 25 (passive update mode) and 26 (dark-mode colours) change nothing Windows 7
// draws: past the map's end, they are dropped.
const BYTE c_rgAttributes19041[] =
{
    0, 1, 2, 3, 4, 5, 6, 7,                 // 0-7: unchanged
    9, 10, 11, 12, 13, 14, 15, 16, 17,      // 8-16: up by one
    c_attributeCloaked,                     // 17
    c_attributeNone,                        // 18
    c_attributeAccentPolicy,                // 19
};
