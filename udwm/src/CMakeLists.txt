# udwm_core: every re-implemented class and helper. Built once and linked into both uDWM.dll and the host
# test executable (tests/), which supplies a fake dwmcore.
add_library(udwm_core OBJECT
    # Layer 1: runtime foundation
    WPF.cpp
    CAnimatedGlassSheet.cpp
    CBaseObject.cpp
    DynArrayImpl.cpp
    Instrumentation.cpp
    Color.cpp
    Geometry.cpp
    Settings.cpp
    D2DVector2.cpp
    D2DVector3.cpp
    D2DMath.cpp
    Flip3DWindow.cpp
    CGlassColorizationParameters.cpp
    CTimelineBase.cpp
    CTimeline.cpp
    CLivePreviewTimeline.cpp
    # Layer 2: MIL resources, instructions and bitmaps
    CResource.cpp
    CRippleEffect.cpp
    ResourceHelper.cpp
    CCachedVisualImageBrushResource.cpp
    CGlassColorizationResources.cpp
    CDrawGeometryInstruction.cpp
    CDrawGlassInstruction.cpp
    CDrawImageInstruction.cpp
    CDrawMesh2DInstruction.cpp
    CDrawNineGridInstruction.cpp
    CDrawOcclusionRectangleInstruction.cpp
    CDrawScene3DInstruction.cpp
    CDrawVisualTreeInstruction.cpp
    CPopInstruction.cpp
    CPushTransformInstruction.cpp
    CRectangleInstruction.cpp
    CTextInstruction.cpp
    CBitmapSource.cpp
    CBitmapSourceArray.cpp
    Mesh2D.cpp
    CGlyphGen.cpp
    CGlyphBitmapHolder.cpp
    CGlyphCache.cpp
    # Layer 3: the visual tree
    CVisual.cpp
    CCanvas.cpp
    CClientArea.cpp
    CMeshImage.cpp
    CMeshButton.cpp
    CMesh2DVisual.cpp
    CTopLevelMesh2DVisual.cpp
    CImage.cpp
    CText.cpp
    CButton.cpp
    # Layer 4: desktop manager and window tracking
    CDesktopManager.cpp
    CWindowData.cpp
    CWindowList.cpp
    WindowHelpers.cpp
    # Stubs for later layers
    CTopLevelWindow.cpp
    CTopLevelWindow3D.cpp
    CFlip3D.cpp
    CFlip3DAccessible.cpp
    CLivePreview.cpp
    CFullScreenMagnifier.cpp
    CMagnifier.cpp
    CMagnifierControl.cpp
    CIconicBitmapRegistry.cpp
    CWindowIconic.cpp
    CWindowSnapshot.cpp
    CSecondaryWindowRepresentation.cpp
    CThumbnailData.cpp
    CThumbnailVisual.cpp
    CVirtualDesktopThumbnail.cpp
    CTransitionScheduler.cpp
    CWindowArrangementTransition.cpp
    CDwmWinSqm.cpp
    UdwmEtw.cpp
    # PORT10: the platform layer (docs/win10-plan.md): the OS build and runtime bindings, the theme source, hosted
    # mode, 10240's product policy
    platform/Platform.cpp
    platform/Imports.cpp
    platform/ThemeSource.cpp
    platform/Hosted.cpp
    platform/Licensing.cpp
    platform/UserKeys.cpp
    platform/TransitionTheme.cpp
    platform/MitHitTest.cpp
    platform/Accent.cpp
    platform/FrameMetrics.cpp
)

target_include_directories(udwm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(udwm_core PUBLIC
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0601 WINVER=0x0601 NTDDI_VERSION=0x06010000
    # Keep printf-family calls as plain imports instead of UCRT inline wrappers.
    _NO_CRT_STDIO_INLINE
)

# /Zc:threadSafeInit-: thread-safe statics need _Init_thread_* helpers that msvcrt.dll lacks.
# /Zc:sizedDealloc-: msvcrt.dll has no sized operator delete (C++14).
target_compile_options(udwm_core PUBLIC
    $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /Zc:wchar_t /GR- /Zc:threadSafeInit- /Zc:sizedDealloc->)

enable_language(ASM_MASM)

add_library(udwm SHARED
    dllmain.cpp
    exports.cpp
    guard_dispatch.asm
    udwm.def
    udwm.rc
)

set_target_properties(udwm PROPERTIES OUTPUT_NAME uDWM)

# OpenDWM's version block (udwm.rc): ../../tools/version.py writes OpenDwmVersion.h from ../../shared/version.ini at
# every build (empty values without the file), and rewrites it only when the version changes.
get_filename_component(UDWM_VERSION_TOOL "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/version.py" ABSOLUTE)
get_filename_component(UDWM_VERSION_INI "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/version.ini" ABSOLUTE)
set(UDWM_VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/version/OpenDwmVersion.h")
add_custom_target(udwm_version
    COMMAND "${Python3_EXECUTABLE}" -I "${UDWM_VERSION_TOOL}" header "${UDWM_VERSION_INI}" "${UDWM_VERSION_HEADER}"
    BYPRODUCTS "${UDWM_VERSION_HEADER}"
    VERBATIM)
add_dependencies(udwm udwm_version)
target_include_directories(udwm PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/version)
set_source_files_properties(udwm.rc PROPERTIES OBJECT_DEPENDS "${UDWM_VERSION_HEADER}")

target_link_libraries(udwm PRIVATE udwm_core)

# Only the WDK's msvcrt.lib as CRT: drop the toolset's vcruntime/ucrt/msvcrt defaults.
# _DllMainStartup is the original's entry point: it creates the process heap before the CRT starts.
target_link_options(udwm PRIVATE /NODEFAULTLIB /ENTRY:_DllMainStartup)
target_link_libraries(udwm PRIVATE
    "${UDWM_WDK_LIB_DIR}/msvcrt.lib"
    dwmcore dwmredir user32private
    user32 gdi32 kernel32 ntdll uxtheme windowscodecs
    oleacc oleaut32 ole32 comctl32 slc advapi32
)

# Like the original, the Flip3D accessibility and iconic-icon DLLs load on first use (delayimp.lib provides
# __delayLoadHelper2; it only needs kernel32).
target_link_options(udwm PRIVATE /DELAYLOAD:ole32.dll /DELAYLOAD:oleaut32.dll /DELAYLOAD:oleacc.dll
                    /DELAYLOAD:comctl32.dll)
target_link_libraries(udwm PRIVATE delayimp)
