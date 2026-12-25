cmake_minimum_required(VERSION 3.20)

# Superbuild for the Windows 7 DWM stack: configures and builds every sub-project in one go.
#
# Each sub-project (dwm, dwmapi, dwmcore, dwmredir, rdsdwmdr, udwm) remains a standalone CMake project and is built
# here as an ExternalProject in its own binary directory (build/<project>/ by default). This keeps their target
# namespaces apart (several define identically named import-library targets) and leaves their own build/
# directories alone, so `cmake --preset vs2022-x64` inside any sub-folder still works exactly as before.
#
# The modules link to each other only through import libraries generated from their own src/import/*.def files, so
# there are no build-order dependencies between them (`cmake --build ... --parallel` builds them concurrently).

project(dwm7 LANGUAGES NONE)

include(ExternalProject)

# Every module of OpenDWM, always: they are one product.
set(DWM7_MODULES dwm dwmapi dwmcore dwmredir rdsdwmdr udwm)
# Older build folders may still hold a module subset (DWM7_PROJECTS) in their cache: drop it, nothing reads it.
unset(DWM7_PROJECTS CACHE)
option(DWM7_BUILD_TESTS "Build each sub-project's host tests (sets <PROJECT>_BUILD_TESTS)" ON)
set(DWM7_WDK_LIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shared" CACHE PATH
    "Directory holding msvcrt.lib from WDK 7.1.0, amd64; forwarded to every sub-project")
set(DWM7_SHARED_DLL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/shared/dll" CACHE PATH
    "Folder holding <module>/<binary> of the original DWM binaries; forwarded to the sub-projects that use it")
set(DWM7_EXTRA_CMAKE_ARGS "" CACHE STRING
    "Extra -D arguments forwarded to every sub-project (a list); empty for the normal builds")

# The binary each project produces, relative to its own binary directory (minus the configuration folder).
set(dwm_OUTPUT      dwm.exe)
set(dwmapi_OUTPUT   dwmapi.dll)
set(dwmcore_OUTPUT  dwmcore.dll)
set(dwmredir_OUTPUT dwmredir.dll)
set(rdsdwmdr_OUTPUT rdsdwmdr.dll)
set(udwm_OUTPUT     uDWM.dll)

# The original each project is re-implemented from, relative to DWM7_SHARED_DLL_DIR (the version_block test).
set(dwm_ORIGINAL      dwm/dwm.exe)
set(dwmapi_ORIGINAL   dwmapi/dwmapi.dll)
set(dwmcore_ORIGINAL  dwmcore/dwmcore.dll)
set(dwmredir_ORIGINAL dwmredir/dwmredir.dll)
set(rdsdwmdr_ORIGINAL win10_10240/rdsdwmdr/rdsdwmdr.dll)
set(udwm_ORIGINAL     udwm/uDWM.dll)

# Final binaries of the whole stack are copied to bin/<Config>/ for convenience (e.g. to copy them to a VM at once).
get_property(dwm7_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(dwm7_multi_config)
    set(dwm7_cfg_dir "$<CONFIG>")
    set(dwm7_stage_dir "${CMAKE_CURRENT_BINARY_DIR}/bin/$<CONFIG>")
else()
    set(dwm7_cfg_dir "")
    set(dwm7_stage_dir "${CMAKE_CURRENT_BINARY_DIR}/bin")
endif()

enable_testing()

# The Windows 7 theme, staged as bin/<Config>/theme/aero.msstyles: the File theme backend's default
# (<directory of dwm.exe>\theme\aero.msstyles). tools/win10/port_msstyles.py adds the AMAP resource that Windows 10's
# uxtheme loader requires; every other resource is unchanged (docs/win10-plan.md, Phase 1).
find_package(Python3 COMPONENTS Interpreter REQUIRED)
add_custom_target(theme ALL
    COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/win10/port_msstyles.py"
            "${CMAKE_CURRENT_SOURCE_DIR}/theme/aero.msstyles" "${dwm7_stage_dir}/theme/aero.msstyles"
    COMMENT "Staging the ported theme into bin/")

# dwmswitch, staged next to dwm.exe: it switches to the stack in its own folder (README.md, "Switching the DWM by hand").
add_custom_target(dwmswitch ALL
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${dwm7_stage_dir}"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/win10/dwmswitch.cmd"
            "${CMAKE_CURRENT_SOURCE_DIR}/tools/win10/dwmswitch.ps1" "${dwm7_stage_dir}/"
    COMMENT "Staging dwmswitch into bin/")

# OpenDWM's version (shared/version.ini, tools/version.py): every build raises the build number once, before any module
# builds, so the six binaries carry one version. Without the file, the shared values of their version block are empty.
set(dwm7_version_file "${CMAKE_CURRENT_SOURCE_DIR}/shared/version.ini")
add_custom_target(opendwm_version ALL
    COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/version.py" bump "${dwm7_version_file}"
    COMMENT "Raising OpenDWM's build number (shared/version.ini)"
    VERBATIM)

foreach(proj IN LISTS DWM7_MODULES)
    string(TOUPPER "${proj}" PROJ)
    set(bin "${CMAKE_CURRENT_BINARY_DIR}/${proj}")

    set(args
        "-D${PROJ}_WDK_LIB_DIR=${DWM7_WDK_LIB_DIR}"
        "-D${PROJ}_BUILD_TESTS=${DWM7_BUILD_TESTS}")
    if(NOT proj STREQUAL "udwm")   # udwm has no resource extraction step and no shared-dll setting
        list(APPEND args "-D${PROJ}_SHARED_DLL_DIR=${DWM7_SHARED_DLL_DIR}")
    endif()
    if(NOT dwm7_multi_config AND CMAKE_BUILD_TYPE)
        list(APPEND args "-DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}")
    endif()
    # Extra -D arguments for every sub-project, e.g. debug information for a VM debugging session
    # (tools/win10/vm_takeover.ps1 -Debug: /Zi and /DEBUG in a separate build directory). Empty by default.
    list(APPEND args ${DWM7_EXTRA_CMAKE_ARGS})

    # The generator, platform (-A x64) and toolset of this build are passed down automatically.
    ExternalProject_Add(${proj}
        SOURCE_DIR       "${CMAKE_CURRENT_SOURCE_DIR}/${proj}"
        BINARY_DIR       "${bin}"
        PREFIX           "${CMAKE_CURRENT_BINARY_DIR}/_ep/${proj}"
        CMAKE_ARGS       ${args}
        INSTALL_COMMAND  ""
        DEPENDS          opendwm_version
        BUILD_ALWAYS     ON          # the inner build is incremental; this just lets it see source changes
        USES_TERMINAL_CONFIGURE ON
        USES_TERMINAL_BUILD     ON)

    ExternalProject_Add_Step(${proj} stage
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${dwm7_stage_dir}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${bin}/src/${dwm7_cfg_dir}/${${proj}_OUTPUT}" "${dwm7_stage_dir}/"
        COMMENT "Staging ${${proj}_OUTPUT} into bin/"
        DEPENDEES build
        ALWAYS ON)

    # `ctest` at the top level runs each sub-project's own test suite.
    if(DWM7_BUILD_TESTS)
        if(dwm7_multi_config)
            add_test(NAME ${proj}
                COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${bin}" -C $<CONFIG> --output-on-failure)
        else()
            add_test(NAME ${proj} COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${bin}" --output-on-failure)
        endif()
    endif()
endforeach()

# PORT10: the stack, staged in bin/<Config>/, starts on this machine: dwm.exe --probe loads dwmcore and dwmredir
# (static imports) and uDWM (by name) from its own folder, binds the platform layer and opens the theme, then exits 0
# (docs/win10-plan.md, Phase 2). The same probe runs on the VMs (tools/win10/vm_probe.ps1).
if(DWM7_BUILD_TESTS)
    add_test(NAME stack_probe COMMAND "${dwm7_stage_dir}/dwm.exe" --probe "${CMAKE_CURRENT_BINARY_DIR}/dwmprobe.txt")
endif()

# The six staged binaries carry shared/version.ini's version, and each its original's FileDescription, InternalName and
# OriginalFilename.
if(DWM7_BUILD_TESTS)
    set(dwm7_version_pairs)
    foreach(proj IN LISTS DWM7_MODULES)
        list(APPEND dwm7_version_pairs
             "${dwm7_stage_dir}/${${proj}_OUTPUT}" "${DWM7_SHARED_DLL_DIR}/${${proj}_ORIGINAL}")
    endforeach()
    add_test(NAME version_block COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/version.py" check
             "${dwm7_version_file}" ${dwm7_version_pairs})
endif()

# Every module carries a copy of the build-number helper (AGENTS.md, "Windows 10 port" rule 2); the copies must not drift.
if(DWM7_BUILD_TESTS)
    foreach(proj IN LISTS DWM7_MODULES)
        if(NOT proj STREQUAL "dwm")
            foreach(file Platform.h Platform.cpp)
                add_test(NAME ${proj}_${file} COMMAND "${CMAKE_COMMAND}" -E compare_files
                         "${CMAKE_CURRENT_SOURCE_DIR}/dwm/src/platform/${file}"
                         "${CMAKE_CURRENT_SOURCE_DIR}/${proj}/src/platform/${file}")
            endforeach()
        endif()
    endforeach()
endif()

# PROTOCOL: dwm and dwmapi each carry a copy of the OpenDWM protocol header (docs/protocol.md); the copies must not drift.
if(DWM7_BUILD_TESTS)
    add_test(NAME protocol_header COMMAND "${CMAKE_COMMAND}" -E compare_files
             "${CMAKE_CURRENT_SOURCE_DIR}/dwm/src/protocol/OpenDwmProtocol.h"
             "${CMAKE_CURRENT_SOURCE_DIR}/dwmapi/src/protocol/OpenDwmProtocol.h")
endif()

# dwmcore and rdsdwmdr each carry a copy of their contract (rdsdwmdr/docs/rdsdwmdr.md section 2); the copies must not
# drift.
if(DWM7_BUILD_TESTS)
    add_test(NAME remoting_header COMMAND "${CMAKE_COMMAND}" -E compare_files
             "${CMAKE_CURRENT_SOURCE_DIR}/dwmcore/src/RemotingIndirect.h"
             "${CMAKE_CURRENT_SOURCE_DIR}/rdsdwmdr/src/RemotingIndirect.h")
endif()

# dwmcore and dwm.exe each carry a copy of the remote display drivers by build (docs/rdp-plan.md D5): both must see the
# same display as the session's remote one.
if(DWM7_BUILD_TESTS)
    foreach(file RemoteDisplay.h RemoteDisplay.cpp)
        add_test(NAME remote_display_${file} COMMAND "${CMAKE_COMMAND}" -E compare_files
                 "${CMAKE_CURRENT_SOURCE_DIR}/dwmcore/src/platform/${file}"
                 "${CMAKE_CURRENT_SOURCE_DIR}/dwm/src/platform/${file}")
    endforeach()
endif()
