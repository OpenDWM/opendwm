# dwmapi_core: every re-implemented function and class. Built once and linked into both dwmapi.dll and the host test
# executable (tests/). The entry point, the export table and the resources must not reach the tests, so they are in
# dwmapi_link.
add_library(dwmapi_core OBJECT
    # Layer 1: build skeleton (the later layers' exports stubbed)
    DelayLoad.cpp
    Retired.cpp
    # Layer 2: runtime foundation
    WPF.cpp
    Instrumentation.cpp
    Etw.cpp
    Registry.cpp
    Sqm.cpp
    CSynchronizableHandle.cpp
    CEventHandle.cpp
    # Layer 3: the connection
    CPortClient.cpp
    CApiPortClient.cpp
    LocalApi.cpp
    Colorization.cpp
    Composition.cpp
    Thumbnails.cpp
    WindowApi.cpp
    DxRedirection.cpp
    Uxsms.cpp
    # Layer 4: the local and win32k surface
    Assessor.cpp
    # Layer 6: window state and bulk data
    CDwmHwndData.cpp
    # PORT10: the platform layer (docs/win10-plan.md): the OS build and runtime bindings, the import shim, the stubs
    # of the exports Windows 7 lacks
    platform/Platform.cpp
    platform/Attributes.cpp
    platform/Colorization10240.cpp
    platform/DxSurface19041.cpp
    platform/Imports.cpp
    platform/Stubs.cpp
)

# PORT10: the export table is Windows 7's, 10240's and 19041's merged (tools/gen_portable_exports.py, from dwmapi.def
# and 10240's and 19041's dwmapi.dll).
set(DWMAPI_DEF ${CMAKE_CURRENT_SOURCE_DIR}/platform/dwmapi_portable.def)

target_include_directories(dwmapi_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(dwmapi_core PUBLIC
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0601 WINVER=0x0601 NTDDI_VERSION=0x06010000
    # Keep printf-family calls as plain imports instead of UCRT inline wrappers.
    _NO_CRT_STDIO_INLINE
)

# /Zc:threadSafeInit-: thread-safe statics need _Init_thread_* helpers that msvcrt.dll lacks.
# /Zc:sizedDealloc-: msvcrt.dll has no sized operator delete (C++14).
target_compile_options(dwmapi_core PUBLIC
    $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /Zc:wchar_t /GR- /Zc:threadSafeInit- /Zc:sizedDealloc->)

# What makes a DLL of dwmapi_core with the original's shape. dwmapi links it.
add_library(dwmapi_link INTERFACE)
target_sources(dwmapi_link INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/dllmain.cpp
    ${DWMAPI_DEF}
    ${CMAKE_CURRENT_SOURCE_DIR}/dwmapi.rc)

# Only the WDK's msvcrt.lib as CRT: drop the toolset's vcruntime/ucrt/msvcrt defaults.
# _DllMainStartup is the original's entry point: it creates the process heap before the CRT starts.
# The rest reproduces the original's PE header. The original has no manifest.
target_link_options(dwmapi_link INTERFACE
    /NODEFAULTLIB /ENTRY:_DllMainStartup /SUBSYSTEM:WINDOWS,6.01 /MANIFEST:NO /BASE:0x7FF70F60000
    /OSVERSION:6.1 /VERSION:6.1 /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA:NO
    /STACK:0x40000,0x1000 /HEAP:0x100000,0x1000 /RELEASE /INCREMENTAL:NO
    # The export table is a contract: two exports share an address only where src/dwmapi.def aliases them. Identical
    # COMDAT folding would merge the stubs (and any two exports with the same code) into one address.
    /OPT:REF /OPT:NOICF
)
# The same delay load as the original. There is no delayimp.lib: DelayLoad.cpp is the original's __delayLoadHelper2.
# LNK4199: any build where nothing calls ADVAPI32.
target_link_options(dwmapi_link INTERFACE /DELAYLOAD:ADVAPI32.dll /IGNORE:4199)
# The .def libraries come first: for a name that is in both, the original's form of the import wins.
target_link_libraries(dwmapi_link INTERFACE
    "${DWMAPI_WDK_LIB_DIR}/msvcrt.lib"
    user32private gdi32private ntdll_import kernel32private
    kernel32 user32 gdi32 advapi32
)

# OpenDWM's version block (dwmapi.rc): ../../tools/version.py writes OpenDwmVersion.h from ../../shared/version.ini at
# every build (empty values without the file), and rewrites it only when the version changes.
get_filename_component(DWMAPI_VERSION_TOOL "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/version.py" ABSOLUTE)
get_filename_component(DWMAPI_VERSION_INI "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/version.ini" ABSOLUTE)
set(DWMAPI_VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/version/OpenDwmVersion.h")
add_custom_target(dwmapi_version
    COMMAND "${Python3_EXECUTABLE}" -I "${DWMAPI_VERSION_TOOL}" header "${DWMAPI_VERSION_INI}"
            "${DWMAPI_VERSION_HEADER}"
    BYPRODUCTS "${DWMAPI_VERSION_HEADER}"
    VERBATIM)

# rc.exe finds the blobs of src/res (tools/extract_rsrc.py) relative to dwmapi.rc. Rebuild the .rc when they change.
file(GLOB DWMAPI_RES_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/*")
set_source_files_properties(dwmapi.rc PROPERTIES OBJECT_DEPENDS "${DWMAPI_RES_FILES};${DWMAPI_VERSION_HEADER}")
target_include_directories(dwmapi_link INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/res ${CMAKE_CURRENT_BINARY_DIR}/version)

add_library(dwmapi SHARED)
target_link_libraries(dwmapi PRIVATE dwmapi_core dwmapi_link)
add_dependencies(dwmapi dwmapi_version)
