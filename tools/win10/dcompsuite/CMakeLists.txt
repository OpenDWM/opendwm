cmake_minimum_required(VERSION 3.20)

# dcompsuite (README.md): a Win32 DirectComposition client that shows every feature of Windows 10 10240's
# DirectComposition API, one labelled cell each. A test tool, not a module of OpenDWM: its own project, the static CRT
# (it runs on any Windows 10 without a runtime), built apart from the superbuild:
#   cmake -S tools/win10/dcompsuite -B build/dcompsuite -A x64
#   cmake --build build/dcompsuite --config Release      ->  build/dcompsuite/Release/dcompsuite.exe

project(dcompsuite LANGUAGES CXX)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_executable(dcompsuite WIN32
    src/main.cpp
    src/Suite.cpp
    src/PagesContent.cpp
    src/PagesTree.cpp
    src/PagesAnimation.cpp
    src/PagesEffects.cpp
    src/PagesSystem.cpp)

target_compile_features(dcompsuite PRIVATE cxx_std_17)
# Windows 10's headers (IDCompositionDevice3, IDXGIFactoryMedia); the program itself binds nothing newer than 10240.
target_compile_definitions(dcompsuite PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00
                           NTDDI_VERSION=0x0A000000)
target_compile_options(dcompsuite PRIVATE /W4 /utf-8 /permissive-)
target_link_libraries(dcompsuite PRIVATE d3d11 dxgi d2d1 dwrite dcomp user32 gdi32)
