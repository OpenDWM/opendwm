# rdsdwmdr_core: every re-implemented function and class, linked into both rdsdwmdr.dll and the host test executable
# (tests/). The entry point and the export table must not reach the tests, so they are in rdsdwmdr_link.
add_library(rdsdwmdr_core OBJECT
    Globals.cpp
    RdsDWMDirectDriverIO.cpp
    RdsDWMDirectUpdateProcessor.cpp
    DWMIndirect.cpp
    Exports.cpp
    # The platform layer: the OS build, runtime bindings and each build's remote display facts
    platform/Platform.cpp
    platform/Remote.cpp
)

target_include_directories(rdsdwmdr_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

target_compile_definitions(rdsdwmdr_core PUBLIC
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0601 WINVER=0x0601 NTDDI_VERSION=0x06010000
    _NO_CRT_STDIO_INLINE
)

# /Zc:threadSafeInit-: thread-safe statics need _Init_thread_* helpers that msvcrt.dll lacks.
# /Zc:sizedDealloc-: msvcrt.dll has no sized operator delete (C++14).
target_compile_options(rdsdwmdr_core PUBLIC
    $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /Zc:wchar_t /GR- /Zc:threadSafeInit- /Zc:sizedDealloc->)

# What makes a DLL of rdsdwmdr_core. rdsdwmdr links it.
add_library(rdsdwmdr_link INTERFACE)
target_sources(rdsdwmdr_link INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/dllmain.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/rdsdwmdr.def
    ${CMAKE_CURRENT_SOURCE_DIR}/rdsdwmdr.rc)

# OpenDWM's version block (rdsdwmdr.rc): ../../tools/version.py writes OpenDwmVersion.h from ../../shared/version.ini
# at every build (empty values without the file), and rewrites it only when the version changes.
get_filename_component(RDSDWMDR_VERSION_TOOL "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/version.py" ABSOLUTE)
get_filename_component(RDSDWMDR_VERSION_INI "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/version.ini" ABSOLUTE)
set(RDSDWMDR_VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/version/OpenDwmVersion.h")
add_custom_target(rdsdwmdr_version
    COMMAND "${Python3_EXECUTABLE}" -I "${RDSDWMDR_VERSION_TOOL}" header "${RDSDWMDR_VERSION_INI}"
            "${RDSDWMDR_VERSION_HEADER}"
    BYPRODUCTS "${RDSDWMDR_VERSION_HEADER}"
    VERBATIM)
set_source_files_properties(rdsdwmdr.rc PROPERTIES OBJECT_DEPENDS "${RDSDWMDR_VERSION_HEADER}")
target_include_directories(rdsdwmdr_link INTERFACE ${CMAKE_CURRENT_BINARY_DIR}/version)

# Only the WDK's msvcrt.lib as CRT: drop the toolset's vcruntime/ucrt/msvcrt defaults. The entry point is the CRT's
# (msvcrt.lib's _DllMainCRTStartup), as in the original.
target_link_options(rdsdwmdr_link INTERFACE
    /NODEFAULTLIB /ENTRY:_DllMainCRTStartup /SUBSYSTEM:WINDOWS,6.01 /MANIFEST:NO
    /OSVERSION:6.1 /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA:NO /RELEASE /INCREMENTAL:NO /OPT:REF)
target_link_libraries(rdsdwmdr_link INTERFACE
    "${RDSDWMDR_WDK_LIB_DIR}/msvcrt.lib"
    kernel32 user32 gdi32 advapi32 dxgi ntdll
)

add_library(rdsdwmdr SHARED)
target_link_libraries(rdsdwmdr PRIVATE rdsdwmdr_core rdsdwmdr_link)
add_dependencies(rdsdwmdr rdsdwmdr_version)
