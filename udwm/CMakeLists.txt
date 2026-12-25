cmake_minimum_required(VERSION 3.20)

project(udwm LANGUAGES CXX)

if(NOT MSVC)
    message(FATAL_ERROR "udwm must be built with MSVC")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "udwm is an x64 DLL; configure with an x64 toolchain (-A x64)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Link against the system msvcrt.dll like the original, using msvcrt.lib from WDK 7.1.0
# (lib\Crt\amd64). Headers come from the current toolset; /MD in every configuration keeps
# _DLL semantics (CRT functions imported) without pulling in msvcrtd/ucrtbased.
set(UDWM_WDK_LIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../shared" CACHE PATH
    "Directory holding msvcrt.lib from WDK 7.1.0, amd64")
if(NOT EXISTS "${UDWM_WDK_LIB_DIR}/msvcrt.lib")
    message(FATAL_ERROR "msvcrt.lib not found in UDWM_WDK_LIB_DIR (${UDWM_WDK_LIB_DIR})")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
# /RTC needs the VS runtime-check library; the system CRT has no equivalent.
string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
# No C++ exceptions (the original only uses SEH): /EHsc would pull in vcruntime's __CxxFrameHandler4.
string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
# /GL and /LTCG, as the original was built: this module runs at every frame.
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

# Import libraries for system DLLs that ship without one in the SDK.
# Each src/import/<name>.def lists the functions udwm.dll imports from <name>.dll.
function(udwm_import_lib name)
    set(def "${CMAKE_CURRENT_SOURCE_DIR}/src/import/${name}.def")
    set(lib "${CMAKE_CURRENT_BINARY_DIR}/import/${name}.lib")
    add_custom_command(
        OUTPUT "${lib}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/import"
        COMMAND "${CMAKE_AR}" /nologo /machine:x64 "/def:${def}" "/out:${lib}"
        DEPENDS "${def}"
        COMMENT "Generating ${name}.lib"
        VERBATIM)
    add_custom_target(${name}_importlib DEPENDS "${lib}")
    add_library(${name} INTERFACE)
    add_dependencies(${name} ${name}_importlib)
    target_link_libraries(${name} INTERFACE "${lib}")
endfunction()

udwm_import_lib(dwmcore)
udwm_import_lib(dwmredir)
udwm_import_lib(user32private)

# tools/version.py makes the version block's header (src/CMakeLists.txt).
find_package(Python3 COMPONENTS Interpreter REQUIRED)

add_subdirectory(src)

option(UDWM_BUILD_TESTS "Build the host test executable (tests/)" ON)
if(UDWM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
