# Host tests: the dwm_core objects linked with the toolset's normal CRT, plus the loader of the original dwm.exe
# (OrigDwm) for the comparisons of what users see. Run: build\tests\Release\dwm_tests.exe (or ctest --test-dir build -C Release)
add_executable(dwm_tests
    main.cpp
    OrigDwm.cpp
    Fakes.cpp
    CountedArrayTests.cpp
    FakeDwm.cpp
    PortTests.cpp
    CompositionPolicyTests.cpp
    DialogTests.cpp
    PlatformTests.cpp
    Translate10Tests.cpp
    Translate19041Tests.cpp
)

target_link_libraries(dwm_tests PRIVATE
    dwm_core
    shlwapiordinal oleaut32ordinal comctl32ordinal
    ntdll_import kernel32private advapi32private
    kernel32 ntdll user32 advapi32 gdi32 uxtheme imm32 shell32 ole32 dwmapi
    # dwm_core's _NO_CRT_STDIO_INLINE turns printf into a plain import, which the UCRT provides here.
    legacy_stdio_definitions
)
target_link_options(dwm_tests PRIVATE /DELAYLOAD:SHLWAPI.dll /DELAYLOAD:OLEAUT32.dll
                    /DELAYLOAD:COMCTL32.dll /DELAYLOAD:dwmapi.dll /IGNORE:4199
                    # A detour needs each function at its own address: CTaskDialog::Cleanup has the same code as Deactivate.
                    /OPT:NOICF)

target_compile_definitions(dwm_tests PRIVATE DWM_ORIGINAL_EXE_PATH="${DWM_ORIGINAL_EXE}")
add_dependencies(dwm_tests dwm)

# The repository's Windows 7 theme, ported for Windows 10's loader (tools/win10/port_msstyles.py adds the AMAP and
# BCMAP entry it requires), for the File theme backend tests (PlatformTests.cpp).
get_filename_component(DWM_THEME_SOURCE "${CMAKE_SOURCE_DIR}/../theme/aero.msstyles" ABSOLUTE)
get_filename_component(DWM_PORT_MSSTYLES "${CMAKE_SOURCE_DIR}/../tools/win10/port_msstyles.py" ABSOLUTE)
set(DWM_TEST_THEME_FILE "${CMAKE_BINARY_DIR}/theme/aero.msstyles")
add_custom_command(
    OUTPUT "${DWM_TEST_THEME_FILE}"
    COMMAND "${Python3_EXECUTABLE}" -I "${DWM_PORT_MSSTYLES}" "${DWM_THEME_SOURCE}" "${DWM_TEST_THEME_FILE}"
    DEPENDS "${DWM_THEME_SOURCE}" "${DWM_PORT_MSSTYLES}"
    COMMENT "Porting theme/aero.msstyles for the File theme backend tests")
add_custom_target(dwm_test_theme DEPENDS "${DWM_TEST_THEME_FILE}")
add_dependencies(dwm_tests dwm_test_theme)
file(TO_NATIVE_PATH "${DWM_TEST_THEME_FILE}" DWM_TEST_THEME_FILE)
string(REPLACE "\\" "\\\\" DWM_TEST_THEME_FILE "${DWM_TEST_THEME_FILE}")
target_compile_definitions(dwm_tests PRIVATE DWM_TEST_THEME_FILE=L"${DWM_TEST_THEME_FILE}")

add_test(NAME dwm_tests COMMAND dwm_tests)
# PORT10: every static import and runtime binding resolves with its meaning on each build it is for (docs/imports.md).
get_filename_component(DWM_AUDIT "${CMAKE_SOURCE_DIR}/../tools/win10/audit_imports.py" ABSOLUTE)
add_test(NAME dwm_audit COMMAND "${Python3_EXECUTABLE}" -I "${DWM_AUDIT}" "$<TARGET_FILE:dwm>"
                                --defs "${CMAKE_SOURCE_DIR}/src/import"
                                --bindings "${CMAKE_SOURCE_DIR}/src/platform/Bindings.inl"
                                --original "${DWM_ORIGINAL_EXE}")
add_test(NAME dwm_resources COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/extract_rsrc.py" check
                                    "$<TARGET_FILE:dwm>")

# PORT10: the message translator against tapes recorded from the genuine 10240 DWM (docs/win10-plan.md, Phase 3;
# tools/win10/tape10/) and 19041-19045's (docs/win10-19041-plan.md P2). dwm_translate10 <tape> [<out>] writes the
# Win7-form stream, with the table of the build the tape was recorded on; the test runs it on every tape in
# ../shared/tapes10 and ../shared/tapes19041 (generated, not committed), writes <name>.w7.tape beside it (which
# tools/win10/tape10/grammar10.py reads), and fails on a kernel message the table lacks or a wrong Win7 size.
add_executable(dwm_translate10 Translate10.cpp ../src/platform/Translate.cpp)
target_include_directories(dwm_translate10 PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(dwm_translate10 PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
get_filename_component(DWM_GRAMMAR10 "${CMAKE_SOURCE_DIR}/../tools/win10/tape10/grammar10.py" ABSOLUTE)
# A 19041 tape's tests are named with 19041_ before the tape's name, so that the folders may share tape names.
foreach(tapes tapes10 tapes19041)
    get_filename_component(tapedir "${CMAKE_SOURCE_DIR}/../shared/${tapes}" ABSOLUTE)
    set(prefix "")
    if(tapes STREQUAL "tapes19041")
        set(prefix "19041_")
    endif()
    file(GLOB DWM_TAPES "${tapedir}/*.tape")
    foreach(tape ${DWM_TAPES})
        get_filename_component(tapefile "${tape}" NAME)
        if(NOT tapefile MATCHES "\\.w7\\.tape$")
            string(REGEX REPLACE "\\.tape$" "" tapename "${tapefile}")
            add_test(NAME dwm_translate10_${prefix}${tapename}
                     COMMAND dwm_translate10 "${tape}" "${tapedir}/${tapename}.w7.tape" --quiet)
            add_test(NAME dwm_grammar10_${prefix}${tapename}
                     COMMAND "${Python3_EXECUTABLE}" -I "${DWM_GRAMMAR10}" "${tapedir}/${tapename}.w7.tape")
            set_tests_properties(dwm_grammar10_${prefix}${tapename} PROPERTIES DEPENDS dwm_translate10_${prefix}${tapename})
        endif()
    endforeach()
endforeach()
