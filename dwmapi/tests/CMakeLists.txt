# Host tests: the dwmapi_core objects linked with the toolset's normal CRT, plus the differential loader for the
# original dwmapi.dll (OrigDwmapi). Run: build\tests\Release\dwmapi_tests.exe (or ctest --test-dir build -C Release)
add_executable(dwmapi_tests
    main.cpp
    OrigDwmapi.cpp
    Fakes.cpp
    FakeDwm.cpp
    RetiredExportsTests.cpp
    ConnectionTests.cpp
    ApiDiff.cpp
    LocalApiTests.cpp
    PlatformTests.cpp
    ProtocolTests.cpp
)

# Never the SDK's dwmapi.lib: the exports under test are dwmapi_core's.
target_link_libraries(dwmapi_tests PRIVATE
    dwmapi_core
    # The private user32/gdi32 entry points of layers 4 and 5 exist on Windows 10 too; layer 7's (DwmGetDxSharedSurface,
    # SfmDx*, gdi32 #1005) do not (user32 #1554 is a runtime binding, src/platform/Bindings.inl). USER32 and GDI32 are delay-loaded (below), so that the executable
    # loads here and the tests patch the delay-load slots of the Windows 7-only ones (Fakes::Scoped) before any call.
    user32private gdi32private ntdll_import
    kernel32 ntdll user32 gdi32 advapi32 shlwapi
    # dwmapi_core's _NO_CRT_STDIO_INLINE turns printf into a plain import, which the UCRT provides here.
    legacy_stdio_definitions
)
target_link_options(dwmapi_tests PRIVATE /DELAYLOAD:SHLWAPI.dll
                    /DELAYLOAD:USER32.dll /DELAYLOAD:GDI32.dll /IGNORE:4199)

target_compile_definitions(dwmapi_tests PRIVATE DWMAPI_ORIGINAL_DLL_PATH="${DWMAPI_ORIGINAL_DLL}"
                                                DWMAPI_BUILT_DLL_PATH="$<TARGET_FILE:dwmapi>")
add_dependencies(dwmapi_tests dwmapi)

add_test(NAME dwmapi_tests COMMAND dwmapi_tests)
# PORT10: the merged export table applications import; the generated files up to date; every static import and runtime
# binding resolving with its meaning on each build it is for (docs/imports.md).
add_test(NAME dwmapi_portable_exports COMMAND "${Python3_EXECUTABLE}" -I
                                              "${CMAKE_SOURCE_DIR}/tools/gen_portable_exports.py" --dll "$<TARGET_FILE:dwmapi>")
add_test(NAME dwmapi_portable_generated COMMAND "${Python3_EXECUTABLE}" -I
                                                "${CMAKE_SOURCE_DIR}/tools/gen_portable_exports.py" --check)
get_filename_component(DWMAPI_AUDIT "${CMAKE_SOURCE_DIR}/../tools/win10/audit_imports.py" ABSOLUTE)
add_test(NAME dwmapi_audit COMMAND "${Python3_EXECUTABLE}" -I "${DWMAPI_AUDIT}" "$<TARGET_FILE:dwmapi>"
                                   --defs "${CMAKE_SOURCE_DIR}/src/import"
                                   --bindings "${CMAKE_SOURCE_DIR}/src/platform/Bindings.inl"
                                   --original "${DWMAPI_ORIGINAL_DLL}")
add_test(NAME dwmapi_resources COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/extract_rsrc.py" check
                                       "$<TARGET_FILE:dwmapi>")
