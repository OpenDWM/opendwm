cmake_minimum_required(VERSION 3.20)

project(dwmredir LANGUAGES CXX RC)

if(NOT MSVC)
    message(FATAL_ERROR "dwmredir must be built with MSVC")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "dwmredir is an x64 DLL; configure with an x64 toolchain (-A x64)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Link against the system msvcrt.dll like the original, using msvcrt.lib from WDK 7.1.0 (lib\Crt\amd64), which also
# holds the DLL startup code (_DllMainCRTStartup). Headers come from the current toolset; /MD in every configuration
# keeps _DLL semantics (CRT functions imported) without pulling in msvcrtd/ucrtbased.
set(DWMREDIR_WDK_LIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../shared" CACHE PATH
    "Directory holding msvcrt.lib from WDK 7.1.0, amd64")
if(NOT EXISTS "${DWMREDIR_WDK_LIB_DIR}/msvcrt.lib")
    message(FATAL_ERROR "msvcrt.lib not found in DWMREDIR_WDK_LIB_DIR (${DWMREDIR_WDK_LIB_DIR})")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
# /RTC needs the VS runtime-check library; the system CRT has no equivalent.
string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
# No C++ exceptions (the original only uses SEH): /EHsc would pull in vcruntime's __CxxFrameHandler4.
string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
# /GL and /LTCG, as the original was built: this module runs at every frame.
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

# The original binary (resources, differential tests). Read-only.
set(DWMREDIR_SHARED_DLL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../shared/dll" CACHE PATH
    "Folder holding <module>/<binary> of the original DWM binaries")
set(DWMREDIR_ORIGINAL_DLL "${DWMREDIR_SHARED_DLL_DIR}/dwmredir/dwmredir.dll")

# Version, MUI and ETW manifest resources, copied from the original (tools/extract_rsrc.py).
find_package(Python3 COMPONENTS Interpreter REQUIRED)
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/res/resources.rc")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/extract_rsrc.py" extract
                "${CMAKE_CURRENT_SOURCE_DIR}/src/res"
        RESULT_VARIABLE extract_result)
    if(NOT extract_result EQUAL 0)
        message(FATAL_ERROR "tools/extract_rsrc.py failed; the original dwmredir.dll is needed in ${DWMREDIR_SHARED_DLL_DIR}")
    endif()
endif()

# Import libraries the SDK lacks, or has with names where the original imports by ordinal.
# Each src/import/<name>.def lists what dwmredir.dll imports from that DLL.
function(dwmredir_import_lib name def_name)
    set(def "${CMAKE_CURRENT_SOURCE_DIR}/src/import/${def_name}.def")
    set(lib "${CMAKE_CURRENT_BINARY_DIR}/import/${def_name}.lib")
    add_custom_command(
        OUTPUT "${lib}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/import"
        COMMAND "${CMAKE_AR}" /nologo /machine:x64 "/def:${def}" "/out:${lib}"
        DEPENDS "${def}"
        COMMENT "Generating ${def_name}.lib"
        VERBATIM)
    add_custom_target(${name}_importlib DEPENDS "${lib}")
    add_library(${name} INTERFACE)
    add_dependencies(${name} ${name}_importlib)
    target_link_libraries(${name} INTERFACE "${lib}")
endfunction()

dwmredir_import_lib(dwmcore_import dwmcore)
dwmredir_import_lib(user32private user32private)
dwmredir_import_lib(gdi32private gdi32private)
dwmredir_import_lib(ntdll_import ntdll_import)
dwmredir_import_lib(kernel32private kernel32private)
dwmredir_import_lib(localregistry localregistry)

add_subdirectory(src)

option(DWMREDIR_BUILD_TESTS "Build the host test executable (tests/)" ON)
if(DWMREDIR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
