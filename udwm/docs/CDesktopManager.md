# CDesktopManager

**Base:** `CBaseObject` · **Implements:** none (plain virtual dtor, one vtable slot shown) · **Size:** 0x380 bytes (896) (from `CDesktopManager::Create` @ 0x7FF72FB8E78: `WPF::g_pProcessHeap->AllocClear(896)`, vslot +0x10); OpenDWM's is 0x388 (`m_pTransitions` at `+0x380`, PORT10)
**Source:** `../shared/dll/udwm/export/classes/CDesktopManager.c` (54 functions) + `_dynamic_initializer_for__CDesktopManager.c` / `_dynamic_atexit_destructor_for__CDesktopManager.c` (critical section init/teardown) + relevant free functions in `_global.c` (`DwmClientStartup`, `DwmClientShutdown`, `DwmClientNotifyRedirectionShutdown`, `DwmRegGetDword`, `DwmRegGetPreferenceDword`, `DwmRegGetPolicyDword`, `DwmpReadColorizationParameters`, `SLGetHelper`)

## Purpose

The process-wide singleton of the uDWM client. It owns the MIL channel to dwmcore, the redirection manager (`IDwmRedirectionManager`), the scene root visual that is rendered every frame, the desktop render target, the magnifier, the glyph cache, the iconic-thumbnail registry, the window list (`CWindowList`, also the `IDwmRedirectionClient`), the Flip3D object (`CFlip3D`), the live-preview object (`CLivePreview`), the Flip3D accessibility object, and the theme/colorization state. It also owns the **DWM event thread** (`DwmEventThreadProc`, created in `Initialize`), which runs the message pump for the hotkey / hook windows, the 10 ms animation timer, and the animation clock (`m_globalTime`).

Lifetime: `CDesktopManager::Create` (called from `DwmClientStartup`) allocates it, constructs it (sets the static `s_pDesktopManagerInstance` alias), and runs `Initialize`. The global owning reference is `g_pdmInstance`, set through the `Create` out-parameter (`&g_pdmInstance`). `DwmClientNotifyRedirectionShutdown` stops the event thread (`NotifyRedirectionShutdown`); `DwmClientShutdown` releases `g_pdmInstance`, which runs `~CDesktopManager`.

Every entry point that touches state takes the global recursive critical section `CDesktopManager::s_csDwmInstance` (a `CDwmCS`). The event thread takes it around every tick and every message.

## Field layout

Byte offsets (Hex-Rays writes these as `this[N]` for `_QWORD` or `_DWORD` index; all are converted here).

| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | vptr | | `CDesktopManager::vftable` @ 0x7FF72FE3E20 |
| +0x08 | CBaseObject | (base) | refcount etc., see `CBaseObject.md`; ctor `CBaseObject::CBaseObject(this)` runs first |
| +0x10 | BYTE | `m_fUsePremultRT` (guess) | set to 1 in ctor; picks RT usage flags 66584 (==1) / 66588 (==0) in `CreateDesktopRenderTarget` |
| +0x11 | BYTE | `m_fDesktopReplacementWanted` (guess) | toggled by `ShowDesktopWindowReplacement`; checked in `NotifyRedirectionShutdown`/`EnableRenderTargetImpl`/`ModeChangeImpl` |
| +0x12 | bool (1 byte) | `m_fDropShadow` | written by `SystemParametersInfoW(SPI_GETDROPSHADOW=0x1024, 0, this+0x12, 0)` in `UpdateWindowShadows`, which stores a 4-byte BOOL and so **also overwrites +0x13..+0x15** (a real bug in the original, see Re-implementation notes). Readers use only the low byte: `CButton` (0x7FF72FBD9B5), `CTopLevelMesh2DVisual` (shadow mesh 26 vs 22, 0x7FF72FD90ED), `CTopLevelWindow` (frame parts 23..26). |
| +0x13 | BYTE | `m_bAnimationsActive` | result of `CheckForActiveAnimations` |
| +0x14 | BYTE | `m_bRoundTripPending` | set to 1 when a round-trip is sent from `UpdateSceneImpl`; cleared by `PostStartAnimations` |
| +0x15 | BYTE | `m_bRedirShuttingDown` | `Initialize` sets 0; `NotifyRedirectionShutdown` sets 1; `ShowDesktopWindowReplacement` refuses to show when set. **Clobbered by the BOOL at +0x12** |
| +0x16 | BYTE | `m_bComInitialized` | set when `CoInitializeEx(0, COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE)` succeeds (WM_GETOBJECT path or thread exit) |
| +0x17 | BYTE | `m_bColorizationPowerMode` | `a3` of `SetupColorization`; passed to `CGlassColorizationParameters::Apply` |
| +0x18 | BYTE | `m_fAnyWindowMaximized` | 1 while at least one window is maximized. Written only by `CWindowList::CheckForMaximizedChange` (0x7FF72FA13B0) as `!RtlIsGenericTableEmpty(windowList+0x168)` (the table of maximized windows). When it changes, every window with `CWindowData+0x1D1 & 0x20` gets `OnColorizationUpdated()` and a posted `WM_DWMWINDOWMAXIMIZEDCHANGE` (0x0321, wParam = new value). Read by `GetEffectiveGlassColorizationParameters`: maximized state selects the colour in slot +0x2C0 |
| +0x19 | BYTE | `m_bHotkeysRegistered` | state of `RegisterHotkeys` (skip if equal) |
| +0x1A | BYTE | `m_bMinAnimateEnabled` | `SPI_GETANIMATION.iMinAnimate != 0 && !(m_startupFlags1 & 1)` (set in `Initialize`) |
| +0x1B | BYTE | `m_fIconicRequestsPending` | written only by `CIconicBitmapRegistry` (`= registry+0x48 != 0`, pending bitmap requests; set to 1 when a request is posted). Keeps the event thread's timer loop running (`DwmEventThreadProc`: `keepTicking = CheckForActiveAnimations() \|\| +0x1B`, asm 0x7FF72FAAD35), so the 10 s request timeout is processed even with no animations. When set and no global-time visuals are registered, `UpdateGlobalTime` calls `CIconicBitmapRegistry::ProcessTick` |
| +0x20 | MIL_CHANNEL* | `m_pChannel` | `MilConnection_CreateChannel(m_hConnection, CompositionInfo->channel, &m_pChannel)` |
| +0x28 | DWORD | `m_marshalType` | out of `MilChannel_GetMarshalType` |
| +0x30 | HMIL_CONNECTION* | `m_hConnection` | from `CompositionInfo+8` (qword[1]) in `Initialize` |
| +0x38 | IDwmRedirectionManager* | `m_pRedirectionManager` | out of `DwmRedirectionManagerInitialize` |
| +0x40 | CResource* | `m_pDesktopRenderTarget` | type 0x19 resource (`CreateDesktopRenderTarget`), released in `ReleaseDesktopRenderTarget` |
| +0x48 | UINT | `m_cxMaxTexture` | `StartupInfo+0x18` = device max texture width (confirmed in dwm.exe). Clamps bitmap/brush widths: `CSecondaryWindowRepresentation` (c.1380) and `CThumbnailVisual` (c.441) use `min(size.cx, +0x48)` when the desktop render target `+0x40` exists (else 0) in the MIL command 22 they send |
| +0x4C | UINT | `m_cyMaxTexture` | `StartupInfo+0x1C` = device max texture height; the height counterpart of +0x48 |
| +0x50 | CVisual* | `m_pColorRootVisual` | root visual #1 (`CVisual::Create`); `DisableZBuffer`, `SetColorTransformRoot`, size INT_MAX; hosts magnifier child |
| +0x58 | CMagnifierControl* | `m_pMagnifier` | `CMagnifierControl::Create(channel, RT, +0x50 visual, +0x60 visual, &m_pMagnifier)` |
| +0x60 | CVisual* | `m_pSceneRootVisual` | root visual #2; `UpdateSceneImpl` renders it every frame; desktop-replacement image and Flip3D attach here |
| +0x68 | CGlyphCache* | `m_pGlyphCache` | 168-byte object, `CGlyphCache(channel)` + `Init()` |
| +0x70 | CIconicBitmapRegistry* | `m_pIconicRegistry` | 112-byte object, `CIconicBitmapRegistry()` + `Init()` |
| +0x78 | CResource* | `m_pSharedAmbientLight` | lazily created type 7 resource (`GetSharedAmbientLight`) |
| +0x80 | IWICImagingFactory* | `m_pWICFactory` | `WICCreateImagingFactory_Proxy(566 = WINCODEC_SDK_VERSION, &m_pWICFactory)`; vtable slot +0xA8 = `CreateBitmapFromHBITMAP` (used in `CreateDesktopWindowForMonitor`) |
| +0x88 | BYTE[504] | `m_nonClientMetrics` | `SystemParametersInfoW(SPI_GETNONCLIENTMETRICS=0x29, 504, this+0x88, 0)`; `cbSize`=504 (0x1F8) written at +0x88 by the same code path (see Methods: `UpdateSettings`) |
| +0x280 | int | `m_vsLeft` | `GetSystemMetrics(SM_XVIRTUALSCREEN=76)` |
| +0x284 | int | `m_vsTop` | `SM_YVIRTUALSCREEN=77` |
| +0x288 | int | `m_vsWidth` | `SM_CXVIRTUALSCREEN=78` |
| +0x28C | int | `m_vsHeight` | `SM_CYVIRTUALSCREEN=79` |
| +0x290 | double | `m_dpiScaleX` | `StartupInfo.dpiX/96.0` if `m_startupFlags0 & 2`, else 1.0 |
| +0x298 | double | `m_dpiScaleY` | `StartupInfo.dpiY/96.0` if `m_startupFlags0 & 2`, else 1.0 |
| +0x2A0 | CWindowList* | `m_pWindowList` | 480-byte object (`CWindowList::CWindowList`); passed to `DwmRedirectionManagerInitialize` as `IDwmRedirectionClient*`. Destroyed with vslot +0x118 (deleting dtor, arg 1) in `~CDesktopManager` |
| +0x2A8 | CFlip3D* | `m_pFlip3D` | 768-byte object (`CFlip3D::CFlip3D`, then vslot +8 `Initialize(channel)`) |
| +0x2B0 | CFlip3DAccessible* | `m_pFlip3DAccessible` | created lazily by `CFlip3DAccessible::Create(&this+0x2B0)` on first WM_GETOBJECT on the Flip3D hook. The `IAccessible` interface is a sub-object 0x10 bytes into that object (released via its vslot +0x10 in the event-thread exit path) |
| +0x2B8 | int | `m_themeColorA` | `GetThemeInt(hTheme, 0, 0, 2431, ...)` (`LoadTheme`) |
| +0x2BC | int | `m_themeColorB` | `GetThemeInt(hTheme, 56, 1, 2431, ...)` |
| +0x2C0 | int | `m_themeColorC` | `GetThemeInt(hTheme, 56, 3, 2431, ...)` |
| +0x2C8 | CLivePreview* | `m_pLivePreview` | 416-byte object (`CLivePreview::CLivePreview` + vslot +8 `Initialize(channel)`) |
| +0x2D0 | CGlassColorizationParameters (inline, 7 DWORDs = 0x1C) | `m_colorization` | see "Colorization block" below |
| +0x2F0 | double | `m_globalTime` | animation clock in seconds, advanced by `UpdateGlobalTime`; read by `GetGlobalTime` |
| +0x2F8 | DynArrayImpl<0> (inline) | `m_globalTimeVisuals` | array of `CVisual*` registered for OnGlobalTimeUpdated ticks; data ptr at +0x2F8, capacity dword at +0x30C, count dword at +0x310 (`dword[196]`) |
| +0x318 | DWORD | `m_startupFlags0` | `StartupInfo+0` = dwm.exe preferences (see StartupInfo below): 0x1 `Composition`, 0x2 `UseDPIScaling`, 0x4 `AnimationsShiftKey` (Shift slows the clock by /20), 0x20 `DisableDynamicShutdownUI`, 0x40 `DisableLockingMemory`; udwm adds 0x10 in `NotifyRedirectionShutdown` |
| +0x31C | DWORD | `m_startupFlags1` | `StartupInfo+4` = dwm.exe policies: 0x1 `DisallowAnimations` (also disables live preview and min-animate), 0x2 `DisallowColorizationColorChanges`, 0x4 `DisallowComposition`, 0x8 `DisallowFlip3D`, 0x10 `DefaultColorizationColorState` (read the policy `DefaultColorization*` values) |
| +0x320 | DWORD | `m_dpiX` | `StartupInfo+8` (also read by CDwmWinSqm) |
| +0x324 | DWORD | `m_dpiY` | `StartupInfo+12` |
| +0x328 | HTHEME | `m_hThemeDWM` | `OpenThemeData(NULL, L"DWMWindow")` in `LoadTheme` |
| +0x330 | HMODULE | `m_hThemeModule` | `LoadLibraryExW(themefile, NULL, LOAD_LIBRARY_AS_DATAFILE)` |
| +0x338 | HANDLE | `m_hEventThread` | `CreateThread(DwmEventThreadProc, hEvent)`; `GetThreadId()` used for PostThreadMessage |
| +0x340 | HWND | `m_hwndFlip3DHook` | class `"Flip3D"` popup covering the virtual screen (`EnableGlobalInputHooks`) |
| +0x348 | HWND | `m_hwndLivePreviewHook` | class `"LivePreview"` zero-size popup (`EnableLivePreviewInputHooks`) |
| +0x350 | DWORD | `m_compositionAssessmentResult` | `StartupInfo+0x30` = dwm.exe's `CDwmAppHost::s_compositionAssessmentResult` (WinSAT-based composition assessment). Not interpreted by udwm; returned verbatim as field 3 (mask bit 4) of `MILCMD_DWM_REDIRECTION_GETGLOBALSTATE` (`CWindowList::GetGlobalState`, 0x7FF72FC3C9E) |
| +0x354 | float | (ctor) | 0.0 (`dword[213]`) |
| +0x358 | float | (ctor) | 1.0 (`dword[214]`); read by CTopLevelWindow3D.c:692 |
| +0x35C | float | (ctor) | 0.0 (`dword[215]`); read by CTopLevelWindow3D.c:694 |
| +0x360 | float | (ctor) | 0.85 (`dword[216]`) |
| +0x364 | float | (ctor) | 5.0 (`dword[217]`) |
| +0x368 | float | (ctor) | 8.0 (`dword[218]`) |
| +0x36C | float | (ctor) | -4.0 (`dword[219]`) |
| +0x370 | float | (ctor) | 0.6 (`dword[220]`) |
| +0x374 | float | (ctor) | 0.3 (`dword[221]`) |
| +0x378 | int | (ctor) | 10 (`dword[222]`) |
| +0x37C | DWORD | `m_roundTripCounter` | incremented in `SendRoundTripRequest` (`dword[223]`) |
| +0x380 | `CTransitionScheduler*` | `m_pTransitions` | **OpenDWM (PORT10), not in the original**: 10240's transition storyboards (`CTransitionScheduler.md`). Made by `Initialize` after the window list, deleted by the destructor; `UnloadTheme` closes its theme handles, `UpdateGlobalTime` abandons the storyboards set up for too long (`CheckTimeouts`) |

Size check: the original's last field ends at +0x380; OpenDWM's at +0x388. Constructor writes the ctor constants at +0x354..+0x378.

### Colorization block (`m_colorization` @ +0x2D0, `CGlassColorizationParameters`, 7 DWORDs)

| Offset | Name | Default (`ResetToDefaults`) | Source of user value |
|---|---|---|---|
| +0x2D0 | `color` (ARGB) | 0xFF409EFE | `ColorizationColor` (HKCU DWM); policy path `0xFF000000 | R<<16 | G<<8 | B` |
| +0x2D4 | `afterglow` | 0 | `ColorizationAfterglow` |
| +0x2D8 | `colorBalance` (0..100) | 27 | `ColorizationColorBalance`; policy path `alpha*100/255` |
| +0x2DC | `afterglowBalance` | 0 | `ColorizationAfterglowBalance` |
| +0x2E0 | `blurBalance` | 73 | `ColorizationBlurBalance`; policy path `100 - colorBalance` |
| +0x2E4 | `glassReflectionIntensity` | 50 | `ColorizationGlassReflectionIntensity`; used by `GetAdjustedEnvironmentMapOpacity` as `x/50.0` |
| +0x2E8 | `opaqueBlend` (bool) | 0 | `ColorizationOpaqueBlend`; or `ColorizationMaxPowerOpaqueBlend != 0` in power mode; `a2` fallback |

`ResetToDefaults` lives in `CGlassColorizationParameters.c` (0x7FF72FA3CFC). The color default -12542210 is 0xFF409EFE (ARGB: A=255 R=64 G=158 B=254).

## StartupInfo and CompositionInfo (recovered from dwm.exe)

`dwm.exe` (`CRedirectionInfo::EnsurexDWM`, dwm 0x1000036D0) does `LoadLibraryW(L"uDWM.dll")` and stores the
three ordinals in `CRedirectionInfo+0x28/+0x30/+0x38`. `CRedirectionState::StartDesktopComposition`
(dwm 0x10000379C) builds a stack `StartupInfo` and calls ordinal 101 with `&CRedirectionInfo` as the
`CompositionInfo`.

**`StartupInfo`** (0x40 bytes, Windows 7's 0x38; zero-initialized by dwm.exe; the same type is also passed to
`dwmredir!DwmInitializeTransport`, which only uses `+0x10`/`+0x14`):

| Off | Type | Value from dwm.exe | udwm use |
|---|---|---|---|
| +0x00 | DWORD | `CDwmAppHost::s_dwPreferences` | → `m_startupFlags0` (+0x318) |
| +0x04 | DWORD | `CDwmAppHost::s_dwPolicies` | → `m_startupFlags1` (+0x31C) |
| +0x08 | int | `GetDeviceCaps(LOGPIXELSX)` if preference `UseDPIScaling`, else 0 | → +0x320, DPI scale X |
| +0x0C | int | `GetDeviceCaps(LOGPIXELSY)` (same condition) | → +0x324, DPI scale Y |
| +0x10 | BYTE | 0 (`bReserved10`; Windows 7's `fRemoting`, transport only: 1 asked dwmredir for the TS transport, gone with `../../docs/rdp-plan.md` D8) | none |
| +0x14 | DWORD | 0 here (transport only) | none |
| +0x18 | UINT | `GraphicsCapabilities+0x0C`: the device's **max texture width**, from dwmcore's capability reply (MIL command 9, `CDwmAppHost::VerifyDisplayModesViaMIL`) | → `m_cxMaxTexture` (+0x48) |
| +0x1C | UINT | `GraphicsCapabilities+0x10`: **max texture height** | → `m_cyMaxTexture` (+0x4C) |
| +0x20 | bool | `CDwmAppHost::s_fAssessmentRecommendsOpaqueBlend` (WinSAT) | `UpdateSettings` flags `0x3D` (opaque colorization) |
| +0x21 | bool | `CDwmAppHost::s_fPowerStateRecommendsOpaqueBlend` (battery) | `UpdateSettings` flags `\|= 0x50` |
| +0x28 | `HRESULT (*)(const MIL_MESSAGE*)` | `CDwmAppHost::OnTriggeredInfoNotification` | passed to `DwmRedirectionManagerInitialize` |
| +0x30 | DWORD | `CDwmAppHost::s_compositionAssessmentResult` | → +0x350, returned in `GETGLOBALSTATE` field 3 |
| +0x38 | HWND | `CDwmAppHost::s_hWndNotify` (OpenDWM, not in the original) | `MitHitTest::Start`: gets the input on the frames' rings (`udwm.md`, "The ring's input") |

Flag bits. Each bit is read by `CDwmAppHost::ReadRegistrySettings` from a 16-byte table entry
`{LPCWSTR name; DWORD bit; DWORD default}`; a non-zero DWORD sets the bit:

| `+0x00` preferences (`HKCU`, then `HKLM` `Software\Microsoft\Windows\DWM`) | `+0x04` policies (`HKLM`, then `HKCU` `Software\Policies\Microsoft\Windows\DWM`) |
|---|---|
| 0x01 `Composition` (default 1) | 0x01 `DisallowAnimations` |
| 0x02 `UseDPIScaling` (default 1) | 0x02 `DisallowColorizationColorChanges` |
| 0x04 `AnimationsShiftKey` (Shift slow motion) | 0x04 `DisallowComposition` |
| 0x20 `DisableDynamicShutdownUI` | 0x08 `DisallowFlip3D` |
| 0x40 `DisableLockingMemory` | 0x10 `DefaultColorizationColorState` (use the policy `DefaultColorizationColor*` values) |

udwm ORs its own state bits into `m_startupFlags0` later (e.g. 0x10 in `NotifyRedirectionShutdown`).

**`CompositionInfo`** is the head of dwm.exe's `CRedirectionInfo`:

| Off | Type | Meaning |
|---|---|---|
| +0x00 | `HMIL_CONNECTIONMANAGER` | filled by `dwmredir!DwmInitializeTransport` (`MilTransport_InitializeConnectionManager`) |
| +0x08 | `HMIL_CONNECTION` | transport connection (`MilTransport_Create`); udwm copies it to `+0x30` |
| +0x10 | `MIL_CHANNEL*` | dwm.exe's channel; udwm passes it as the parent in `MilConnection_CreateChannel` |
| +0x28 / +0x30 / +0x38 | function pointers | dwm.exe-private: udwm ordinals 101/102/103. Not read by udwm |

udwm also passes `CompositionInfo*` through to `DwmRedirectionManagerInitialize`.

## Vtable

| Slot | Offset | Address | Method |
|---|---|---|---|
| 0 | +0x00 | 0x7FF72FC0070 | `CDesktopManager::\`vector deleting destructor'(uint)` (calls `~CDesktopManager`, frees with `g_pProcessHeap->Free` (vslot +0x20) if flag&1) |

No other slots are present in `vtables.txt`; `~CDesktopManager` is `virtual` (0x7FF72FC00B0).

## Methods

Convention: "MIL instr." means `MilInstrumentationCheckHR(5, ...)` (logging only, returns nothing). `WPF heap` means `WPF::g_pProcessHeap` vtable (`ProcessHeapImpl`): +0x08 `Alloc`, +0x10 `AllocClear`, +0x20 `Free`.

### Startup and lifetime

### `static HRESULT CDesktopManager::Create(const StartupInfo*, CompositionInfo*, CDesktopManager**)` — 0x7FF72FB8E78
1. `EnterCriticalSection(&s_csDwmInstance)`.
2. `v = WPF heap AllocClear(0x380)`; if non-null `CDesktopManager::CDesktopManager(v)`.
3. `hr = v->Initialize(si, ci)`. On failure: MIL instr. (0x3BE), `hr` returned; object released after the lock is dropped by `CBaseObject::Release` (the dtor runs). On success the binary stores `g_pdmInstance = v` directly and ignores the out parameter (LTCG; its only caller passes `&g_pdmInstance`); `/src` writes through the parameter. The ignore list `0x7FF72FE46BC` used for the instrumentation here and in `Initialize` holds `0x88980701` (the `LoadTheme` failure).
4. Failure to allocate: `E_OUTOFMEMORY` (0x8007000E), MIL 0x3BA.
5. `LeaveCriticalSection`.

### `CDesktopManager::CDesktopManager(void)` — 0x7FF72FB8D04
1. `CBaseObject::CBaseObject(this)`; vptr = `CDesktopManager::vftable`.
2. `CGlassColorizationParameters::CGlassColorizationParameters(this+0x2D0)` (= `ResetToDefaults`).
3. `DynArrayImpl<0>::DynArrayImpl(this+0x2F8, 0, 0)`.
4. Ctor constants: `dword[213..222]` = `0.0f, 1.0f, 0.0f, 0.85f, 5.0f, 8.0f, -4.0f, 0.6f, 0.3f, 10` (see table above).
5. `s_pDesktopManagerInstance = this`.
6. `this[16] = 1`.
7. `UpdateWindowShadows()` → `SystemParametersInfoW(0x1024 SPI_GETDROPSHADOW, 0, this+0x12, 0)`.

### `HRESULT CDesktopManager::Initialize(const StartupInfo*, CompositionInfo*)` — 0x7FF72FB8F1C

Ordered steps (this is the startup sequence; error paths log MIL and unwind as described under "Re-implementation notes"):

1. `m_bRedirShuttingDown = 0`.
2. Copy startup: `m_startupFlags0 = si[0]`, `m_startupFlags1 = si[4]`, `m_compositionAssessmentResult (+0x350) = si[48]`, `+0x48 = si[24]`, `+0x4C = si[28]`, `m_hConnection (+0x30) = ci[8]` (qword[1]).
3. `m_pWindowList = WPF heap AllocClear(0x1E0)` → `CWindowList::CWindowList()`. Fail: `E_OUTOFMEMORY`, MIL 0xA1, return.
4. `pri = DwmGetPriorityClass()` (returns 128 = `HIGH_PRIORITY_CLASS`); `SetPriorityClass(GetCurrentProcess(), pri)`.
5. `SystemParametersInfoW(SPI_GETANIMATION=0x48, 8, buf)` with `buf = {8 (cbSize), iMinAnimate}`. On success `m_bMinAnimateEnabled = (iMinAnimate != 0) && !(m_startupFlags1 & 1)`.
6. `DwmRedirectionManagerInitialize(ci, m_pWindowList, si->fnMilCallback (qword at si+40), &m_pRedirectionManager)`. Fail: MIL 0xB8, return.
7. `MilConnection_CreateChannel(m_hConnection, ci->channel (qword at ci+16), &m_pChannel)`. Fail: MIL 0xC0 → goto cleanup (`m_bChannelCreated` path, see below).
8. `MilChannel_GetMarshalType(m_pChannel, &m_marshalType)`. Fail: MIL 0xC3.
9. `DwmRedirectionManagerSetClientChannel(m_pChannel)`.
10. `CGlyphCache` = `WPF heap AllocClear(0xA8)` → `CGlyphCache::CGlyphCache(m_pChannel)`; `CGlyphCache::Init()`; store `m_pGlyphCache`. Fail: MIL 0xD0.
11. `CIconicBitmapRegistry` = `WPF heap AllocClear(0x70)` → `CIconicBitmapRegistry::CIconicBitmapRegistry()`; `Init()`; store `m_pIconicRegistry`. Fail: MIL 0xD4.
12. `m_dpiX = si[8]`, `m_dpiY = si[12]`. If `m_startupFlags0 & 2`: `m_dpiScaleX = si[8]/96.0`, `m_dpiScaleY = si[12]/96.0`; else both 1.0 (0x3FF0000000000000).
13. If the `Microsoft_Windows_Dwm_UdwmHandle` ETW gate is open: `Template_qqqgg(provider, UdwmStartup_Info, flags0, flags1, 1, scaleX, scaleY)`.
14. `WICCreateImagingFactory_Proxy(566, &m_pWICFactory)`. Fail: MIL 0xE9.
15. `CFlip3D` = `WPF heap AllocClear(0x300)` → `CFlip3D::CFlip3D()`; `vslot+8 Initialize(m_pChannel)`; store `m_pFlip3D`. Fail: `E_OUTOFMEMORY` MIL 0x7F or the Initialize HRESULT.
16. Flags for `UpdateSettings`: `f = 0xD` (= 0x1|0x4|0x8: metrics, theme, system colors); if `si[32]` (byte) `f = 0x3D`; if `si[33]` (byte) `f |= 0x50`. Then `UpdateSettings(this, f)`. Fail: MIL 0x105.
17. `CLivePreview` = `WPF heap AllocClear(0x1A0)` → `CLivePreview::CLivePreview()`; `vslot+8 Initialize(m_pChannel)`; store `m_pLivePreview`. Fail: MIL 0x71 (`E_OUTOFMEMORY` if alloc fails).
18. `CreateRenderTargetAndRootVisual()` (see Methods). Fail: MIL 0x114.
19. `hEvent = CreateEventW(NULL, TRUE /*manual reset*/, FALSE, NULL)`. Fail: `GetLastError` MIL 0x11F.
20. `m_hEventThread = CreateThread(NULL, 0, DwmEventThreadProc, hEvent, 0, NULL)`. Fail: MIL 0x128.
21. `WaitForMultipleObjects(2, {hEvent, m_hEventThread}, FALSE, INFINITE)`: returns 0 when `hEvent` is signaled by the thread (`SetEvent` after its window classes are registered). Non-zero: MIL 0x13A, return failure.
22. Success: return 0.

Cleanup on failure (after step 7 onward): `m_pChannel` is destroyed with `MilConnection_DestroyChannel` if it was created (`v47`), `DwmRedirectionManagerSetClientChannel(0)` is called when step 9 ran, and if `v8` (step ≥ 17) `NotifyRedirectionShutdown()` + `DwmRedirectionManagerShutdown()`. `hEvent` is closed at the end.

Note: after a failure, `Create` `Release`s the object, so the destructor does the rest of the teardown.

### `HRESULT CDesktopManager::UpdateSettings(ushort flags)` — 0x7FF72FB5418
Flag bits (`a2`):
- `0x001` metrics: `SystemParametersInfoW(SPI_GETNONCLIENTMETRICS=0x29, 0x1F8, this+0x88, 0)` (cbSize was preset to 504 at +0x88); `GetSystemMetrics(76..79)` into `m_vsLeft/Top/Width/Height`; `CTopLevelWindow::ReadSystemMetrics()`; `CFlip3D::OnDisplayChange(m_pFlip3D)`.
- `0x002` desktop window replacement: if `m_fDesktopReplacementWanted`, `DestroyDesktopWindowReplacement()` + `CreateDesktopWindowReplacement()`.
- `0x004` theme: `UnloadTheme()` then `LoadTheme()`; sets `v4 = 1` (forces colorization).
- `0x008` `CTopLevelWindow::ReadSystemColors()`.
- `0x010` force colorization reapply.
- `0x020` / `0x040`: the `a2`/`a3` arguments of `SetupColorization`.
- `0x100` `UpdateWindowShadows()`.
Returns the first failing HRESULT (flag 0x1 path) or 0.

**PORT10 (not in the original):** off Windows 7, every call first runs `RereadUserSettings` (ours): `AnimationsShiftKey`
(`DwmRegGetPreferenceDword`: the user's handed-over key, then HKLM) sets or clears `m_startupFlags0` bit `0x04`; the five
policies of dwm.exe's table (`DwmRegGetPolicyDword`: HKLM, then the user's policy key) set or clear `m_startupFlags1`;
then `m_bMinAnimateEnabled` is redone as in `Initialize`. The user's keys arrive after `StartupInfo` was filled
(`../../docs/win10-plan.md` §6). After a change of theme (`0x4`) or colorization, off Windows 7, it ends with
`UpdateBackdropGlass` (ours, below).

### `HRESULT CDesktopManager::CreateRenderTargetAndRootVisual(void)` — 0x7FF72FB93C0
1. `CVisual::Create(m_pChannel, &m_pColorRootVisual)`.
2. `m_pColorRootVisual->vslot+0x38 SetSize({0x7FFFFFFF, 0x7FFFFFFF})` (INT_MAX × INT_MAX).
3. `CVisual::DisableZBuffer(m_pColorRootVisual)`; `CVisual::SetColorTransformRoot(m_pColorRootVisual)`.
4. `CVisual::Create(m_pChannel, &m_pSceneRootVisual)`.
5. `CMagnifierControl::Create(m_pChannel, m_pDesktopRenderTarget, m_pColorRootVisual, m_pSceneRootVisual, &m_pMagnifier)`.
6. `CVisual::AddChild(m_pColorRootVisual, m_pMagnifier->+0x28 visual, 1)`.
7. `CVisual::RenderRecursive(m_pColorRootVisual)`; `MilChannel_CommitChannel(m_pChannel)`.
Error IDs: 0x2B5, 0x2BC, 0x2C8, 0x2D3, 0x2DC, 0x2E2, 0x2E4.

### `static HRESULT CDesktopManager::DwmEventThreadProc(void* hEvent)` — 0x7FF72FAABF0
Event-thread body. Summary (the loop below was decoded from the asm in layer 4):
- Creates a waitable timer (`CreateWaitableTimerW(NULL, FALSE, NULL)`), `QueryPerformanceFrequency`.
- `RegisterHotkeys(1)`; `RegisterWindowClass(L"Flip3D", DwmInputWndProc, &atomFlip3D)`; `RegisterWindowClass(L"LivePreview", DwmLivePreviewWndProc, &atomLivePreview)`; `SetEvent(hEvent)`.
- Loop with `MsgWaitForMultipleObjectsEx(n, handles, INFINITE, QS_ALLINPUT=0x4FF, MWMO_INPUTAVAILABLE=4)`.
- Each iteration: under the CS, `active = CheckForActiveAnimations()`, `keepTicking = active || m_fIconicRequestsPending`.
  - `keepTicking` and no timer yet: `SetWaitableTimer(timer, due=0, period=10ms, NULL, NULL, FALSE)` (MIL 0x591), last tick = -1. Wait on the timer and the queue.
  - `keepTicking` and the timer runs: wait on the timer and the queue.
  - not `keepTicking` and the timer runs: `CancelWaitableTimer` (MIL 0x57D) and go round once more without waiting.
  - otherwise: wait on the queue only (`MsgWaitForMultipleObjectsEx(0, NULL, …)`).
  - Queue signaled: `PeekMessageW` loop; `WM_QUIT` ends the thread; each message is dispatched, and thread messages (`hwnd == NULL`) also go to `HandleThreadMessage`. Timer signaled: `ProcessAnimationTick` (MIL 0x5B5); if it advanced the clock, `UpdateSceneImpl` under the CS (MIL 0x5C7).
  - Only a failure after the window classes are registered runs the cleanup below; earlier failures just close the timer.
- Each timer tick: `ProcessAnimationTick` → `UpdateGlobalTime(dt)` → `UpdateSceneImpl()` under the CS.
- WM_QUIT (0x12) exits the loop. Exit path: `EnableGlobalInputHooks(0)`, `UnregisterClassW(Flip3D atom)`, `EnableLivePreviewInputHooks(0,0)`, `UnregisterClassW(LivePreview atom)`, release `m_pAccessible` (`+0x2B0`) via its `IAccessible` sub-object vslot +0x10, `CoUninitialize` if `m_bComInitialized`.
- On a nonzero failure HRESULT the thread calls `RaiseException(0x8898009F, 0, 1, &hr)`.

### `static CDesktopManager::IsFeatureEnabled(DwmFeature f)` — 0x7FF72FA7BE0
Lazy cache: the first call evaluates `SLGetHelper(off_7FF72FE39E8[i])` for i in 0..4 into `byte_7FF72FEA1F0[i]` and sets `byte_7FF72FE9088 = 1`. For `f < 5` returns the cached byte; for `f >= 5` calls `SLGetHelper` directly. `SLGetHelper(name)` = `SLGetWindowsInformationDWORD(name, &v) >= 0 && v != 0` (`_global.c` 0x7FF72FBAA50). Feature numbers observed: 0 colorization/Apply + CWindowList paths, 1 CWindowList (live-preview/thumbnail paths), 2 CTopLevelWindow3D, 3 `DwmClientStartup` gate, 4 `IsLivePreviewAllowed` (Aero Peek), 6 `CFlip3D::EnterView`.

### `CDesktopManager::GetEffectiveGlassColorizationParameters(bool a2, bool a3, bool a4, float a5, CGlassColorizationParameters* out)` — 0x7FF72FA409C
1. Copy the 24 bytes of `m_colorization` (+0x2D0..+0x2E7) to `out`, and `out[6] = m_colorization.opaqueBlend`.
2. Pick a color: if `opaqueBlend` → `m_themeColorA` (+0x2B8); else if `(a2 && m_fAnyWindowMaximized) || a3` → `m_themeColorC` (+0x2C0); else `m_themeColorB` (+0x2BC).
3. `CGlassColorizationParameters::AdjustWindowColorization(out, &color, a5, opaqueBlend != 0, a4)`.

### `CDesktopManager::SetGlassColorizationColorResource(CGlassColorizationResources*, bool, bool, bool, float)` — 0x7FF72FA4420
Builds a default `CGlassColorizationParameters` (ctor), then `GetEffective...` into it, then `CGlassColorizationResources::Update(res, &params)`. MIL 0x285 on failure.

### `CDesktopManager::GetAdjustedEnvironmentMapOpacity(float a) const` — 0x7FF72FA8E98
`return (float)(m_colorization.glassReflectionIntensity / 50.0) * a;`

### `void CDesktopManager::UpdateBackdropGlass()` — PORT10, not in the original
DirectComposition's acrylic draws as an accent's state 3, without its environment map (`../../docs/accent-plan.md` §9).
Sends OpenDWM's `COMPOSITION_SETBACKDROPGLASS` (`0x4F79`, 52 bytes, no resource; `milcore.h`) on `m_pChannel` with what
an active, normal window's frame (`s_rgpwfWindowFrames[0]`) draws its glass with:
`GetEffectiveGlassColorizationParameters(false, false, false, frame->m_colorizationAlpha)`'s colour and afterglow in
scRGB, its three balances over 100 (as `CGlassColorizationResources::Update`) and its opaque blend. Nothing without
frames; a failed send is traced (40302). Called off Windows 7 by `UpdateSettings` and `CWindowList::SetColorizationParameters`.

### Animation clock and event thread

### `static CDesktopManager::CheckForActiveAnimations()` — 0x7FF72FAAE5C
`r = (dword[196] != 0) && (m_bRoundTripPending == 0)`; `m_bAnimationsActive = r`; return `r`. (`dword[196]` = number of registered global-time visuals.)

### `static double CDesktopManager::GetGlobalTime()` — 0x7FF72FAAE80
Returns `m_globalTime` (+0x2F0). Callers: CTimeline, CTimelineBase, CIconicBitmapRegistry.

### `HRESULT CDesktopManager::UpdateSceneImpl(void)` — 0x7FF72FA10B0
`m_pSceneRootVisual->RenderRecursive()` (MIL 0x3F1); `m_pWindowList->DestroyPendingSprites()`. Then, if animations are not active, visuals are registered (`count != 0`) and no round trip is pending: `m_bRoundTripPending = 1` and `SendRoundTripRequest(NULL)` (MIL 0x406 on failure, no commit). Finally `MilChannel_CommitChannel` (MIL 0x409). The reply (`CWindowList::ProcessBackChannelMessage`, type 8) leads to `PostStartAnimations`, so animations only run once dwmcore has caught up.

### `static HRESULT CDesktopManager::ProcessAnimationTick(LARGE_INTEGER* last, LARGE_INTEGER* freq, bool* dirty)` — 0x7FF72FAB204
Under the CS: `QueryPerformanceCounter(&now)`; if `*last == -1` then `*last = now` (first tick); `dt = (double)(int)(now.LowPart - last.LowPart) / (double)(int)freq.QuadPart` (note: 32-bit low-part subtraction). ETW `UdwmAnimation_Info` if enabled. `UpdateGlobalTime(dt, dirty)`; on success `*last = now`.

### `HRESULT CDesktopManager::UpdateGlobalTime(double dt, bool* dirty)` — 0x7FF72FAB310
1. If `(m_startupFlags0 & 4) && (GetKeyState(VK_SHIFT=0x10) & 0xFF80)`: `dt /= 20.0`.
2. `m_globalTime += dt`.
3. If `count != 0`: `*dirty = true`; for each registered visual call vslot +0x60 (`CFlip3D::OnGlobalTimeUpdated` slot 12, the `CVisual` vslot 12) — stops at first failure (MIL 0x4A4). The loop bound is the count read before the loop; a callback that unregisters would make it read a removed entry (`udwm.md` §16.14, guarded in `/src`).
4. Else if `m_fIconicRequestsPending`: `CIconicBitmapRegistry::ProcessTick(m_pIconicRegistry)` (MIL 0x4AA).

### `static HRESULT CDesktopManager::UnregisterForGlobalTimeChangeNotification(CVisual*)` — 0x7FF72FAB3D0
Linear search of the visual array; if found, shift the tail down one slot, decrement `count`, and `CBaseObject::Release(visual)`. Returns true when removed.

### `static HRESULT CDesktopManager::RegisterForGlobalTimeChangeNotification(CVisual*)` — 0x7FF72FAB88C
If `count+1` exceeds the DynArray capacity: `DynArrayImpl<0>::AddMultipleAndSet(this+0x2F8, 8, 1, &v)` (MIL 0xBB on fail), else store at `data[count]` and `count++`. Then `CBaseObject::AddRef(visual)`. Errors: `E_INVALIDARG` (0x80070057, MIL 0xB0) on overflow of `count+1`.

### `static HRESULT CDesktopManager::HandleThreadMessage(uint msg, WPARAM wParam, LPARAM lParam)` — 0x7FF72FAB820
Details in "Message and hotkey handling".

### `HRESULT CDesktopManager::SendRoundTripRequest(uint* outCounter)` — 0x7FF72FAB8F0
`counter = m_roundTripCounter++`; `MilResource_SendCommand({3 (cmd), counter}, 8, m_pChannel)`; `*outCounter = counter` on success. MIL 0x3D9.

### `HRESULT CDesktopManager::PostStartAnimations(void)` — 0x7FF72FAB9EC
`m_bRoundTripPending = 0`; `PostThreadMessageW(GetThreadId(m_hEventThread), WM_USER=0x400, 0, 0)`. MIL 0x41F.

### `static bool CDesktopManager::AdjustDesktopWindowSize(HWND, RECT* out)` — 0x7FF72FAD7B0
If `hwnd == m_pWindowList->+0x1D8` (desktop replacement HWND): `GetMonitorInfoW(MonitorFromWindow(NULL, MONITOR_DEFAULTTOPRIMARY))` → `out = rcMonitor`, return true. Else `out.x = out.y = 0` (width/height untouched) and return false.

### `static HRESULT CDesktopManager::GetSharedAmbientLight(CResource** out)` — 0x7FF72FAEBB0
If `m_pSharedAmbientLight` is null: `CResource::Create(7, m_pChannel, &m_pSharedAmbientLight)`, then `CResource::Send(res, {cmd 125, 0, ms, ms, ms, ms, 0, 0}, 0x20)` where `ms = CLivePreview::ms_opacityGlassSheet` (see Open questions). Returns a new reference (`AddRef`).

### Settings, theme, colorization

### `void CDesktopManager::UnloadTheme(void)` — 0x7FF72FB5E24
`CTopLevelWindow::CleanupThemeStatics()`; `CWindowIconic::CleanupThemeStatics()`; `CloseThemeData(m_hThemeDWM)` (+0x328 cleared); `FreeLibrary(m_hThemeModule)` (+0x330 cleared).

### `HRESULT CDesktopManager::LoadTheme(void)` — 0x7FF72FB98BC
1. `m_hThemeDWM = OpenThemeData(NULL, L"DWMWindow")`. Fail: `GetLastError`, step-id 407/411.
2. `GetCurrentThemeName(buf[260], 260, ...)`.
3. `m_hThemeModule = LoadLibraryExW(buf, NULL, LOAD_LIBRARY_AS_DATAFILE=2)`. Fail: 411.
4. `CTopLevelWindow::EnsureImages(m_pChannel)` (414), `CWindowIconic::EnsureThemeStatics()` (415).
5. `GetThemeInt(m_hThemeDWM, 0, 0, 2431, &m_themeColorA)` (418); `GetThemeInt(m_hThemeDWM, 56, 1, 2431, &m_themeColorB)` (419); `GetThemeInt(m_hThemeDWM, 56, 3, 2431, &m_themeColorC)` (420).
6. Any failure: `DoStackCapture(hr, id)`; returns `0x88980701`. Success returns 0.

**PORT10 (Windows 10 port, not in the original):** steps 1 and 2 go through the theme source
(`src/platform/ThemeSource`, `udwm.md` §18), and `UnloadTheme`'s `CloseThemeData` through `ThemeSource::CloseTheme`.
With the System backend (always on Windows 7) the calls are exactly the ones above. With the File backend, step 1
is `OpenThemeDataFromFile` on the loaded .msstyles, step 2 returns that file's path, and `UnloadTheme` frees the
file after closing the theme. Step 1 chooses the backend and the file from the user's settings each time.

### `HRESULT CDesktopManager::SetupColorization(bool a2, bool a3)` — 0x7FF72FB78AC
1. `m_bColorizationPowerMode = a3`.
2. `ResetToDefaults(&m_colorization)`.
3. If `!(m_startupFlags1 & 2)`: `hr = DwmpReadColorizationParameters(&m_colorization)` (reads HKCU `Software\Microsoft\Windows\DWM` values `ColorizationColor`, `ColorizationColorBalance`, `ColorizationAfterglow`, `ColorizationAfterglowBalance`, `ColorizationBlurBalance`, `ColorizationGlassReflectionIntensity`, `ColorizationOpaqueBlend`; all seven must exist). If `hr >= 0` skip the policy block.
4. If `m_startupFlags1 & 0x10` (policy override): `DwmRegGetPolicyDword` for `DefaultColorizationColorAlpha`, `...Red`, `...Green`, `...Blue` (missing values read as 0; the `DwmRegGetPolicyDword` result is ignored), `ResetToDefaults`, `color = 0xFF000000 | R<<16 | G<<8 | B`, `colorBalance = alpha*100/255`, `blurBalance = 100 - colorBalance`.
5. If `a3` (power mode): `opaque = DwmRegGetPreferenceDword("ColorizationMaxPowerOpaqueBlend")`: if the read fails, `opaque = 1`; else `opaque = value != 0`. Set `hr = E_FAIL`.
6. Else if `hr < 0`: `opaque = a2`.
7. `ApplyColorizationParameters(this, &m_colorization, (hr >= 0), true)`.

### `void CDesktopManager::ApplyColorizationParameters(const CGlassColorizationParameters* p, bool loaded, bool a4)` — 0x7FF72FB7950
If `p != &m_colorization`: copy 28 bytes (7 DWORDs). Then `CGlassColorizationParameters::Apply(&m_colorization, IsFeatureEnabled(0) == 0, m_bColorizationPowerMode, loaded, a4)`.

### `void CDesktopManager::UpdateWindowShadows(void)` — 0x7FF72FB8DC4
`SystemParametersInfoW(SPI_GETDROPSHADOW, 0, &m_fDropShadow, 0)`.

### `void CDesktopManager::ShowDesktopWindowReplacement(bool)` — 0x7FF72FB5B30
`v = a2 && !m_bRedirShuttingDown`; if `m_fDesktopReplacementWanted != v` → store; create or destroy the replacement.

### `void CDesktopManager::DestroyDesktopWindowReplacement(void)` — 0x7FF72FB5B58
`CVisual::ClearInstructions(m_pSceneRootVisual)` if non-null.

### `void CDesktopManager::CreateDesktopWindowReplacement(void)` — 0x7FF72FB9EE4
If `*(int*)(m_pSceneRootVisual + 216) == 0` (no instructions on the scene root): `EnumDisplayMonitors(NULL, NULL, CreateDesktopWindowForMonitor, 0)`.

### `static BOOL CDesktopManager::CreateDesktopWindowForMonitor(HMONITOR, HDC, RECT* r)` — 0x7FF72FB9F14
Always returns 1 (continue enumeration). For monitor rect `r`:
1. Clip region `CreateRectRgn(0,0,w,h)`; 32bpp `CreateBitmap(w, h, 1, 32, NULL)`; `CreateCompatibleDC`; `SelectObject`; `SelectClipRgn`; `SetWindowOrgEx(dc, r.left, r.top)`.
2. `PaintMonitor(hMonitor, dc, r)`.
3. `IWICImagingFactory::CreateBitmapFromHBITMAP(m_pWICFactory (vslot +0xA8), hBitmap, NULL, WICBitmapIgnoreAlpha=2, &wicBitmap)`.
4. `CBitmapSource::Create(wicBitmap, NULL, m_pChannel, &src)`; `CDrawImageInstruction::Create(src, r, &instr)`; `CVisual::AddInstruction(m_pSceneRootVisual, instr)`.
5. Clean-up: `DeleteDC`, `DeleteObject`, release everything. Error IDs 0x954, 0x962, 0x964, 2398, 2400, 2406.

### `static bool CDesktopManager::IsLivePreviewAllowed(void)` — 0x7FF72FBF8E4
`pv = RegGetValueW(HKCU, L"Software\\Microsoft\\Windows\\DWM", L"EnableAeroPeek", RRF_RT_REG_DWORD=0x10, ...)`. If that fails, read the same value from HKLM; if HKLM read also fails, `pv = 1` (default ON). Return `pv != 0 && !(m_startupFlags1 & 1) && IsFeatureEnabled(4)`.

### `void CDesktopManager::ModeChangeImpl(void)` — 0x7FF72FC3D30
If `m_fDesktopReplacementWanted`: destroy then create the replacement.

### Render target

### `HRESULT CDesktopManager::CreateDesktopRenderTarget(void)` — 0x7FF72FB64B8
1. `CResource::Create(0x19, m_pChannel, &m_pDesktopRenderTarget)`.
2. Send MILCMD 66 (`0x30` bytes): `{66, 0, 0 (qword), 0x10000 (1.0 16.16), 0x10000, 0, 0, 0, 0, usage, 1}`, `usage = (m_fUsePremultRT ? 66584 : 66588)` (66584 = 0x10418).
3. `h = (m_pChannel->root...)`: send MILCMD 69 `{69, 0, h}` (12 bytes) where `h` = dword at `*(qword*)(m_pColorRootVisual+0x10) + 0x18` (the root visual's MIL resource handle, `CVisual::m_pVisualRes->handle`; 0 if absent).
4. `CMagnifierControl::SetRenderTarget(m_pMagnifier, m_pDesktopRenderTarget)`.
Failure: the RT is released (`CBaseObject::Release`) but `+0x40` is left set (`udwm.md` §16.12, cleared in `/src`). IDs 0x30F, 0x32F, 0x334, 0x337. Command 66 layout: `{66, h, qword 0, 0x10000 (+0x10), 0x10000 (+0x14), 4 × 0, usage (+0x28), 1 (+0x2C)}`.

### `HRESULT CDesktopManager::EnableRenderTargetImpl(bool enable)` — 0x7FF72FB5CF0
If `enable != (m_pDesktopRenderTarget != NULL)`: enable → `CreateDesktopRenderTarget()`, and if `m_fDesktopReplacementWanted` → `CreateDesktopWindowReplacement()`; disable → `ReleaseDesktopRenderTarget()` and `DestroyDesktopWindowReplacement()` if wanted. Then `DwmRedirectionManagerSetClientRenderTarget(RT->+0x10 channel, RT->+0x18 handle)` (handle 0 when RT null).

### `HRESULT CDesktopManager::ReleaseDesktopRenderTarget(void)` — 0x7FF72FBFEDC
If RT: `CMagnifierControl::SetRenderTarget(m_pMagnifier, NULL)`; send MILCMD 69 `{69, 0, 0}` (12 bytes) to the RT; `Release` the RT, null it.

### Window classes and input hooks

### `static HRESULT CDesktopManager::RegisterWindowClass(const WCHAR* name, WNDPROC proc, ATOM* out)` — 0x7FF72FB67F8
`WNDCLASSW { style 0; lpfnWndProc = proc; hInstance = g_hInstance; hCursor = LoadCursorW(NULL, IDC_ARROW=0x7F00); lpszClassName = name; others zero }`; `*out = RegisterClassW(&wc)`. Failure with `ERROR_CLASS_ALREADY_EXISTS` (0x80070582) is treated as success (returns 0).

### `static HRESULT CDesktopManager::EnableInputHooksHelper(bool enable, bool createZeroSize, const WCHAR* className, HWND* pHwnd)` — 0x7FF72FBFAE4
- Disable (`enable == 0`): if `*pHwnd`: `LockSetForegroundWindow(LSFW_UNLOCK=2)` (the window procedures below lock the foreground while the input window holds it), `PostMessageW(*pHwnd, WM_CLOSE=0x10, 0, 0)`, `*pHwnd = NULL`, then `RegisterHotkeys(1)`. Until 2026-12-20 the doc named 2 `LSFW_LOCK` and 1 `LSFW_UNLOCK` (winuser.h: `LSFW_LOCK` 1, `LSFW_UNLOCK` 2), and `/src` followed the names: every Flip3D or peek left the foreground locked by dwm.exe, so on 19041 explorer could no longer move the foreground on a virtual desktop switch or open Task View (`../../docs/win10-19041-plan.md` §6, 2026-12-20).
- Enable: `SendNotifyMessageW(GetForegroundWindow(), WM_CANCELMODE=0x1F, 0, 0)`; create the popup: `CreateWindowExW(WS_EX_TOPMOST|WS_EX_TOOLWINDOW (0x88), className, NULL, WS_POPUP (0x80000000), rect, NULL, NULL, g_hInstance, NULL)`. `rect` is zero when `createZeroSize`, else the virtual screen `(m_vsLeft, m_vsTop, m_vsWidth, m_vsHeight)` (read as `_mm_loadu_si128(this+0x280)`). On success: `*pHwnd = hwnd`; if not zero-size: `SetForegroundWindowAsync(hwnd, hwnd, 1)` and `SetCursor(LoadCursorW(NULL, IDC_ARROW))`; then `RegisterHotkeys(0)`. Failure: MIL 0x8E0 (E_HANDLE-ish `0x80070006`) and rollback by recursion `EnableInputHooksHelper(0,0,...)`.

### `static HRESULT CDesktopManager::EnableGlobalInputHooks(bool enable)` — 0x7FF72FBFB8C
`EnableInputHooksHelper(enable, 0, L"Flip3D", &m_hwndFlip3DHook)`.

### `static HRESULT CDesktopManager::EnableLivePreviewInputHooks(bool enable, bool createZeroSize)` — 0x7FF72FBFBB0
Disable first calls `CIconicBitmapRegistry::OnLivePreviewDismissed(m_pIconicRegistry)` and `RemovePropW(m_hwndLivePreviewHook, String)`. Then `EnableInputHooksHelper(enable, createZeroSize, L"LivePreview", &m_hwndLivePreviewHook)`. Enable path: `SetPropW(hwnd, String, (HANDLE)1)`.

### `static HRESULT CDesktopManager::RegisterHotkeys(bool enable)` — 0x7FF72FB5BF4
Early return if `m_bHotkeysRegistered == enable` or the event thread handle is null. Off the event thread: `PostRegisterHotkeys(enable)` and return. On the event thread: `m_bHotkeysRegistered = enable`; for each of the 3 entries of `s_rgHotKeys` (12-byte records `{DWORD id; DWORD fsModifiers; DWORD vk}`) call `RegisterHotKey(NULL, id, fsModifiers, vk)` (enable) or `UnregisterHotKey(NULL, id)` (disable). MIL ids 2790 (register) / 2794 (unregister), decimal as in the source.

### `void CDesktopManager::PostRegisterHotkeys(bool enable)` — 0x7FF72FD1C20
`PostThreadMessageW(GetThreadId(m_hEventThread), WM_USER+2=0x402, enable, 0)`.

### `HRESULT CDesktopManager::PostActivateLivePreview(const MILCMD_DWM_REDIRECTION_ACTIVATELIVEPREVIEW* a)` — 0x7FF72FB60C0
1. If `a->bActive`: `SQMLivePreviewTrigger(a->trigger)` (WinSqm stream 4017).
2. `req = WPF heap Alloc(32)`; `req = {DWORD active = a->dw1; ... HWND hwndA = a->q1; HWND hwndB = a->q2; DWORD mode = a->dw6; DWORD arg = a->dw7}` (offsets +0 dword, +8 qword, +16 qword, +24 dword, +28 dword).
3. `PostThreadMessageW(GetThreadId(m_hEventThread), WM_USER+5=0x405, (WPARAM)req, 0)`. On post failure the request is NOT freed (leak in the original, `udwm.md` §16.11, freed in `/src`). The message's `+0x18` is the SQM trigger (`LIVEPREVIEW_TRIGGER`), `+0x1C` the flags passed to `CLivePreview::Activate`. MIL 0x7DE (no thread) / 0x7E7 (alloc) / 0x7F4 (post).

### `static HRESULT CDesktopManager::ActivateLivePreview(LivePreviewRequest* req)` — 0x7FF72FB61B0
`CLivePreview::Activate(m_pLivePreview, req->active != 0, req->hwndA, req->hwndB, req->mode == 2, req->arg)`; then `WPF heap Free(req)` (vslot +0x20) only when `Activate` succeeded; on failure the request leaks (MIL 0x813; `udwm.md` §16.11, always freed in `/src`).

### `static HRESULT CDesktopManager::SQMLivePreviewTrigger(LIVEPREVIEW_TRIGGER t)` — 0x7FF72FC0F48
If `WinSqmIsOptedIn_CachedInDwm()`: `WinSqmAddToStream(0, 4017, 1, {1, 0, t})`.

### Window procedures

### `static LRESULT CDesktopManager::DwmInputWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)` — 0x7FF72FD1318
Class `"Flip3D"` (the hook window). Under the CS. Dispatch:
- If `CFlip3D` state (`m_pFlip3D->+0xE4`) is 2 or 3 (exiting): ignore → `DefWindowProcW`.
- `msg > 0x112`: `msg < 0x200` → default. `msg in {0x200, 0x201, 0x202, 0x20A (WM_MOUSEWHEEL), 0x20E (WM_MOUSEHWHEEL)}` → `ProcessInput(msg, wParam, lParam)`. `msg == 0x319` (WM_APPCOMMAND): cmd = `(lParam>>16)&0xFFF`; `1` (BROWSER_BACKWARD) → `RotateList(+120)`, `2` (BROWSER_FORWARD) → `RotateList(-120)` (only when state != 0); `54` → `HandleThreadMessage(0x401, 0, 0)`. `msg == 0x404` (WM_USER+4): `SetWindowPos(wParam, HWND_TOPMOST, 0,0,0,0, lParam ? 0x43 : 0x53)` (the decompiled `HWND_MESSAGE|2` is `HWND_TOPMOST` = -1).
- `msg == 0x112` (WM_SYSCOMMAND): `(wParam & 0xFFF0) == 0xF140` (SC_SCREENSAVE) → `BeginExitView()`.
- `msg == 0x006` (WM_ACTIVATE): `CFlip3D::OnActivate(LOWORD(wParam) != 0)`.
- `msg == 0x01F` (WM_CANCELMODE) → `BeginExitView()`.
- `msg == 0x03D` (WM_GETOBJECT): only for `lParam == OBJID_CLIENT (0xFFFFFFFC)` or `0`: lazy `CoInitializeEx(0, 6)` (if not yet, `m_bComInitialized = 1`), `CFlip3DAccessible::Create(&m_pFlip3DAccessible)`, then `AccessibleObjectFromWindow`-style `LresultFromObject(IID_IAccessible, wParam, pAcc)`.
- `msg == 0x047` (WM_WINDOWPOSCHANGED): if `WINDOWPOS.flags & SWP_SHOWWINDOW (0x40)`: `SetForegroundWindow(hwnd)`; if it succeeded, `LockSetForegroundWindow(LSFW_LOCK=1)` (released by `EnableInputHooksHelper`'s disable path); on failure `BeginExitView()`.
- `msg == 0x100/0x101/0x104/0x105` (keys): `ProcessInput`.
- Anything else: `DefWindowProcW`.
Return value for handled input is 0 (or 1 if the handler failed).

### `static LRESULT CDesktopManager::DwmLivePreviewWndProc(HWND, UINT, WPARAM, LPARAM)` — 0x7FF72FC0C14
Class `"LivePreview"`. Under the CS:
- `WM_ACTIVATE (6)`: if `LOWORD(wParam) == 0` → `CLivePreview::Activate(m_pLivePreview, false, 0, 0, true, 0)`.
- `WM_CANCELMODE (0x1F)`: same deactivate.
- `WM_WINDOWPOSCHANGED (0x47)`: `if (WINDOWPOS.flags & 0x40) { if (SetForegroundWindow(hwnd)) LockSetForegroundWindow(LSFW_LOCK=1); else deactivate; }`.
- `WM_KEYUP (0x101)`: `wParam == 91 (VK_LWIN) or 92 (VK_RWIN)` → deactivate.
- `WM_USER+4 (0x404)`: `SetWindowPos(wParam, HWND_TOPMOST, 0,0,0,0, lParam ? 0x43 : 0x53)`.
- Otherwise `DefWindowProcW`.

### `static HRESULT CDesktopManager::ProcessInput(UINT msg, WPARAM wParam, LPARAM lParam)` — 0x7FF72FD1930
Under the CS; forwards to `CFlip3D`:
- `WM_KEYDOWN (0x100)` / `WM_SYSKEYDOWN (0x104)`: `ProcessKeyboardInput(true, wParam, (lParam & 0x40000000) != 0)` (bit 30 = previous key state = auto-repeat).
- `WM_KEYUP (0x101)` / `WM_SYSKEYUP (0x105)`: `ProcessKeyboardInput(false, wParam, ...)`.
- `WM_MOUSEMOVE (0x200)`: `ProcessMouseMove(pt, isButton=false, MK_flags=LOWORD(wParam))`.
- `WM_LBUTTONDOWN/UP (0x201/0x202)`: `ProcessMouseMove(pt, isButton=true, LOWORD(wParam))`.
- `WM_MOUSEWHEEL (0x20A)` / `WM_MOUSEHWHEEL (0x20E)`: `ProcessMouseWheel(HIWORD(wParam) (signed), msg == 0x20E)`.
`pt = (short)lParam, (short)(lParam>>16)` (client-relative, not converted).

### Flip3D control

### `HRESULT CDesktopManager::StartFlip3D(bool sticky)` — 0x7FF72FD1AA4 (static)
`m_pFlip3D->EnterView(sticky)`; MIL 0x923.

### `HRESULT CDesktopManager::StopFlip3D(void)` — 0x7FF72FD1B18 (static)
`m_pFlip3D->BeginExitView()`; MIL 0x933.

### `HRESULT CDesktopManager::PostStartOrStopFlip3D(bool)` — 0x7FF72FD188C
`PostThreadMessageW(GetThreadId(m_hEventThread), WM_USER+1=0x401, 0, 0)`. The `bool` argument is unused in the body. MIL 0x7B7 / 0x7AF.

### `static HRESULT CDesktopManager::SetForegroundWindowAsync(HWND target, WPARAM wnd, bool show)` — 0x7FF72FD1B64
`PostMessageW(target, WM_USER+4=0x404, wnd, show)`. `target` is the hook window (`m_hwndFlip3DHook`) when called from `CFlip3D`. MIL 0xA10.

### `static HRESULT CDesktopManager::HandleThreadMessage(...)` details — 0x7FF72FAB820
- Applies when `msg == 1025 (WM_USER+1)` or `(msg == 786 WM_HOTKEY && wParam <= 2)`, and the live preview is not active (`m_pLivePreview->+0xE0 == 0`):
  - `WM_USER+1` with Flip3D already active (`m_pFlip3D->+0xE4 != 0`) and `lParam == 0` → `StopFlip3D()`.
  - Otherwise: `sticky = (msg == 1025) ? 1 : (wParam == 2)`; `StartFlip3D(sticky)`.
- `WM_USER+2 (1026)`: `RegisterHotkeys(wParam != 0)`.
- `WM_USER+3 (1027)`: `hwnd = wParam`; if `!IsWindowEnabled(hwnd)`: `hwnd = GetLastActivePopup(GetAncestor(hwnd, GA_ROOTOWNER=3))`; `SwitchToThisWindow(hwnd, TRUE)`.
- `WM_USER+5 (1029)`: `ActivateLivePreview((LivePreviewRequest*)wParam)` under the CS.
- Called from the event thread only for thread messages (`Msg.hwnd == 0`).

### Destruction

### `virtual CDesktopManager::~CDesktopManager(void)` — 0x7FF72FC00B0
In order: `vptr = CDesktopManager::vftable`; `m_pFlip3D->ImmediateExitView()` if set; release all `m_globalTimeVisuals` (DetachData, `Release` each, `Free` the array); `m_pWindowList->vslot+0x118(1)` (delete) and null; `Release(m_pFlip3D)`; `Release(m_pLivePreview)`; `Release(m_pSceneRootVisual)`; `Release(m_pColorRootVisual)`; `Release(m_pMagnifier)`; `Release(m_pSharedAmbientLight)`; glyph cache: `~CGlyphCache()` and `Free`; iconic registry: vslot 0 `(1)` (deleting dtor); `Release(m_pDesktopRenderTarget)`; `UnloadTheme()`; `MilConnection_DestroyChannel(m_pChannel)`; `m_pWICFactory->Release()` (vslot +0x10); `s_pDesktopManagerInstance = NULL`; `DynArrayImpl<0>::~DynArrayImpl(this+0x2F8)`; `CBaseObject::~CBaseObject`.

Note: `m_pFlip3DAccessible` (+0x2B0) and the `m_pWindowList` pointers are not released in the same way: the accessible object is released from the event thread (`DwmEventThreadProc` exit path) only if the thread ran that path.

### `HRESULT CDesktopManager::NotifyRedirectionShutdown(void)` — 0x7FF72FBFD4C
1. `m_bRedirShuttingDown = 1`.
2. `EnableRenderTargetImpl(false)` (MIL 0x169 on fail).
3. `m_startupFlags0 |= 0x10`.
4. ETW `UdwmShutdownMessage_Info`.
5. `DestroyDesktopWindowReplacement()`.
6. If `m_hEventThread`: `PostThreadMessageW(GetThreadId(thread), WM_QUIT=0x12, 0, 0)`; then `LeaveCriticalSection`; `WaitForSingleObject(thread, INFINITE)`; `EnterCriticalSection`; `CloseHandle`; `m_hEventThread = NULL`.

### `HRESULT CDesktopManager::PostRegisterHotkeys` — see above.

## Constants, strings, registry values, messages

### Registry values read (HKCU unless noted; `DwmRegGetDword` = `RegGetValueW(hkey, sub, name, 0x20000010 = RRF_RT_REG_DWORD|RRF_ZEROONFAILURE, NULL, &v, &4)`; the output DWORD is zeroed on failure)

| Path | Value | Read by | Default if absent |
|---|---|---|---|
| `Software\Microsoft\Windows\DWM` (HKCU) | `ColorizationColor`, `ColorizationColorBalance`, `ColorizationAfterglow`, `ColorizationAfterglowBalance`, `ColorizationBlurBalance`, `ColorizationGlassReflectionIntensity`, `ColorizationOpaqueBlend` (all REG_DWORD) | `DwmpReadColorizationParameters` (`_global.c` 0x7FF72FB8758) | Read fails → `ResetToDefaults` + fallback (`a2`, policy). All seven must be present; a missing one fails the whole read |
| `Software\Microsoft\Windows\DWM` (HKCU then HKLM) | `ColorizationMaxPowerOpaqueBlend` | `DwmRegGetPreferenceDword` (`_global.c` 0x7FF72FB897C) | opaque = 1 on failure |
| `Software\Policies\Microsoft\Windows\DWM` (HKLM then HKCU) | `DefaultColorizationColorAlpha`, `...Red`, `...Green`, `...Blue` | `DwmRegGetPolicyDword` (`_global.c` 0x7FF72FE032C) | 0 (result ignored) |
| `Software\Microsoft\Windows\DWM` (HKCU then HKLM) | `EnableAeroPeek` | `IsLivePreviewAllowed` | 1 (ON) if both absent |

### Strings and atoms

| Address | Use |
|---|---|
| `L"Flip3D"` | hook window class (`DwmInputWndProc`) |
| `L"LivePreview"` | hook window class (`DwmLivePreviewWndProc`) |
| `L"DWMWindow"` | theme class for `OpenThemeData` |
| `L"Shell_TrayWnd"` | `FindWindowW` in `CFlip3D::SelectWindow` (see CFlip3D.md) |
| `L"DefaultColorization*"` | policy values (above) |
| `String` (0x7FF72FEA2A8, inline `.data` UTF-16) | `L"LivePreviewWindow"`: window-property name for the live-preview hook window (`SetPropW`/`RemovePropW`) |

### Window messages used (thread messages to `m_hEventThread` unless noted)

| Value | Name | Handler |
|---|---|---|
| 0x0010 | WM_CLOSE | hook window disable (`EnableInputHooksHelper`) |
| 0x0012 | WM_QUIT | `NotifyRedirectionShutdown` → event thread exit |
| 0x0400 | WM_USER | wake-up from `PostStartAnimations` |
| 0x0401 | WM_USER+1 | `HandleThreadMessage` 1025: toggle Flip3D (`PostStartOrStopFlip3D`, Flip3D appcommand 54) |
| 0x0402 | WM_USER+2 | `RegisterHotkeys(wParam)` (`PostRegisterHotkeys`) |
| 0x0403 | WM_USER+3 | `SwitchToThisWindow(wParam)` (from `CFlip3D::ImmediateExitView`/`SelectWindow`) |
| 0x0404 | WM_USER+4 | posted to the hook window; `SetWindowPos(wParam, HWND_TOPMOST, …)` (`SetForegroundWindowAsync`) |
| 0x0405 | WM_USER+5 | `ActivateLivePreview(req)` (`PostActivateLivePreview`) |
| 0x0006 | WM_ACTIVATE | Flip3D / live preview deactivation |
| 0x001F | WM_CANCELMODE | exit Flip3D / deactivate live preview |
| 0x003D | WM_GETOBJECT | Flip3D accessibility |
| 0x0047 | WM_WINDOWPOSCHANGED | foreground-lock release when SWP_SHOWWINDOW |
| 0x0100/0x0101/0x0104/0x0105 | WM_KEYDOWN/KEYUP/SYSKEYDOWN/SYSKEYUP | `ProcessInput` |
| 0x0112 | WM_SYSCOMMAND | `SC_SCREENSAVE (0xF140)` → exit Flip3D |
| 0x0200–0x0202, 0x020A, 0x020E | mouse, wheel, hwheel | `ProcessInput` |
| 0x0312 | WM_HOTKEY | `HandleThreadMessage`; hotkey id 0..2 |
| 0x0319 | WM_APPCOMMAND | BROWSER_BACKWARD (1) / BROWSER_FORWARD (2) / cmd 54 |

### Hotkeys

`s_rgHotKeys` (`0x7FF72FEA250`) holds 3 entries of 12 bytes `{id, fsModifiers, vk}`: `{0, MOD_WIN (8), VK_TAB (9)}` = Win+Tab, `{1, MOD_WIN|MOD_SHIFT (0xC), VK_TAB}` = Win+Shift+Tab, `{2, MOD_WIN|MOD_CONTROL (0xA), VK_TAB}` = Win+Ctrl+Tab (read from the DLL's `.data`). Sticky mode is `id == 2` (Win+Ctrl+Tab keeps Flip3D open after the keys are released); ids 0/1 start non-sticky.

SL property names (`off_7FF72FE39E8`, 7 wide-string pointers, slot 5 is NULL), all prefixed `Microsoft-Windows-DesktopWindowManager-Core-`: 0 `TransparencyAllowed`, 1 `ThumbnailsAllowed`, 2 `AnimatedTransitionsAllowed`, 3 `CompositionAllowed`, 4 `LivePreviewAllowed`, 5 none, 6 `Flip3dAllowed`.

### Event-window and shell messages

| Value | Use |
|---|---|
| 0x1F | `WM_CANCELMODE` sent to the foreground window when the hook window appears |
| 0x10 | `WM_CLOSE` posted to hook window on disable |
| 0x579 | `PostMessageW` to `Shell_TrayWnd` (show desktop, guess) in `CFlip3D::SelectWindow` |
| 0x8898009F | exception code raised by the event thread on failure (`RaiseException`) |
| 0x88980701 | HRESULT returned by `LoadTheme` / failures (MIL error code, guess) |
| 0x88980003 | fallback HRESULT when a Win32/GDI call fails but `GetLastError()` returns 0 (also `CheckGUIHandleQuota`'s result, see `Globals.md`) |
| 0x80070032 | `ERROR_NOT_SUPPORTED`: `EnterView` gate failure, `DwmClientStartup` default |
| 0x80070582 | `ERROR_CLASS_ALREADY_EXISTS` tolerated by `RegisterWindowClass` |

### Feature / SQM

| Value | Use |
|---|---|
| SQM stream 4017 | `WinSqmAddToStream(0, 4017, 1, {1, 0, trigger})` in `SQMLivePreviewTrigger` |

### ETW (`Microsoft_Windows_Dwm_UdwmHandle`)

Events: `UdwmStartup_Info` (startup), `UdwmShutdownMessage_Info` (redirection shutdown), `UdwmAnimation_Info` (per tick), `UdwmAllAnimationFinished_Info` (fired on the falling edge of animations), `UdwmAnimation_Start` / `UdwmAnimation_Stop` (via `Template_qp` from CFlip3D). Gate used everywhere: `dword_7FF72FEA1DC && (byte_7FF72FEA1E0 >= 4 || byte_7FF72FEA1E0 == 0) && (qword_7FF72FEA1C8 & 0x8000000000000001) != 0 && (qword_7FF72FEA1D0 & 0x8000000000000001) == qword_7FF72FEA1D0` (provider enabled at level ≥ 4 with keyword masks; guess at the exact meaning).

### Thread / process constants

- `DwmGetPriorityClass()` returns 128 (`HIGH_PRIORITY_CLASS`).
- Animation timer: due 0, period 10 ms.
- Shift slows the animation clock by 20x (`dt / 20.0`) when `m_startupFlags0 & 4`.
- `dpi / 96.0`.
- `WINCODEC_SDK_VERSION` 566 (0x236).

## Relationships

- **Owns:** `CWindowList` (480 B), `CFlip3D` (768 B), `CLivePreview` (416 B), `CMagnifierControl`, `CVisual` ×2 (color root, scene root), `CGlyphCache` (168 B), `CIconicBitmapRegistry` (112 B), `CFlip3DAccessible`, render target `CResource` (type 0x19), ambient-light `CResource` (type 7), the redirection manager, the WIC factory, the theme handles.
- **Owned by:** process-global `g_pdmInstance` (`_global.c`), created by `DwmClientStartup`, released by `DwmClientShutdown`; `DwmClientNotifyRedirectionShutdown` calls `NotifyRedirectionShutdown` (under the CS).
- **Alias:** `s_pDesktopManagerInstance` is a raw pointer valid between constructor and destructor; read by nearly every class (`CWindowList` 82 refs, `CFlip3D` 27, `CTopLevelWindow3D` 24, `CTopLevelWindow` 20, `CLivePreview` 16, `CWindowIconic` 12, `CFlip3DAccessible` 11, `CBitmapSource` 11, `CWindowData` 8, `CWindowArrangementTransition` 8, `CIconicBitmapRegistry` 7, `_global.c` 5, `CSecondaryWindowRepresentation` 5, `CDwmWinSqm` 5, `ResourceHelper` 4, `Flip3DWindow` 4, `CThumbnailVisual` 4, others 1–3).
- **Calls into:** `CVisual` (Create, AddChild, RenderRecursive, SetSize, DisableZBuffer, SetColorTransformRoot, ClearInstructions, AddInstruction), `CFlip3D` (Initialize, OnDisplayChange, ImmediateExitView, OnActivate, EnterView, BeginExitView, ProcessKeyboardInput, ProcessMouseMove, ProcessMouseWheel, RotateList), `CLivePreview` (Activate), `CMagnifierControl` (Create, SetRenderTarget), `CGlyphCache`, `CIconicBitmapRegistry` (Init, ProcessTick, OnLivePreviewDismissed), `CTopLevelWindow` (ReadSystemMetrics, ReadSystemColors, EnsureImages, CleanupThemeStatics), `CWindowIconic` (EnsureThemeStatics, CleanupThemeStatics), `CFlip3DAccessible::Create`, `CBitmapSource::Create`, `CDrawImageInstruction::Create`, `CResource::Create/Send/SendWithData`, `CWindowList` (ctor, vdtor), `CDwmWinSqm::Flip3dInvoked`, `CGlassColorizationParameters` (ctor, ResetToDefaults, Apply, AdjustWindowColorization), `CGlassColorizationResources::Update`.
- **Called by:** `DwmClientStartup`, `DwmClientShutdown`, `DwmClientNotifyRedirectionShutdown` (`_global.c`); `CWindowList` (hotkey and window-policy paths); `CTimeline`/`CTimelineBase`/`CIconicBitmapRegistry` (`GetGlobalTime`); `CFlip3D::ActivateTimeline` (Register/Unregister); `CFlip3D::SelectWindow` (`PostThreadMessage` 1027/1029 etc.).

## Layer 6 additions
- `+0x1C` UINT `m_cWindowTransitions`: running `CTopLevelWindow3D` transitions (incremented when a transition
  registers for the clock, decremented when it stops); compared with `+0x378`.
- `IsFeatureEnabled`'s cache (`0x7FF72FE9088`, `0x7FF72FEA1F0`) is held in class statics in `/src` so the host
  tests can set the licensing answer.

## Re-implementation notes

- **Layout traps:**
  - **Confirmed original bug:** the field is a 1-byte `bool` (a BOOL at +0x12 would be misaligned, so the source type must have been `bool`), but its address is passed to `SPI_GETDROPSHADOW`, which writes a 4-byte BOOL. Each call zeroes `+0x13` (`m_bAnimationsActive`), `+0x14` (`m_bRoundTripPending`) and `+0x15` (`m_bRedirShuttingDown`). It's called from the ctor (harmless, since everything is still zero) and from `UpdateSettings` when flag `0x100` is set (`WM_SETTINGCHANGE` for drop shadows). That can drop a pending round trip, or forget a redirection shutdown that already happened. Re-implement with a local `BOOL` and store `m_fDropShadow = (b != FALSE)`. Reproducing the clobber has no known benefit.
  - `m_nonClientMetrics` at +0x88 (504 bytes) occupies up to +0x280, immediately before the virtual screen block at +0x280. `UpdateSettings` writes `cbSize = 0x1F8` into +0x88 by the SPI call.
  - `m_globalTimeVisuals` (DynArrayImpl<0> at +0x2F8): this class reads the data pointer at +0x2F8, capacity at dword +0x30C and count at dword +0x310 directly (`dword[195]`, `dword[196]`). Other classes do not touch these; keep the offsets.
  - `GetGlobalTime` / `UpdateGlobalTime` work in seconds (double).
- **Ordering requirements:**
  - `Initialize` must create `CWindowList` before `DwmRedirectionManagerInitialize` (it is passed as `IDwmRedirectionClient`).
  - `m_pChannel` must exist before `CGlyphCache`, `CIconicBitmapRegistry`, `CFlip3D`, `CLivePreview`, the root visuals and the magnifier.
  - `UpdateSettings(0xD|…)` must run after `CFlip3D` is created (it calls `CFlip3D::OnDisplayChange`) and before `CLivePreview` (no hard dependency seen; keep the original order).
  - `NotifyRedirectionShutdown` must run before `~CDesktopManager` (the destructor does not stop the event thread).
- **DwmRedirectionManager imports:** `DwmRedirectionManagerInitialize(CompositionInfo*, IDwmRedirectionClient*, int (__stdcall*)(const MIL_MESSAGE*), IDwmRedirectionManager**)`; `DwmRedirectionManagerSetClientChannel(MIL_CHANNEL*)` (void); `DwmRedirectionManagerShutdown()` (void); `DwmRedirectionManagerSetClientRenderTarget(MIL_CHANNEL*, uint handle)`; `DwmVersionCheck(uint)` (0x1EB79ED4 used in `DwmClientStartup`).
- **dwmcore imports:** `MilConnection_CreateChannel(HMIL_CONNECTION*, MIL_CHANNEL* parent, MIL_CHANNEL** out)`, `MilConnection_DestroyChannel(MIL_CHANNEL*)`, `MilChannel_GetMarshalType(MIL_CHANNEL*, MilMarshalType::Enum*)`, `MilChannel_CommitChannel(MIL_CHANNEL*)`, `MilResource_SendCommand(const void* cmd, uint size, MIL_CHANNEL*)`.
- **MILCMD payloads sent directly by this class:** 3 (round-trip, 8 B), 66 (RT create, 0x30 B), 69 (RT bind / unbind, 12 B), 125 (ambient light, 0x20 B), 124/122/123 are sent by `CFlip3D` (see CFlip3D.md). `CResource::Create` type ids used: 0x19 (desktop RT), 7 (ambient light).
- **Sync:** the event thread and the message-queue owner share `s_csDwmInstance`; `NotifyRedirectionShutdown` releases the CS around `WaitForSingleObject(thread)` so the thread can take it for its exit path. Re-implement the same unlock/relock.
- **HRESULT conversion:** Win32 error → HRESULT: `hr = (err & 0xFFFF) | 0x80070000` if `err > 0`, else `hr = err` if `err <= 0`; if the result is non-negative use `0x88980003`. Used throughout (`MilInstrumentationCheckHR` callers).
- **Hex-Rays artifacts to ignore:** comparisons `this == (CDesktopManager*)-680` and `-712` in `Initialize` are compiler-generated offset checks (dead code). `CDesktopManager::PostStartOrStopFlip3D(bool)` ignores its argument. `v12` in `DwmEventThreadProc` (`v4 = v11 | *(v12+27)`) is an unassigned register; it is `v4 = active || desk->m_fIconicRequestsPending` (+0x1B, confirmed in the asm).
- **Startup order summary** (for `udwm.md`):
  1. `DwmClientStartup(si, ci)` (`_global.c` 0x7FF72FB8DE0): once-init error globals; `EnterCriticalSection`; `IsFeatureEnabled(3)`; `DwmVersionCheck(0x1EB79ED4)`; `Create(si, ci, &g_pdmInstance)`; `LeaveCriticalSection`.
  2. `Create`: CS, alloc 0x380, ctor, `Initialize`.
  3. `Initialize` steps 1–22 above. Windows created from the event thread: `Flip3D` and `LivePreview` classes.
  4. Teardown: `DwmClientNotifyRedirectionShutdown` → `NotifyRedirectionShutdown` → `WM_QUIT` to thread; `DwmClientShutdown` → `Release(g_pdmInstance)` → `~CDesktopManager`.

## Open questions
None open.

Resolved:
- ~~Constant values~~ resolved: `CLivePreview::ms_opacityGlassSheet` (float, `0x7FF72FE2888`) = **1.0f** (confirmed by the lead from the DLL bytes; most likely a pooled 1.0f literal). Used here as the 4-component colour of the ambient light (MILCMD 125).
- ~~Startup struct~~ resolved from dwm.exe (see "StartupInfo and CompositionInfo").
- ~~Event-thread `v12` artifact~~ resolved: `v12` is `r11` = `s_pDesktopManagerInstance`, which survives the `CheckForActiveAnimations` call (LTCG); the term is `desk->m_fIconicRequestsPending` (+0x1B).
- ~~+0x350 and +0x48/+0x4C~~ consumers found (see the field table). Their exact semantics come from `StartupInfo` (dwm.exe).
- ~~Desktop RT handle bind (MILCMD 69)~~ resolved: `CVisual+0x10` is the visual's `CResource*` (dwmcore visual resource, see `CVisual.md`), and `CResource+0x18` is its handle. So the command binds the colour-root visual's resource handle.
- ~~Drop-shadow consumers~~ resolved: byte reads in `CButton`, `CTopLevelMesh2DVisual` and `CTopLevelWindow` (see the field table).
- ~~Float block `+0x354..+0x378`~~ resolved: the minimize/restore animation tuning used by `CTopLevelWindow3D`. The fields are pivot (0,1,0), opacity factor 0.85, start rotation (5,8,−4)°, min-rect width factor 0.6 and x-offset factor 0.3, and the max concurrent window animations (10, int). See `CTopLevelWindow3D.md` open question 4.
- ~~+0x18 writer~~ resolved: `m_fAnyWindowMaximized`, written by `CWindowList::CheckForMaximizedChange` (see the field table).
- ~~`CDwmCS` recursion~~ resolved: `s_csDwmInstance` is passed straight to `EnterCriticalSection`/`LeaveCriticalSection` (e.g. 0x7FF72FA231F), so it's a plain `CRITICAL_SECTION`, which is recursive per thread. Nested acquisition, e.g. `DwmClientStartup` → `CDesktopManager::Create`, which takes it again, is relied on.
