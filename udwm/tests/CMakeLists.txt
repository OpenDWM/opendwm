# Host tests: the udwm_core objects linked with a fake dwmcore and the toolset's normal CRT.
# Run: build\tests\Release\udwm_tests.exe (or ctest --test-dir build -C Release)
add_executable(udwm_tests
    main.cpp
    FakeDwmcore.cpp
    FakeDwmredir.cpp
    FakeUser32.cpp
    MathTests.cpp
    ResourceTests.cpp
    VisualTreeTests.cpp
    WindowListTests.cpp
    TopLevelWindowTests.cpp
    ThumbnailTests.cpp
    FeatureTests.cpp
    TransitionTests.cpp
)

target_link_libraries(udwm_tests PRIVATE
    udwm_core
    user32 gdi32 kernel32 ntdll uxtheme windowscodecs ole32 oleacc comctl32 slc advapi32
    # udwm_core's _NO_CRT_STDIO_INLINE turns printf into a plain import, which the UCRT provides here.
    legacy_stdio_definitions
)

# The repository's Windows 7 theme, ported for Windows 10's loader (tools/win10/port_msstyles.py adds the AMAP
# resource it requires), for the File theme backend tests (TopLevelWindowTests ThemeSource_*).
find_package(Python3 COMPONENTS Interpreter REQUIRED)
get_filename_component(UDWM_THEME_SOURCE "${CMAKE_SOURCE_DIR}/../theme/aero.msstyles" ABSOLUTE)
get_filename_component(UDWM_PORT_MSSTYLES "${CMAKE_SOURCE_DIR}/../tools/win10/port_msstyles.py" ABSOLUTE)
set(UDWM_TEST_THEME_FILE "${CMAKE_BINARY_DIR}/theme/aero.msstyles")
add_custom_command(
    OUTPUT "${UDWM_TEST_THEME_FILE}"
    COMMAND "${Python3_EXECUTABLE}" -I "${UDWM_PORT_MSSTYLES}" "${UDWM_THEME_SOURCE}" "${UDWM_TEST_THEME_FILE}"
    DEPENDS "${UDWM_THEME_SOURCE}" "${UDWM_PORT_MSSTYLES}"
    COMMENT "Porting theme/aero.msstyles for the File theme backend tests")
add_custom_target(udwm_test_theme DEPENDS "${UDWM_TEST_THEME_FILE}")
add_dependencies(udwm_tests udwm_test_theme)
file(TO_NATIVE_PATH "${UDWM_TEST_THEME_FILE}" UDWM_TEST_THEME_FILE)
string(REPLACE "\\" "\\\\" UDWM_TEST_THEME_FILE "${UDWM_TEST_THEME_FILE}")
target_compile_definitions(udwm_tests PRIVATE UDWM_TEST_THEME_FILE=L"${UDWM_TEST_THEME_FILE}")

add_test(NAME udwm_tests COMMAND udwm_tests)

# PORT10: tools/themeprobe dumps the DWMWindow theme values through either theme backend (docs/win10-plan.md,
# Phase 1). Static CRT, so the same EXE runs on the Windows 7 VM.
add_executable(udwm_themeprobe
    "${CMAKE_SOURCE_DIR}/tools/themeprobe/themeprobe.cpp"
    "${CMAKE_SOURCE_DIR}/src/platform/ThemeSource.cpp"
    "${CMAKE_SOURCE_DIR}/src/platform/Platform.cpp")
target_include_directories(udwm_themeprobe PRIVATE "${CMAKE_SOURCE_DIR}/src")
target_compile_definitions(udwm_themeprobe PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX
                           _WIN32_WINNT=0x0601 WINVER=0x0601)
set_target_properties(udwm_themeprobe PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
target_link_libraries(udwm_themeprobe PRIVATE uxtheme advapi32 ntdll)
add_dependencies(udwm_themeprobe udwm_test_theme)

# PORT10: every static import and runtime binding resolves with its meaning on each build it is for (docs/imports.md).
get_filename_component(UDWM_AUDIT "${CMAKE_SOURCE_DIR}/../tools/win10/audit_imports.py" ABSOLUTE)
get_filename_component(UDWM_AUDIT_ORIGINAL "${CMAKE_SOURCE_DIR}/../shared/dll/udwm/uDWM.dll" ABSOLUTE)
add_test(NAME udwm_audit COMMAND "${Python3_EXECUTABLE}" -I "${UDWM_AUDIT}" "$<TARGET_FILE:udwm>"
                                 --defs "${CMAKE_SOURCE_DIR}/src/import"
                                 --bindings "${CMAKE_SOURCE_DIR}/src/platform/Bindings.inl"
                                 --original "${UDWM_AUDIT_ORIGINAL}")
