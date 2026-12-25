# Initial cache for a debug-information build of the stack (tools/win10/vm_takeover.ps1 -Debug):
#   cmake -S . -B build-dbg -G "Visual Studio 17 2022" -A x64 -C tools/win10/debuginfo.cmake
#   cmake --build build-dbg --config Release
# Same code as the Release build (/O2), plus /Zi and a PDB per binary, so that cdb in the VM names our functions.
# Never shipped and not tested here: the normal builds stay without debug information.
set(DWM7_BUILD_TESTS OFF CACHE BOOL "")
set(DWM7_EXTRA_CMAKE_ARGS
    "-DCMAKE_CXX_FLAGS_RELEASE=/O2 /Ob2 /DNDEBUG /Zi"
    "-DCMAKE_C_FLAGS_RELEASE=/O2 /Ob2 /DNDEBUG /Zi"
    "-DCMAKE_SHARED_LINKER_FLAGS_RELEASE=/DEBUG /INCREMENTAL:NO /OPT:REF /OPT:ICF"
    "-DCMAKE_EXE_LINKER_FLAGS_RELEASE=/DEBUG /INCREMENTAL:NO /OPT:REF /OPT:ICF"
    CACHE STRING "")
