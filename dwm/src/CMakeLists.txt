# dwm_core: every re-implemented class and helper. Built once and linked into both dwm.exe and the host test
# executable (tests/). The entry point, WinMain and the resources must not reach the tests, so they are in dwm_link.
add_library(dwm_core OBJECT
    # Layer 1: build skeleton
    DelayLoad.cpp

    # Layer 2: runtime foundation
    CCountedObject.cpp
    CDynamicArray.cpp
    CDynamicCountedObjectArray.cpp
    CEventHandle.cpp
    CEventLogHandle.cpp
    CLock.cpp
    CMILRefCountBase.cpp
    CMutexHandle.cpp
    CProcessHandle.cpp
    CReleaseCountedObjectCB.cpp
    CSynchronizableHandle.cpp
    CThreadHandle.cpp
    DynArrayImpl.cpp
    Etw.cpp
    Globals.cpp
    Instrumentation.cpp
    WPF.cpp

    # Layer 3: the port
    CDwmAppHost.cpp
    CPortBase.cpp
    CPortClient.cpp
    CPortMessage.cpp
    CSessionPort.cpp

    # Layer 4: lifecycle
    CRedirectionInfo.cpp
    CRedirectionState.cpp

    # Layer 6: explanation
    CDisabledCompositionNotification.cpp
    CDisabledCompositionUI.cpp
    CDisqualifiedNotification.cpp
    CShutdownCompositionUI.cpp
    CSysmemLimitChoicesUI.cpp
    CSysmemLimitNotification.cpp
    CSystrayNotification.cpp
    CTaskDialog.cpp

    # Layer 7: ghosts
    CCrashFrostWindow.cpp
    CGhostMgr.cpp
    CGhostProcess.cpp
    CGhostThread.cpp
    CGhostWindow.cpp
    CSiblingFrostWindow.cpp
    GhostGlobals.cpp

    # Layer 8: telemetry
    CWmiEdidInfo.cpp
    CWmiInstance.cpp
    # PORT10: the platform layer (docs/win10-plan.md): the OS build and runtime bindings, the import shim, the
    # message translator and its tables, --probe, hosted mode, takeover, the theme source
    platform/Platform.cpp
    platform/Imports.cpp
    platform/Translate.cpp
    platform/Probe.cpp
    platform/Hosted.cpp
    platform/Takeover.cpp
    platform/ThemeSource.cpp
    platform/UserKeys.cpp
    platform/StartupGate.cpp
    platform/CompositionRetry.cpp
    platform/RemoteDisplay.cpp
    platform/DisplayBroker.cpp
    platform/WerHang.cpp
)

target_include_directories(dwm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(dwm_core PUBLIC
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0601 WINVER=0x0601 NTDDI_VERSION=0x06010000
    # Keep printf-family calls as plain imports instead of UCRT inline wrappers.
    _NO_CRT_STDIO_INLINE
)

# /Zc:threadSafeInit-: thread-safe statics need _Init_thread_* helpers that msvcrt.dll lacks.
# /Zc:sizedDealloc-: msvcrt.dll has no sized operator delete (C++14).
target_compile_options(dwm_core PUBLIC
    $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /Zc:wchar_t /GR- /Zc:threadSafeInit- /Zc:sizedDealloc->)

# What makes an EXE of dwm_core with the original's shape. dwm links it.
add_library(dwm_link INTERFACE)
target_sources(dwm_link INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/WinMain.cpp ${CMAKE_CURRENT_SOURCE_DIR}/dwm.rc)

# Only the WDK's msvcrt.lib as CRT: drop the toolset's vcruntime/ucrt/msvcrt defaults.
# _WinMainStartup is the original's entry point: it creates the process heap before the CRT starts.
# The rest reproduces the original's PE header. The manifest is a copied resource.
target_link_options(dwm_link INTERFACE
    /NODEFAULTLIB /ENTRY:_WinMainStartup /SUBSYSTEM:WINDOWS,6.01 /MANIFEST:NO /BASE:0x100000000
    /OSVERSION:6.1 /VERSION:6.1 /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA:NO /LARGEADDRESSAWARE /TSAWARE
    /STACK:0x80000,0x2000 /HEAP:0x100000,0x1000 /RELEASE /INCREMENTAL:NO
    /MAP   # tools/vmprobe/dwmui.sh finds entry points in it
)
# The same delay loads as the original. There is no delayimp.lib: DelayLoad.cpp is the original's __delayLoadHelper2.
# LNK4199: a layer's stubs do not use every delay-loaded DLL yet.
target_link_options(dwm_link INTERFACE
    /DELAYLOAD:ADVAPI32.dll /DELAYLOAD:SHELL32.dll /DELAYLOAD:ole32.dll /DELAYLOAD:OLEAUT32.dll
    /DELAYLOAD:COMCTL32.dll /DELAYLOAD:SHLWAPI.dll /DELAYLOAD:dwmapi.dll /DELAYLOAD:WINSTA.dll /IGNORE:4199
)
# The .def libraries come first: for a name that is in both, the original's form of the import wins.
target_link_libraries(dwm_link INTERFACE
    "${DWM_WDK_LIB_DIR}/msvcrt.lib"
    dwmcore_import dwmredir_import dwmapi_import user32private ntdll_import kernel32private advapi32private
    comctl32ordinal shlwapiordinal oleaut32ordinal winsta_import
    kernel32 user32 gdi32 advapi32 shell32 ole32 uxtheme imm32
)

# OpenDWM's version block (dwm.rc): ../../tools/version.py writes OpenDwmVersion.h from ../../shared/version.ini at
# every build (empty values without the file), and rewrites it only when the version changes.
get_filename_component(DWM_VERSION_TOOL "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/version.py" ABSOLUTE)
get_filename_component(DWM_VERSION_INI "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/version.ini" ABSOLUTE)
set(DWM_VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/version/OpenDwmVersion.h")
add_custom_target(dwm_version
    COMMAND "${Python3_EXECUTABLE}" -I "${DWM_VERSION_TOOL}" header "${DWM_VERSION_INI}" "${DWM_VERSION_HEADER}"
    BYPRODUCTS "${DWM_VERSION_HEADER}"
    VERBATIM)

# rc.exe finds the blobs of src/res (tools/extract_rsrc.py) relative to dwm.rc. Rebuild the .rc when they change.
file(GLOB DWM_RES_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/*")
set_source_files_properties(dwm.rc PROPERTIES OBJECT_DEPENDS "${DWM_RES_FILES};${CMAKE_CURRENT_SOURCE_DIR}/dwm.manifest;${DWM_VERSION_HEADER}")
target_include_directories(dwm_link INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/res ${CMAKE_CURRENT_BINARY_DIR}/version)

add_executable(dwm WIN32)
target_link_libraries(dwm PRIVATE dwm_core dwm_link)
add_dependencies(dwm dwm_version)
