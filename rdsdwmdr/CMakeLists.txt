cmake_minimum_required(VERSION 3.20)

# OpenDWM's rdsdwmdr.dll: dwmcore's remote (Remote Desktop) output (docs/rdsdwmdr.md, ../docs/rdp-plan.md).
project(rdsdwmdr LANGUAGES CXX)

if(NOT MSVC)
    message(FATAL_ERROR "rdsdwmdr must be built with MSVC")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "rdsdwmdr is an x64 DLL; configure with an x64 toolchain (-A x64)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Link against the system msvcrt.dll, using msvcrt.lib from WDK 7.1.0 (lib\Crt\amd64). Headers come from the current
# toolset; /MD in every configuration keeps _DLL semantics (CRT functions imported) without msvcrtd/ucrtbased.
set(RDSDWMDR_WDK_LIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../shared" CACHE PATH
    "Directory holding msvcrt.lib from WDK 7.1.0, amd64")
if(NOT EXISTS "${RDSDWMDR_WDK_LIB_DIR}/msvcrt.lib")
    message(FATAL_ERROR "msvcrt.lib not found in RDSDWMDR_WDK_LIB_DIR (${RDSDWMDR_WDK_LIB_DIR})")
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY MultiThreadedDLL)
# /RTC needs the VS runtime-check library; the system CRT has no equivalent.
string(REPLACE "/RTC1" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
# No C++ exceptions: /EHsc would pull in vcruntime's __CxxFrameHandler4.
string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")

# The original binary (differential tests, the import audit). Read-only. It is 10240's: Windows 7 has no rdsdwmdr.
set(RDSDWMDR_SHARED_DLL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../shared/dll" CACHE PATH
    "Folder holding <module>/<binary> of the original binaries")
set(RDSDWMDR_ORIGINAL_DLL "${RDSDWMDR_SHARED_DLL_DIR}/win10_10240/rdsdwmdr/rdsdwmdr.dll")

find_package(Python3 COMPONENTS Interpreter REQUIRED)

add_subdirectory(src)

option(RDSDWMDR_BUILD_TESTS "Build the host test executable (tests/)" ON)
if(RDSDWMDR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
