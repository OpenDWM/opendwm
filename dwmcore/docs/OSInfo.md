# OSInfo

**Base:** none (static class) · **Source:** `export/classes/OSInfo.c` (1 function, 21 lines)

## Purpose
Process-wide OS facts, filled once at DLL load (`OSInfo::Initialize`, called from the startup code): page size,
allocation granularity, and the Windows version. Read by `DWMAPI::CheckOS` and by the memory code.

## Static state

| Name | Type | Source |
|---|---|---|
| `OSInfo::PageSize` | DWORD | `GetSystemInfo().dwPageSize` |
| `OSInfo::VAllocChunk` | DWORD | `GetSystemInfo().dwAllocationGranularity` (VirtualAlloc granularity) |
| `OSInfo::MajorVersion` | DWORD | `GetVersionExW().dwMajorVersion` |
| `OSInfo::MinorVersion` | DWORD | `GetVersionExW().dwMinorVersion` |
| `OSInfo::IsNT` | BYTE | `dwPlatformId == VER_PLATFORM_WIN32_NT (2)` |

## Methods

**0x7FF4E106B08 `OSInfo::Initialize()`**: `GetSystemInfo`, then `OSVERSIONINFOW` with `dwOSVersionInfoSize = 276`, `GetVersionExW`.
If the call fails the version fields are left unchanged (zero), `IsNT` = 0. (`GetVersionExW` lies on Windows 8.1+ manifests
but this DLL targets Windows 7 SP1; the value is 6.1 there.)

## Relationships
Used by `DWMAPI::CheckOS`, `CDelayLoadedModule<DWMAPI::CDWMAPIModuleInfo>::Load`, and the heap/VirtualAlloc code (page size).
