# Host tests: the dwmredir_core objects linked with the toolset's normal CRT, with fake imports.
# Run: build\tests\Release\dwmredir_tests.exe (or ctest --test-dir build -C Release)
add_executable(dwmredir_tests
    main.cpp
    Fakes.cpp
    Detour.cpp
    MrowTests.cpp
    WindowTests.cpp
)

target_link_libraries(dwmredir_tests PRIVATE
    dwmredir_core
    # Delay-loaded, as this host's dwmcore.dll has none of these exports: every call goes to a fake (Fakes::SetOwnImport).
    dwmcore_import user32private gdi32private
    kernel32 ntdll user32 gdi32 advapi32 avrt
    # dwmredir_core's _NO_CRT_STDIO_INLINE turns printf into a plain import, which the UCRT provides here.
    legacy_stdio_definitions
)
target_link_options(dwmredir_tests PRIVATE /DELAYLOAD:AVRT.dll /DELAYLOAD:dwmcore.dll /DELAYLOAD:USER32.dll /DELAYLOAD:GDI32.dll /IGNORE:4199
                    # A detour needs each function at its own address.
                    /OPT:NOICF)


add_test(NAME dwmredir_tests COMMAND dwmredir_tests)
add_test(NAME dwmredir_resources COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/extract_rsrc.py" check
                                         "$<TARGET_FILE:dwmredir>")

# PORT10: every static import and runtime binding resolves with its meaning on each build it is for (docs/imports.md).
get_filename_component(DWMREDIR_AUDIT "${CMAKE_SOURCE_DIR}/../tools/win10/audit_imports.py" ABSOLUTE)
get_filename_component(DWMREDIR_AUDIT_ORIGINAL "${DWMREDIR_ORIGINAL_DLL}" ABSOLUTE)
add_test(NAME dwmredir_audit COMMAND "${Python3_EXECUTABLE}" -I "${DWMREDIR_AUDIT}" "$<TARGET_FILE:dwmredir>"
                                     --defs "${CMAKE_SOURCE_DIR}/src/import"
                                     --bindings "${CMAKE_SOURCE_DIR}/src/platform/Bindings.inl"
                                     --original "${DWMREDIR_AUDIT_ORIGINAL}")
