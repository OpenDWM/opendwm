// PORT10: the message table of Windows 10 build 10240 (Translate.h; docs/win10-plan.md §6 "translation table").
// Included once, by Translate.cpp, which defines the row format and lists this table with the builds it covers.
//
// Offsets are from the message id (+0x28 of the PORT_MESSAGE) for kernel messages, as in
// dwmredir/src/RedirectionCommands.h. A user message has the id at +0x28, the reply HRESULT at +0x2C and its payload
// from +0x30; DataLength counts from the id.
//
// 10240 addresses: dwmredir 0x180004CF0 ProcessKernelOnlyAsyncLpc, 0x1800058CC ProcessKernelOnlySyncLpc,
// 0x180005ADC ProcessSyncLpc, 0x1800077F0 CWindowContext::SetWindowAttribute; udwm 0x18002FE60 ProcessAsyncDwmMessage,
// 0x18002F780 ProcessSyncDwmMessage; win32kfull 0x1C00D866C DwmAsyncChildCreate, 0x1C0136AB8 DwmAsyncShellWindowChange.
//
// Every row was read from the 10240 binaries; (guess) marks one whose layout is assumed equal because the size is.
//   { source, kind, 10240 id, 10240 DataLength, Win7 id, Win7 DataLength, op[, arg[, arg2]] }

const Row c_rgMessages10240[] =
{
    // ---- Kernel, async (win32kfull DwmAsync*) ----
    { K, A, 0x40000002,  96, 0x40000002,  84, OpResize },      // CreateSprite: tagMINIWINDOWINFO grew 44 -> 56 at its end
    { K, A, 0x40000003,  12, 0x40000003,   0, OpRename },      // DestroySprite
    { K, A, 0x40000004,  24, 0x40000004,   0, OpRename },      // DirtySprite
    { K, A, 0x40000005,  20, 0x40000005,   0, OpRename },      // ZorderSprite
    { K, A, 0x40000006,  92, 0x40000006,   0, OpRename },      // UpdateSprite (same offsets, 10240 dwmredir)
    { K, A, 0x40000007,  16, 0x40000007,   0, OpRename },      // ShowSprite
    { K, A, 0x40000008,  28, 0x40000008,   0, OpRename },      // IconChange -> udwm (guess: same layout)
    { K, A, 0x40000009,  12, 0x40000009,   0, OpRename },      // TextChange -> udwm
    { K, A, 0x4000000A,   4, 0x4000000A,   0, OpRename },      // wallpaper -> dwm.exe NotifySettingsChange(2)
    { K, A, 0x4000000B,   4, 0x4000000B,   0, OpRename },      // window shadows -> dwm.exe
    { K, A, 0x4000000C,  16, 0x4000000C,   0, OpRename },      // ActivationChange
    // ShellWindowChange (win32kfull 0x1C0136AB8 DwmAsyncShellWindowChange: the window at +4, + the desktop id at +12).
    // One per desktop when the DWM starts, the user's first (the s1 tape: Progman for desktop 4, then none for 3 and 2).
    { K, A, 0x4000000D,  20, 0x4000000E,  12, OpShellWindowChange, 12 },
    // Desktops (win32kfull 0x1C013706C DwmAsyncDesktopCreate, 0x1C0119024 DwmAsyncDesktopFree: the desktop id,
    // tagDESKTOP+0x28, at +4). 10240 composes every desktop of the window station; Windows 7 one at a time. Create says
    // nothing the desktop window's ChildCreate does not; Free forgets the desktop. (Win7's 0x10 is ChildCreate.)
    { K, A, 0x4000000E,  12,          0,   0, OpDrop },        // DesktopCreate
    { K, A, 0x40000010,  12,          0,   0, OpDesktopFree }, // DesktopFree
    // ChildCreate: +0..+47 keep their offsets; 10240 sends the raw tagWND flags (+0x120) at +96, where Win7's win32k
    // sent fDpiAware at +48 (win32k 0xFFFFF97FFF15A293's caller). (guess) that the bit keeps its meaning on 10240.
    // +88 is the desktop id (10240 dwmredir CWindowManager::NotifyChildCreate 0x1800043C0's ninth argument); a window
    // without a parent is that desktop's window (three on the s1 tape, one per DesktopCreate).
    // The flags are the window's ExStyle2 (its later changes come as ChildStyleChange's index 0xF0000000), whose
    // 0x400000 marks an immersive window (10240 udwm CWindowData::IsImmersiveWindow 0x180017EE0): they go on, in
    // OpenDWM's ChildCreate 0x4F000023, Windows 7's 52 bytes and the flags at +52 (docs/dwmapi-stubs-plan.md §3.4).
    { K, A, 0x40000011, 100, 0x4F000023,  56, OpChildCreate, 96, 88 },
    { K, A, 0x40000012,  32, 0x40000011,  28, OpResize },      // ChildLink: + ZBID at +28
    { K, A, 0x40000013,  20, 0x40000012,   0, OpRename },      // ChildUnlink
    { K, A, 0x40000014,  12, 0x40000013,   0, OpRename },      // ChildDestroy
    { K, A, 0x40000015,  64, 0x40000014,   0, OpRename },      // ChildMoveSize = Win7 DwmChildRectChange
    { K, A, 0x40000016,  20, 0x40000015,   0, OpRename },      // ChildStyleChange
    { K, A, 0x40000017,  12, 0x40000016,   0, OpRename },      // ChildClipRgnChange
    { K, A, 0x40000018,  16,          0,   0, OpDrop },        // ChildZBandChange
    { K, A, 0x4000001C,  12, 0x4000001A,   0, OpRename },      // TopLevelMouseLeave -> udwm MouseLeaveWindow
    { K, A, 0x4000002A, c_cbAny, 0x40000029, 0, OpAttribute }, // SetCompositionAttribute (> 24, +20 data size)
    // SetTransition (win32kfull, from user32's SetWindowCompositionTransition, 10240 dwmapi #139/#141/#180): the window
    // at +4, its transition target at +12, five rectangles from +16 (10240 dwmredir CWindowManager::SetWindowTransition
    // 0x18000D670, udwm CAnimationScheduler::OnWindowTransitionTargetChanged 0x18000C710). Windows 7 has no transitions:
    // OpenDWM's own message, the same layout (udwm DwmMessages.h, DWMCMD_OPENDWM_WINDOWTRANSITION; docs/dwmapi-stubs-
    // plan.md section 3.2).
    { K, A, 0x4000002B,  96, 0x4F00001E,   0, OpRename },
    { K, A, 0x4000002C,  16, 0x4000002C,   0, OpRename },      // AnimationChange -> udwm
    // GhostChange (win32kfull 0x1C0106F2B): the hung window at +4 and its ghost at +12, as Windows 7's.
    { K, A, 0x40000032,  20, 0x40000034,   0, OpRename },
    // SignalGhost: Windows 7's GHOSTINFO (dwm.md section 7), read at the same offsets by 10240's dwmghost
    // CGhostMgr::HandleRequest 0x180006888. Sync for a crashed window (the row below).
    { K, A, 0x40000034,  40, 0x40000036,   0, OpRename },
    { K, A, 0x40000035,  20, 0x40000037,   0, OpRename },      // OwnerChange
    // DisplayModeChange (win32kfull DwmAsyncNotifyDisplayModeChange 0x1C00F4D70: the id alone), from win32kbase
    // xxxResetDisplayDevice 0x1C00064B0 where Windows 7's win32k sent 0x4000003A (xxxResetDisplayDevice, after
    // CreateBitmapStrip), and from PowerOnMonitor 0x1C0005A90; 10240's dwm.exe answers it with HandleDisplayModeChange
    // (0x1400012B0). Ours with OnDisplayChange, which clears a render-thread failure and decides on composition again:
    // when a session comes back to the console from Remote Desktop or a disconnection, its display set changes twice,
    // and this is what turns composition back on (docs/win10-plan.md §6, 2026-11-27, Remote Desktop).
    { K, A, 0x40000036,   4, 0x4000003A,   0, OpRename },
    // DxBindSwapChain (win32kfull DwmAsyncDxBindSwapChain 0x1C0109A14: {hwnd +4, handle +12}): on 10240 the handle is
    // a composition surface's (a D3D9Ex FlipEx swap chain's, win32kbase CFlipExBuffer), opened in the DWM's process
    // (CSwapChainProp::NotifyDwm 0x1C01098FC -> CompositionObject::OpenDwmHandle), which 10240's dwmredir shows as the
    // window's content (CWindowContext::DxBindSwapChain 0x18000C2BC -> WindowNode_SetCompositionSurface). Windows 7's
    // names an SfmDx swap chain, which 10240 does not have (renamed to it, the frame failed: docs/win10-plan.md §6,
    // 2026-11-25). OpenDWM's own message, the same layout (dwmredir/src/RedirectionCommands.h,
    // c_uOpenDwmDxBindCompositionSurface): dwmredir shows the surface as 10240's does, and the stack closes the handle
    // (docs/win10-plan.md §4, "Windowed DX content on 10240").
    { K, A, 0x4000003A,  20, 0x4F000019,   0, OpRename },      // DxBindSwapChain
    { K, A, 0x40000067,  40, 0x40000050,   0, OpRename },      // SendWindowArrangingData -> udwm (guess)
    { K, A, 0x8000000A,  12, 0x8000000A,   0, OpRename },      // SnapshotWindow
    { K, A, 0x8000000B,   4, 0x8000000B,   0, OpRename },      // RecreateDisplaySet
    // Dropped explicitly because Win7 gives the id another meaning: 0x40000046 is dwm.exe's fatal
    // OnTriggeredInfoNotification on Win7; on 10240 it is a 4-byte kernel notification.
    { K, A, 0x40000046, c_cbAny,      0,   0, OpDrop },
    // 10240-only notifications (tools/win10/msgmap.py), for features out of scope (docs/win10-plan.md §1).
    { K, A, 0x40000037,   8,          0,   0, OpDrop },        // NotifyRotationModeChange
    // DirectComposition (docs/dcomp-plan.md): hwnd targets (D2f) and DWM content in the shell's tree (D5). Three carry a
    // handle that win32kbase opened in this process (CompositionObject::OpenDwmHandle): CreateDCompositionHwndTarget
    // (win32kbase DwmAsyncCreateDCompositionHwndTarget 0x1C0006B30: +4 HWND, +0xC topmost, +0x10 the target's system
    // visual), RegisterSharedThumbnailVisual (win32kfull DwmAsyncRegisterSharedThumbnailVisual 0x1C0008138: +4 the
    // destination, +12 the source, +20 the desktop flag, +24 the notify flag, +28 DWM_THUMBNAIL_PROPERTIES, +73 the id,
    // +81 the thumbnail's shared visual) and RegisterSharedVirtualDesktopVisual (0x1C0261320: +4 HWND, +12 the id, +20 the
    // shared visual). Each becomes OpenDWM's own message, the same layout (dwmredir/src/RedirectionCommands.h: 0x4F000011,
    // 0x4F000013 and 0x4F000015 with the handle, which dwmredir passes on and whoever drops the message closes;
    // 0x4F000012). win32k re-announces every target to a DWM that starts later (Qd4).
    { K, A, 0x40000044,  24, 0x4F000011,   0, OpRename },      // CreateDCompositionHwndTarget
    { K, A, 0x40000045,  16, 0x4F000012,   0, OpRename },      // DestroyDCompositionHwndTarget
    { K, A, 0x40000049, c_cbAny,      0,   0, OpDrop },        // UpdateDefaultDesktopThumbnail
    { K, A, 0x40000050,  89, 0x4F000013,   0, OpRename },      // RegisterSharedThumbnailVisual (D5a)
    { K, A, 0x40000051,  28, 0x4F000015,   0, OpRename },      // RegisterSharedVirtualDesktopVisual (D5b)
    // NotifySpriteDPIChange (win32kfull UpdateWindowSpriteDPI 0x1C0042948): the sprite at +4, the awareness at +12, the
    // monitor's DPI at +16, its origin in the window's coordinates at +20 and in pixels at +28, and at +36 whether a
    // per-monitor window has non-client scaling.
    { K, A, 0x40000053,  40, 0x4F000026,  48, OpWindowDpi },
    { K, A, 0x40000056,  12,          0,   0, OpDrop },        // NotifyDigitizerActiveContacts
    { K, A, 0x40000057,  16,          0,   0, OpDrop },        // NotifyInputActivity
    // The magnifier (docs/magnifier-plan.md §3; win32kfull DwmAsyncMagn* 0x1C02609C4-0x1C02610D8, udwm
    // CMagnifierControl::OnMagnifierApiMessage 0x1800730C8). 10240 adds the sender's desktop id (tagDESKTOP+0x28), at +4
    // in the desktop-wide messages and at +12 in the per-window ones; 10240's udwm reads none, and it is cut here.
    { K, A, 0x4000005E,  24, 0x40000047,  16, OpExcise, 12, 8 },     // MagnCreate: the flag follows at +20
    { K, A, 0x4000005F,  20, 0x40000048,  12, OpExcise, 12, 8 },     // MagnDestroy
    { K, A, 0x40000060, 120, 0x40000049, 112, OpExcise, 12, 8 },     // MagnSetWindowColorTransform
    // MagnSetWindowFilterList: the window at +8, the two counts, then at most 25 windows (Windows 7: 26); the desktop id
    // in Windows 7's 26th slot, which is left empty.
    { K, A, 0x40000061, 232, 0x4000004A, 232, OpExcise, 224, 8 },
    // MagnSetWindowSharedTextures and MagnSetSlicerDestinationTextures: at most 6 entries of 32 bytes from +32, each
    // {shared handle, adapter LUID, HMONITOR} as Windows 7's (at most 8 of 24) and a DWORD, a stereo eye (the slicer's
    // sender 0x1C0260CB4 sends 2 for a client entry with bit 0 of its flags set; docs/magnifier-plan.md §8.2), which
    // OpMagnifierTextures drops; the desktop id at +224.
    { K, A, 0x40000062, 232, 0x4000004B, 224, OpMagnifierTextures, 32, 32 },
    { K, A, 0x40000065, 112, 0x4000004E, 104, OpExcise, 4, 8 },      // MagnSetDesktopColorTransform
    { K, A, 0x40000066,  28, 0x4000004F,  20, OpExcise, 4, 8 },      // MagnSetDesktopTransform: factor, x, y follow
    // MagnSetWindowSlicer (0x1C02610D8; docs/magnifier-plan.md §8): the window at +4, the desktop id at +12, then
    // {left, top, right, bottom, slices, frames between}. Windows 7 has no slicer: OpenDWM's own message
    // (udwm DwmMessages.h, DWMCMD_OPENDWM_MAGNIFIER_SETSLICER), the desktop id cut.
    { K, A, 0x40000068,  44, 0x4F000017,  36, OpExcise, 12, 8 },
    { K, A, 0x4000006A,   4,          0,   0, OpDrop },        // CancelRotationDelay

    // ---- Kernel, sync (LpcRequestWaitReplyPort: the sender blocks until the reply) ----
    { K, S, 0x40000001,  12, 0x40000001,  12, OpSyncToAsync }, // NotifyMinimizing -> udwm WindowMinimizing (async on Win7)
    // DesktopSwitch (win32kfull 0x1C00B3E78 DwmSyncDesktopSwitch: +4 its third argument, +8 the desktop id) ->
    // OpenDWM's desktop switch, which names the desktop window. dwmredir answers after a flush, as 10240's does
    // (0x18000D52C CWindowManager::DesktopSwitch).
    { K, S, 0x4000000F,  16, 0x4F000010,  16, OpDesktopSwitch },
    { K, S, 0x40000019,  52, 0x40000017,   0, OpRename },      // HitTestQuery -> udwm
    { K, S, 0x4000001A, 156, 0x40000018,   0, OpRename },      // GetTitleBarInfo -> udwm
    { K, S, 0x4000001D,   4,          0,   0, OpAnswerEcho },  // queue flush: the reply is the point
    { K, S, 0x4000002A, c_cbAny, 0x40000029, 0, OpAttribute }, // GetCompositionAttribute -> udwm GetWindowAttribute
    { K, S, 0x40000034,  40, 0x40000036,   0, OpRename },      // SignalGhost: a crashed window (see the async row)
    // CaptureSurfaceBits, as 10240 dwmredir 0x1800058CC ProcessKernelOnlySyncLpc reads it: +4 a scale (double), +12
    // x, y, cx, cy, DXGI_FORMAT, +32 a 64-bit value from a display-driver callback, +40 a window, +48 flags. Windows
    // 7's request (dwmredir's MILCMD_CAPTURE_SCREENBITS) is x, y, cx, cy, format and that value (its "hSection", from
    // the same callback in Win7's win32k), after the id: the bytes from +12 to +40. A GDI read of the screen, and so
    // Print Screen, sends no window and the scale 1.0 (win32kfull 0x1C00325E0 bSpDwmValidateSurface); a window comes
    // from PrintWindow's PW_RENDERFULLCONTENT (0x1C01EB234 xxxPrintWindow), which Windows 7 lacks. The reply is
    // Windows 7's: 0x80000007, HRESULT, format, section (20 bytes; 0x1C00B7B78 DwmSyncCaptureSurfaceBits reads +4,
    // +8 and +12, and duplicates the section out of the DWM's process).
    { K, S, 0x80000006,  52, 0x80000007,  20, OpCaptureBits, 12, 40 },
    { K, S, 0x8000000C,   8, 0x80000011,   4, OpResize },      // FlushAndWaitForBatch -> AsyncFlush
    // MagnUpdateWindowSharedTextures (win32kfull 0x1C02616F8; docs/magnifier-plan.md §3, §8.3): the flags at +4, the
    // source offset and scale at +8, the window at +48, as Windows 7's; then a BOOL at +56 (the lens context's flag
    // 0x40, which 10240's udwm does not read) before Windows 7's +56 QWORD, and a BOOL at +72 (flag 0x80, a slicer's
    // lens: report the slicer instead of capturing). OpenDWM's form of the capture (udwm DwmMessages.h,
    // DWMCMD_OPENDWM_MAGNIFIER_CAPTURERTBITS): Windows 7's 64 bytes and that BOOL at +64. udwm's reply is 10240's 44
    // bytes: Windows 7's 40 and the slices taken at +40.
    { K, S, 0x40000063,  76, 0x4F000018,  68, OpExcise, 56, 8 },

    // ---- User (dwmapi of 10240), sync or async ----
    { U, S, 0x4000001B,  36, 0x40000019,   0, OpRename },      // DwmExtendFrameIntoClientArea
    { U, S, 0x40000021,  36, 0x40000020,   0, OpRename },      // DwmEnableBlurBehindWindow (region in the port view)
    { U, AS, 0x40000019, c_cbAny, 0x40000017, 0, OpRename },   // DwmDefWindowProc (guess: same layout)
    { U, AS, 0x4000001C, c_cbAny, 0x4000001A, 0, OpRename },   // DwmDefWindowProc (guess)
    { U, AS, 0x4000001E, c_cbAny, 0x4000001D, 0, OpRename },   // DwmpRegisterThumbnail
    { U, AS, 0x4000001F, c_cbAny, 0x4000001E, 0, OpRename },   // DwmUpdateThumbnailProperties
    { U, AS, 0x40000020, c_cbAny, 0x4000001F, 0, OpRename },   // DwmUnregisterThumbnail
    { U, AS, 0x40000022, c_cbAny, 0x40000021, 0, OpRename },   // DwmQueryThumbnailSourceSize
    { U, AS, 0x40000028,  40, 0x40000027,  44, OpResize },     // DwmpSetColorizationParameters: without Windows 7's flag
    { U, AS, 0x40000029, c_cbAny, 0x40000028, 0, OpRename },   // DwmpGetColorizationParameters
    { U, AS, 0x4000002D, c_cbAny, 0x4000002D, 0, OpRename },   // DwmEnableMMCSS
    { U, AS, 0x40000033, c_cbAny, 0x40000035, 0, OpRename },   // DwmpGetGlobalState
    // DirectComposition (docs/dcomp-plan.md D5): what OpenDWM's protocol 1.1 has in the same layouts (udwm DwmMessages.h).
    // DwmpQueryWindowThumbnailSourceSize (10240 dwmapi 0x180003940: hwnd at +4, the client-area flag at +12, the reply's
    // SIZE at +16 of the payload) and DwmpUpdateSharedVirtualDesktopVisual (0x18000AAF0: 52 bytes, the windows in its
    // section). 10240's 32-bit dwmapi sends other sizes, which are answered E_NOTIMPL.
    { U, S, 0x40000023,  32, 0x4F000014,   0, OpRename },      // DwmpQueryWindowThumbnailSourceSize (D5a)
    { U, S, 0x40000052,  60, 0x4F000016,   0, OpRename },      // DwmpUpdateSharedVirtualDesktopVisual (D5b)
    // DwmpUpdateAccentBlurRect (10240 dwmapi 0x180001130: the window at +4, its accent's RECT at +12; 28 bytes), what
    // OpenDWM's protocol 1.3 has in the same layout (docs/accent-plan.md section 3, flag 0x200).
    { U, S, 0x4000006C,  36, 0x4F00001B,   0, OpRename },
    // The transitions' storyboards, what OpenDWM's protocol 1.4 has in the same layouts (docs/dwmapi-stubs-plan.md
    // section 3.2): DwmpBeginTransitionRequestWithGUIDEx (10240 dwmapi 0x18000AF10: the storyboard at +4, a GUID at +8,
    // the reply's clock GUID at +24, a QueryPerformanceCounter time at +40; 48 bytes, the same from 32-bit processes) and
    // DwmpEndTransitionRequest (0x18000B050: the storyboard at +4, a datagram).
    { U, S, 0x40000047,  56, 0x4F00001C,   0, OpRename },      // DwmpBeginTransitionRequest*
    { U, A, 0x40000048,  16, 0x4F00001D,   0, OpRename },      // DwmpEndTransitionRequest
    // What OpenDWM's protocol 1.5 has in the same layouts (docs/dwmapi-stubs-plan.md sections 3.2, 3.4):
    // DwmpEnableDDASupport (10240 dwmapi 0x180008C50: the id alone), DwmpTransitionBitmap (0x18000B100: the window at
    // +4, the target at +12, two RECTs at +16 and +32, the pixels' {0, 0, cx, cy} at +48, the pixels in its section; 64
    // bytes), DwmpSetImmersiveIconic without a bitmap (0x18000A3C0: the window at +4, the colour at +12; 16 bytes; with
    // one it sends 0x40000039, DwmSetIconicThumbnail's) and DwmpSetImmersiveIconicNotifyWindow (0x1800046D0: the window
    // at +4, a datagram).
    { U, S, 0x4000004A,  12, 0x4F00001F,   0, OpRename },      // DwmpEnableDDASupport
    { U, S, 0x40000069,  72, 0x4F000020,   0, OpRename },      // DwmpTransitionBitmap
    { U, S, 0x40000055,  24, 0x4F000021,   0, OpRename },      // DwmpSetImmersiveIconic (the colour)
    { U, A, 0x40000054,  20, 0x4F000022,   0, OpRename },      // DwmpSetImmersiveIconicNotifyWindow
    // DwmpActivateLivePreview (10240 dwmapi 0x180001250): a 48-byte request after the 8-byte id and HRESULT that every
    // user payload follows (CPortClient::SendComplexSyncRequestNative 0x18000CEA0: DataLength = cb + 8). Its first 32
    // bytes are Win7's request; then a 16-byte fifth argument, which 10240's udwm copies into its own
    // (CDesktopManager::PostActivateLivePreview 0x18001BCD0) and Win7's has no field for. 10240's 32-bit dwmapi sends
    // a 40-byte request with 4-byte handles (DataLength 48): another size, so it is answered E_NOTIMPL.
    { U, AS, 0x40000038,  56, 0x4000003D,  40, OpResize },
    { U, AS, 0x40000039, c_cbAny, 0x4000003E, 0, OpRename },   // DwmSetIconicThumbnail
    { U, AS, 0x4000003C, c_cbAny, 0x40000041, 0, OpRename },   // DwmSetIconicLivePreviewBitmap
    { U, AS, 0x4000003D, c_cbAny, 0x40000042, 0, OpRename },   // DwmInvalidateIconicBitmaps
    { U, S, 0x8000000C,  16, 0x80000011,  12, OpResize },      // DwmFlush -> AsyncFlush
    { U, AS, 0x80000001, c_cbAny, 0x80000001, 0, OpRename },   // DX redirection (off on 10240 in dwmcore)
    { U, AS, 0x80000003, c_cbAny, 0x80000003, 0, OpRename },
    { U, AS, 0x80000004, c_cbAny, 0x80000004, 0, OpRename },
    { U, AS, 0x80000005, c_cbAny, 0x80000005, 0, OpRename },

    // ---- User (dwminit, in winlogon) ----
    // The DWM starts before sign-in on 10240, so udwm reads the session's metrics, shadows and colours too early.
    // dwminit says when the user's are in force: DwmpUpdateUserSettings 0x180004384 at sign-in (a datagram: the user's
    // DWM and policy keys, duplicated into the process dwminit started, at +12 and +20, and a "no user" flag at +28)
    // and DwmpRequestUnloadUserRegKeys 0x1800043B4 at sign-out (sync). 10240's dwm.exe (CDwmAppHost::ProcessLPCCommand
    // 0x140001300 -> CSettingsManager::PropagateUserLogon 0x140002A20) ends both in LpcNotifySettingsChange(0x7C3).
    // Here both become Windows 7's settings change (dwm.exe's 0x4000002F to itself) with Windows 7's flags: 0x1
    // metrics, 0x2 the desktop replacement, 0x8 system colours, 0x10 colorization, 0x100 window shadows. The receive
    // shim takes the keys first (Translate::UserKeysOf, Imports.cpp: from the sender it trusts only), so that this
    // refresh reads the user's values. Any session process can cause the refresh, which changes nothing by itself.
    { U, A, 0x20000002, c_cbAny, 0x4000002F, 16, OpSettingsChange, 0x11B, 12 },
    { U, S, 0x20000003, c_cbAny, 0x4000002F, 16, OpSettingsChange, 0x11B, 0 },
    // DwmpRequestProcessShutdown 0x180004358 (sync), from DwmpTerminateSessionProcess 0x1800030E0: winlogon ends the DWM
    // at the session's end (and before a display driver reset), then waits 300 ms and kills the process it started
    // (WaitForDwmExit 0x1800024AC). 10240's dwm.exe replies and exits (CDwmAppHost::ProcessLPCCommand 0x140001300,
    // Shutdown(0xD00002FE)). Here it is Windows 7's exit request, uxsms's 0xF0000000 (8 bytes), after an S_OK reply;
    // dwm.exe believes it from winlogon only (CSessionPort::WatchChoice).
    // Without this row the request was answered E_NOTIMPL and the DWM stayed up (docs/win10-plan.md §6, 2026-12-12).
    { U, S, 0x20000001, c_cbAny, 0xF0000000, 8, OpSyncToAsync },
};

// The kernel composition attributes (WCA_*), 10240's number -> Windows 7's. Windows 10 removed Windows 7's
// WCA_FLIP3D_POLICY (8), so its later attributes moved down by one. 10240 dwmredir's CWindowContext::SetWindowAttribute
// reads 2 NcRenderingPolicy, 3 TransitionsForceDisabled, 4 AllowNCPaint, 6 NonClientRTLLayout,
// 7 ForceIconicRepresentation, 9 HasIconicBitmap, 11 NcRenderingExiled, 13 ExcludedFromLivePreview,
// 14 VideoOverlayActive, 15 ForceActiveWindowAppearance, 16 DisallowPeek, then the new 17 Cloak, 19 AccentPolicy,
// 20 FreezeRepresentation; Windows 7's dwmredir (CMilWindowContext::SetWindowAttribute) reads the same setters at 2, 3,
// 4, 6, 7, 10, 12, 14, 15, 16, 17 and Flip3DPolicy at 8. 8, 10 and 12 (extended frame bounds, theme attributes, NC
// adornment info, which udwm answers) follow the same shift (guess: no setter in dwmredir names them). 17 Cloak (a BOOL:
// cloaked by its application or by the shell, win32kfull zzzSetWindowCompositionCloak 0x1C00476E8) and 19 AccentPolicy
// (16 bytes, win32kfull SetWindowCompositionAccentPolicy 0x1C00EF258; docs/accent-plan.md) are OpenDWM's own
// attributes. 18 (Cloaked, a query that win32k answers itself: NtUserGetWindowCompositionAttribute 0x1C0061EC0) and 20
// and up have no counterpart. 20 (DWMWA_FREEZE_REPRESENTATION) would need a copy of the window's pixels, as 10240's udwm
// makes (CWindowSnapshot::ProcessFreezeSnapshotAndRelease 0x180004F10): Windows 7's snapshot shares the live surface.
const BYTE c_rgAttributes10240[] =
{
    0, 1, 2, 3, 4, 5, 6, 7,                 // 0-7: unchanged
    9, 10, 11, 12, 13, 14, 15, 16, 17,      // 8-16: up by one
    c_attributeCloaked,                     // 17
    c_attributeNone,                        // 18
    c_attributeAccentPolicy,                // 19
};
