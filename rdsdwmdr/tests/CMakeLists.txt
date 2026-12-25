# Host tests: the rdsdwmdr_core objects linked with the toolset's normal CRT, plus the loader of 10240's rdsdwmdr.dll
# (OrigRdsdwmdr). Run: build\tests\Release\rdsdwmdr_tests.exe (or ctest --test-dir build -C Release)
add_executable(rdsdwmdr_tests
    main.cpp
    OrigRdsdwmdr.cpp
    Fakes.cpp
    RemoteTests.cpp
)

target_link_libraries(rdsdwmdr_tests PRIVATE
    rdsdwmdr_core
    kernel32 user32 gdi32 advapi32 dxgi ntdll
    # rdsdwmdr_core's _NO_CRT_STDIO_INLINE turns printf into a plain import, which the UCRT provides here.
    legacy_stdio_definitions
)

target_compile_definitions(rdsdwmdr_tests PRIVATE RDSDWMDR_ORIGINAL_DLL_PATH="${RDSDWMDR_ORIGINAL_DLL}")
add_dependencies(rdsdwmdr_tests rdsdwmdr)

add_test(NAME rdsdwmdr_tests COMMAND rdsdwmdr_tests)
# Every static import and runtime binding resolving with its meaning on each build it is for (docs/imports.md).
get_filename_component(RDSDWMDR_AUDIT "${CMAKE_SOURCE_DIR}/../tools/win10/audit_imports.py" ABSOLUTE)
add_test(NAME rdsdwmdr_audit COMMAND "${Python3_EXECUTABLE}" -I "${RDSDWMDR_AUDIT}" "$<TARGET_FILE:rdsdwmdr>"
                                     --bindings "${CMAKE_SOURCE_DIR}/src/platform/Bindings.inl"
                                     --original "${RDSDWMDR_ORIGINAL_DLL}")
