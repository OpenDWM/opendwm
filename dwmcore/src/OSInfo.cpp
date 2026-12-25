// docs/OSInfo.md

#include "OSInfo.h"

BOOL OSInfo::IsNT;
DWORD OSInfo::MinorVersion;
DWORD OSInfo::MajorVersion;
DWORD OSInfo::PageSize;
DWORD OSInfo::VAllocChunk;

// 0x7FF4E106B08 OSInfo::Initialize
void OSInfo::Initialize()
{
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    VAllocChunk = si.dwAllocationGranularity;
    PageSize = si.dwPageSize;

    OSVERSIONINFOW vi;
    vi.dwOSVersionInfoSize = sizeof(vi);
#pragma warning(suppress : 4996)    // GetVersionExW is deprecated; the original uses it (6.1 on Windows 7)
    if (GetVersionExW(&vi))
    {
        MajorVersion = vi.dwMajorVersion;
        MinorVersion = vi.dwMinorVersion;
        IsNT = vi.dwPlatformId == VER_PLATFORM_WIN32_NT;
    }
}
