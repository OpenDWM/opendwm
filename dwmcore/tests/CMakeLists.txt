# Host tests: the dwmcore_core objects linked with the toolset's normal CRT, plus the differential loader for the
# original dwmcore.dll (OrigDwmcore). Run: build\tests\Release\dwmcore_tests.exe (or ctest --test-dir build -C Release)
add_executable(dwmcore_tests
    main.cpp
    OrigDwmcore.cpp
    MathTests.cpp
    PixelFormatTests.cpp
    DllTests.cpp
    GeometryTests.cpp
    ScannerTests.cpp
    ShapeTests.cpp
    PixelConvertTests.cpp
    PaletteTests.cpp
    BitmapTests.cpp
    GradientTests.cpp
    GlyphTests.cpp
    BrushTests.cpp
    ConnectionTests.cpp
    CommandTests.cpp
    SchedulerTests.cpp
    DeviceTests.cpp
    DeviceDiffTests.cpp
    PipelineTests.cpp
    DisplayTests.cpp
    RenderPassTests.cpp
    RedirectionTests.cpp
    GlyphBlurTests.cpp
    PipelineDiffTests.cpp
    FakeWin7Imports.cpp
    PlatformTests.cpp
    RemoteOutputTests.cpp
    IndirectDisplayTests.cpp
    DCompTapeTests.cpp
    AnimationTests.cpp
    ExpressionTests.cpp
    AppMessagesTests.cpp
    MitInputTests.cpp
    FakeCoreMessaging.cpp
)

target_link_libraries(dwmcore_tests PRIVATE
    dwmcore_core
    kernel32 ntdll user32 gdi32 advapi32 ole32 windowscodecs d3d10_1 dxgi setupapi
    # dwmcore_core's _NO_CRT_STDIO_INLINE turns printf into a plain import, which the UCRT provides here.
    legacy_stdio_definitions
)

# PORT10: the genuine 10240 and 19041 DWM's DirectComposition tapes (docs/dcomp-plan.md D0, win10-19041-plan.md P4).
get_filename_component(DWMCORE_TAPES_DIR "${CMAKE_SOURCE_DIR}/../shared/tapes10" ABSOLUTE)
get_filename_component(DWMCORE_TAPES19041_DIR "${CMAKE_SOURCE_DIR}/../shared/tapes19041" ABSOLUTE)
target_compile_definitions(dwmcore_tests PRIVATE DWMCORE_ORIGINAL_DLL_PATH="${DWMCORE_ORIGINAL_DLL}"
                                                 DWMCORE_BUILT_DLL_PATH="$<TARGET_FILE:dwmcore>"
                                                 DWMCORE_TAPES_DIR="${DWMCORE_TAPES_DIR}"
                                                 DWMCORE_TAPES19041_DIR="${DWMCORE_TAPES19041_DIR}")
add_dependencies(dwmcore_tests dwmcore)

add_test(NAME dwmcore_tests COMMAND dwmcore_tests)
# PORT10: every static import and runtime binding resolves with its meaning on each build it is for (docs/imports.md).
get_filename_component(DWMCORE_AUDIT "${CMAKE_SOURCE_DIR}/../tools/win10/audit_imports.py" ABSOLUTE)
add_test(NAME dwmcore_audit COMMAND "${Python3_EXECUTABLE}" -I "${DWMCORE_AUDIT}" "$<TARGET_FILE:dwmcore>"
                                    --defs "${CMAKE_SOURCE_DIR}/src/import"
                                    --bindings "${CMAKE_SOURCE_DIR}/src/platform/Bindings.inl"
                                    --original "${DWMCORE_ORIGINAL_DLL}")

# The layer 9 scene player for the Windows 7 VM (tools/vmprobe): it talks to a dwmcore.dll through its exports only.
add_executable(scenebench ${CMAKE_SOURCE_DIR}/tools/vmprobe/scenebench.cpp)
target_include_directories(scenebench PRIVATE ${CMAKE_SOURCE_DIR}/src ${CMAKE_SOURCE_DIR}/tools/vmprobe)
set_property(TARGET scenebench PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
target_link_libraries(scenebench PRIVATE user32 gdi32)

# The fixed desktop for the real DWM on the VM.
add_executable(dwmscene WIN32 ${CMAKE_SOURCE_DIR}/tools/vmprobe/dwmscene.cpp)
set_property(TARGET dwmscene PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")

# Drives the desktop for the checks of the real DWM on the VM.
add_executable(dwmdrive ${CMAKE_SOURCE_DIR}/tools/vmprobe/dwmdrive.cpp)
set_property(TARGET dwmdrive PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")

# Leak tracing in the real DWM on the VM: heapinject loads heapwatch into dwm.exe.
add_library(heapwatch SHARED ${CMAKE_SOURCE_DIR}/tools/vmprobe/heapwatch.cpp)
set_property(TARGET heapwatch PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
add_executable(heapinject ${CMAKE_SOURCE_DIR}/tools/vmprobe/heapinject.cpp)
set_property(TARGET heapinject PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")
