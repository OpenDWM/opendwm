// PORT10: dwmcore.dll's runtime bindings (Platform.h). An X-macro list, read by Platform.h/.cpp and by
// tools/win10/audit_imports.py, which resolves each line on every build it names that has binaries in shared/dll
// (Windows 7) or shared/dll/win10_<build>. No include guard: it is included once per expansion.
//
//   PLATFORM_BIND_NAME(id, minBuild, maxBuild, dll, "export")
//   PLATFORM_BIND_ORDINAL(id, minBuild, maxBuild, dll, ordinal, "meaning")    meaning = the PDB name the audit requires
//   PLATFORM_BIND_NAME_ALSO / PLATFORM_BIND_ORDINAL_ALSO (same arguments): the binding above it on other builds
//   Builds: 7600-7601 is Windows 7, 19041-19045 one code base; PLATFORM_LATEST has no upper bound (names only).
//
// Each Windows 7 line is an import of the original that 10240 lacks or gives another meaning (docs/win10-plan.md §3).
// Imports.cpp defines the original's symbol: on Windows 7 it calls the line; elsewhere the DX-client path is off and
// the token adapter (Tokens10240.h) answers. docs/imports.md lists them all.

// user32: the DX redirection (flip-model swap chains) of Windows 7. Gone on 10240.
PLATFORM_BIND_NAME(SfmDxSetSwapChainStats, 7600, 7601, L"user32.dll", "SfmDxSetSwapChainStats")
PLATFORM_BIND_NAME(SfmDxOpenSwapChain, 7600, 7601, L"user32.dll", "SfmDxOpenSwapChain")
PLATFORM_BIND_NAME(SfmDxReleaseSwapChain, 7600, 7601, L"user32.dll", "SfmDxReleaseSwapChain")
PLATFORM_BIND_NAME(SfmDxSetSwapChainBindingStatus, 7600, 7601, L"user32.dll", "SfmDxSetSwapChainBindingStatus")
PLATFORM_BIND_NAME(SfmDxQuerySwapChainBindingStatus, 7600, 7601, L"user32.dll", "SfmDxQuerySwapChainBindingStatus")
PLATFORM_BIND_NAME(SfmDxReportPendingBindingsToDwm, 7600, 7601, L"user32.dll", "SfmDxReportPendingBindingsToDwm")

// gdi32 #1011 is AbortDoc on 10240.
PLATFORM_BIND_ORDINAL(DwmGetNotificationTokens, 7600, 7601, L"gdi32.dll", 1011, "DwmGetNotificationTokens")

// PORT10: Phase 4. gdi32 #1007 DwmHLSurfGetDirtyRgn keeps its ordinal and PDB name, but takes five arguments on
// Windows 7 and nine on 10240 (Imports.cpp): one binding per prototype. A static import bound the Windows 7 prototype,
// and 10240's wrapper wrote through stack garbage (the takeover's first crash, run t3dbg). 19041-19045: the same nine
// (gdi32 forwards it to gdi32full; docs/win10-19041-plan.md §7 Q7).
PLATFORM_BIND_ORDINAL(DwmHLSurfGetDirtyRgn, 7600, 7601, L"gdi32.dll", 1007, "DwmHLSurfGetDirtyRgn")
PLATFORM_BIND_ORDINAL(DwmHLSurfGetDirtyRgnWin10, 10240, 10240, L"gdi32.dll", 1007, "DwmHLSurfGetDirtyRgn")
PLATFORM_BIND_ORDINAL_ALSO(DwmHLSurfGetDirtyRgnWin10, 19041, 19045, L"gdi32.dll", 1007, "DwmHLSurfGetDirtyRgn")

// PORT10: Phase 4, the token adapter (Tokens10240.h). gdi32's present-history calls are shimmed on every build: on
// Windows 7 they are the original calls; on 10240 the adapter answers them from 10240's frames.
PLATFORM_BIND_NAME(D3DKMTGetPresentHistory, 7600, PLATFORM_LATEST, L"gdi32.dll", "D3DKMTGetPresentHistory")
PLATFORM_BIND_NAME(D3DKMTGetPresentQueueEvent, 7600, PLATFORM_LATEST, L"gdi32.dll", "D3DKMTGetPresentQueueEvent")
// PORT10: the driver version of an adapter without outputs, opened by its LUID (Adapters.h). Windows 7's gdi32 lacks it.
PLATFORM_BIND_NAME(D3DKMTOpenAdapterFromLuid, 10240, PLATFORM_LATEST, L"gdi32.dll", "D3DKMTOpenAdapterFromLuid")
// 10240's token and frame system calls (KernelFrame.h): dcomp.dll exports them by ordinal only. The audit names them by
// 10240 dcomp's PDB (some are Zw* there). 19041's dcomp.dll has none of these ordinals: win32u.dll exports the system
// calls by name, with the same arguments, but BeginFrame and the token thread take larger structures there
// (docs/win10-19041-plan.md §7 Q2), which KernelFrame builds by build.
PLATFORM_BIND_ORDINAL(TokenManagerOpenSectionAndEvents, 10240, 10240, L"dcomp.dll", 510, "NtTokenManagerOpenSectionAndEvents")
PLATFORM_BIND_NAME_ALSO(TokenManagerOpenSectionAndEvents, 19041, 19045, L"win32u.dll", "NtTokenManagerOpenSectionAndEvents")
PLATFORM_BIND_ORDINAL(TokenManagerThread, 10240, 10240, L"dcomp.dll", 511, "NtTokenManagerThread")
PLATFORM_BIND_NAME_ALSO(TokenManagerThread, 19041, 19045, L"win32u.dll", "NtTokenManagerThread")
PLATFORM_BIND_ORDINAL(DCompositionCreateConnection, 10240, 10240, L"dcomp.dll", 1000, "NtDCompositionCreateConnection")
PLATFORM_BIND_NAME_ALSO(DCompositionCreateConnection, 19041, 19045, L"win32u.dll", "NtDCompositionCreateConnection")
PLATFORM_BIND_ORDINAL(DCompositionDestroyConnection, 10240, 10240, L"dcomp.dll", 1002, "NtDCompositionDestroyConnection")
PLATFORM_BIND_NAME_ALSO(DCompositionDestroyConnection, 19041, 19045, L"win32u.dll", "NtDCompositionDestroyConnection")
PLATFORM_BIND_ORDINAL(DCompositionGetConnectionBatch, 10240, 10240, L"dcomp.dll", 1001, "NtDCompositionGetConnectionBatch")
PLATFORM_BIND_NAME_ALSO(DCompositionGetConnectionBatch, 19041, 19045, L"win32u.dll", "NtDCompositionGetConnectionBatch")
PLATFORM_BIND_ORDINAL(DCompositionBeginFrame, 10240, 10240, L"dcomp.dll", 1007, "NtDCompositionBeginFrame")
PLATFORM_BIND_NAME_ALSO(DCompositionBeginFrame, 19041, 19045, L"win32u.dll", "NtDCompositionBeginFrame")
PLATFORM_BIND_ORDINAL(DCompositionGetFrameSurfaceUpdates, 10240, 10240, L"dcomp.dll", 1008, "NtDCompositionGetFrameSurfaceUpdates")
PLATFORM_BIND_NAME_ALSO(DCompositionGetFrameSurfaceUpdates, 19041, 19045, L"win32u.dll", "NtDCompositionGetFrameSurfaceUpdates")
PLATFORM_BIND_ORDINAL(DCompositionGetFrameLegacyTokens, 10240, 10240, L"dcomp.dll", 1009, "NtDCompositionGetFrameLegacyTokens")
PLATFORM_BIND_NAME_ALSO(DCompositionGetFrameLegacyTokens, 19041, 19045, L"win32u.dll", "NtDCompositionGetFrameLegacyTokens")
PLATFORM_BIND_ORDINAL(DCompositionConfirmFrame, 10240, 10240, L"dcomp.dll", 1011, "NtDCompositionConfirmFrame")
PLATFORM_BIND_NAME_ALSO(DCompositionConfirmFrame, 19041, 19045, L"win32u.dll", "NtDCompositionConfirmFrame")
PLATFORM_BIND_ORDINAL(DCompositionRetireFrame, 10240, 10240, L"dcomp.dll", 1012, "NtDCompositionRetireFrame")
PLATFORM_BIND_NAME_ALSO(DCompositionRetireFrame, 19041, 19045, L"win32u.dll", "NtDCompositionRetireFrame")
PLATFORM_BIND_ORDINAL(DCompositionDiscardFrame, 10240, 10240, L"dcomp.dll", 1013, "NtDCompositionDiscardFrame")
PLATFORM_BIND_NAME_ALSO(DCompositionDiscardFrame, 19041, 19045, L"win32u.dll", "NtDCompositionDiscardFrame")
// PORT10: D2e. Composition surface helpers (DCompSurfaces.h): 10240's dcomp.dll HRESULT wrappers by ordinal; 19041's
// win32u.dll system calls by name (NTSTATUSes, taking the binding by address: DComp19041.inl).
PLATFORM_BIND_ORDINAL(ValidateCompositionSurfaceHandle, 10240, 10240, L"dcomp.dll", 500, "ValidateCompositionSurfaceHandle")
PLATFORM_BIND_NAME_ALSO(ValidateCompositionSurfaceHandle, 19041, 19045, L"win32u.dll", "NtValidateCompositionSurfaceHandle")
PLATFORM_BIND_ORDINAL(QueryCompositionSurfaceBinding, 10240, 10240, L"dcomp.dll", 503, "QueryCompositionSurfaceBinding")
PLATFORM_BIND_NAME_ALSO(QueryCompositionSurfaceBinding, 19041, 19045, L"win32u.dll", "NtQueryCompositionSurfaceBinding")
PLATFORM_BIND_ORDINAL(OpenCompositionSurfaceSwapChainHandleInfo, 10240, 10240, L"dcomp.dll", 507, "OpenCompositionSurfaceSwapChainHandleInfo")
PLATFORM_BIND_NAME_ALSO(OpenCompositionSurfaceSwapChainHandleInfo, 19041, 19045, L"win32u.dll", "NtOpenCompositionSurfaceSwapChainHandleInfo")
PLATFORM_BIND_ORDINAL(QueryCompositionSurfaceRenderingRealization, 10240, 10240, L"dcomp.dll", 508, "QueryCompositionSurfaceRenderingRealization")
PLATFORM_BIND_NAME_ALSO(QueryCompositionSurfaceRenderingRealization, 19041, 19045, L"win32u.dll", "NtQueryCompositionSurfaceRenderingRealization")
// The window an interaction's input sink routes the mouse to (DCompDecoder.cpp, the drag regions: DragRegions.h).
PLATFORM_BIND_NAME(QueryCompositionInputQueueAndTransform, 19041, 19045, L"win32u.dll", "NtQueryCompositionInputQueueAndTransform")
// Where an input sink's visual is on the screen, for the pointer's position in its window (DragRegions.cpp).
PLATFORM_BIND_NAME(UpdateInputSinkTransforms, 19041, 19045, L"win32u.dll", "NtUpdateInputSinkTransforms")
// The release of a surface update's GPU fence, through the kernel (DCompSurfaces.h).
PLATFORM_BIND_ORDINAL(SignalGpuFenceInFrame, 10240, 10240, L"dcomp.dll", 515, "SignalGpuFenceInFrame")
// PORT10: D2f / P4. The DWM channel a target's system visual is referenced on (DCompTargets.h).
// 19041: win32u exports them by name; NtDCompositionSubmitDWMBatch takes a third sync-object handle (nullptr).
PLATFORM_BIND_ORDINAL(DCompositionCreateDwmChannel, 10240, 10240, L"dcomp.dll", 1003, "ZwDCompositionCreateDwmChannel")
PLATFORM_BIND_NAME_ALSO(DCompositionCreateDwmChannel, 19041, 19045, L"win32u.dll", "NtDCompositionCreateDwmChannel")
PLATFORM_BIND_ORDINAL(DCompositionReferenceSharedResourceOnDwmChannel, 10240, 10240, L"dcomp.dll", 1014, "ZwDCompositionReferenceSharedResourceOnDwmChannel")
PLATFORM_BIND_NAME_ALSO(DCompositionReferenceSharedResourceOnDwmChannel, 19041, 19045, L"win32u.dll", "NtDCompositionReferenceSharedResourceOnDwmChannel")
// The DWM channel's batch, which carries the references until the frame that retrieves it is confirmed (DCompTargets.h).
PLATFORM_BIND_ORDINAL(DCompositionSubmitDWMBatch, 10240, 10240, L"dcomp.dll", 1006, "ZwDCompositionSubmitDWMBatch")
PLATFORM_BIND_NAME_ALSO(DCompositionSubmitDWMBatch, 19041, 19045, L"win32u.dll", "NtDCompositionSubmitDWMBatch")
// PORT10: D3 / P4. CoreMessaging, the applications' messages (AppMessages.h). 19041's IMessageSession/AttachClient
// vtables and CoreUICallSend (extra DWORD 2) are branched in AppMessages.cpp.
PLATFORM_BIND_NAME(CoreUICreate, 10240, 10240, L"CoreMessaging.dll", "CoreUICreate")
PLATFORM_BIND_NAME_ALSO(CoreUICreate, 19041, 19045, L"CoreMessaging.dll", "CoreUICreate")
PLATFORM_BIND_NAME(CoreUICallCreateConversationHost, 10240, 10240, L"CoreMessaging.dll", "CoreUICallCreateConversationHost")
PLATFORM_BIND_NAME_ALSO(CoreUICallCreateConversationHost, 19041, 19045, L"CoreMessaging.dll", "CoreUICallCreateConversationHost")
PLATFORM_BIND_NAME(CoreUICallSend, 10240, 10240, L"CoreMessaging.dll", "CoreUICallSend")
PLATFORM_BIND_NAME_ALSO(CoreUICallSend, 19041, 19045, L"CoreMessaging.dll", "CoreUICallSend")

// PORT10: Direct2D, for the strokes and paths of 19041's shape visuals (VectorShape.cpp).
PLATFORM_BIND_NAME(D2D1CreateFactory, 19041, 19045, L"d2d1.dll", "D2D1CreateFactory")

// PORT10: win32u (build 15063 and later): the Master Input Thread, which asks udwm's hit test of its extended frames
// (MitInput.h).
PLATFORM_BIND_NAME(NtMITSetInputCallbacks, 15063, PLATFORM_LATEST, L"win32u.dll", "NtMITSetInputCallbacks")
PLATFORM_BIND_NAME(NtMITActivateInputProcessing, 15063, PLATFORM_LATEST, L"win32u.dll", "NtMITActivateInputProcessing")
PLATFORM_BIND_NAME(NtMITDispatchCompletion, 15063, PLATFORM_LATEST, L"win32u.dll", "NtMITDispatchCompletion")
PLATFORM_BIND_NAME(NtMITDeactivateInputProcessing, 15063, PLATFORM_LATEST, L"win32u.dll", "NtMITDeactivateInputProcessing")
PLATFORM_BIND_NAME(NtMITGetCursorUpdateHandle, 15063, PLATFORM_LATEST, L"win32u.dll", "NtMITGetCursorUpdateHandle")
// PORT10: CoreMessaging and ISM (19041-19045): the system input service 19041's DWM runs on its MIT thread; ctfmon's
// input host waits for its input-focus endpoint, and closing windows for ctfmon (MitInput.cpp, SystemInputThreadProc).
PLATFORM_BIND_NAME(CoreUICreateEx, 19041, 19045, L"CoreMessaging.dll", "CoreUICreateEx")
PLATFORM_BIND_NAME(CreateSystemInputHost, 19041, 19045, L"ISM.dll", "CreateSystemInputHost")
PLATFORM_BIND_NAME(RegisterManipulationThread, 19041, 19045, L"ISM.dll", "RegisterManipulationThread")
PLATFORM_BIND_NAME(SetManipulationInputTarget, 19041, 19045, L"ISM.dll", "SetManipulationInputTarget")
// PORT10: ninput and win32u (19041-19045): a user's input for the interaction trackers (InteractionInput.cpp).
PLATFORM_BIND_NAME(CreateInteractionContext, 19041, 19045, L"ninput.dll", "CreateInteractionContext")
PLATFORM_BIND_NAME(DestroyInteractionContext, 19041, 19045, L"ninput.dll", "DestroyInteractionContext")
PLATFORM_BIND_NAME(ResetInteractionContext, 19041, 19045, L"ninput.dll", "ResetInteractionContext")
PLATFORM_BIND_NAME(SetPropertyInteractionContext, 19041, 19045, L"ninput.dll", "SetPropertyInteractionContext")
PLATFORM_BIND_NAME(SetInteractionConfigurationInteractionContext, 19041, 19045, L"ninput.dll", "SetInteractionConfigurationInteractionContext")
PLATFORM_BIND_NAME(RegisterOutputCallbackInteractionContext, 19041, 19045, L"ninput.dll", "RegisterOutputCallbackInteractionContext")
PLATFORM_BIND_NAME(ProcessPointerFramesInteractionContext, 19041, 19045, L"ninput.dll", "ProcessPointerFramesInteractionContext")
PLATFORM_BIND_NAME(SetMouseWheelParameterInteractionContext, 19041, 19045, L"ninput.dll", "SetMouseWheelParameterInteractionContext")
PLATFORM_BIND_NAME(GetPointerDeviceRects, 19041, 19045, L"user32.dll", "GetPointerDeviceRects")
PLATFORM_BIND_NAME(NtDCompositionUpdatePointerCapture, 19041, 19045, L"win32u.dll", "NtDCompositionUpdatePointerCapture")
