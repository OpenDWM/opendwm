#pragma once

// The ntdll entry points dwmcore imports directly (sections for the bitmap uploads).

#include "dwmcore.h"
#include <winternl.h>

extern "C" NTSTATUS NTAPI NtCreateSection(HANDLE *SectionHandle, ACCESS_MASK DesiredAccess, void *ObjectAttributes,
                                          LARGE_INTEGER *MaximumSize, ULONG SectionPageProtection,
                                          ULONG AllocationAttributes, HANDLE FileHandle);
extern "C" NTSTATUS NTAPI NtMapViewOfSection(HANDLE SectionHandle, HANDLE ProcessHandle, void **BaseAddress,
                                             ULONG_PTR ZeroBits, SIZE_T CommitSize, LARGE_INTEGER *SectionOffset,
                                             SIZE_T *ViewSize, DWORD InheritDisposition, ULONG AllocationType,
                                             ULONG Win32Protect);
extern "C" NTSTATUS NTAPI NtUnmapViewOfSection(HANDLE ProcessHandle, void *BaseAddress);

extern "C" ULONG NTAPI WinSqmIsOptedIn();
extern "C" void NTAPI WinSqmAddToStream(HANDLE hSession, DWORD datapoint, DWORD cEntries, void *pEntries);

// SystemBasicInformation's layout (winternl.h keeps it opaque).
struct SYSTEM_BASIC_INFORMATION_DWM
{
    ULONG Reserved;
    ULONG TimerResolution;
    ULONG PageSize;                     // +0x08
    ULONG NumberOfPhysicalPages;        // +0x0C
    ULONG LowestPhysicalPageNumber;
    ULONG HighestPhysicalPageNumber;
    ULONG AllocationGranularity;
    ULONG_PTR MinimumUserModeAddress;   // +0x20
    ULONG_PTR MaximumUserModeAddress;
    KAFFINITY ActiveProcessorsAffinityMask;
    CCHAR NumberOfProcessors;
};
static_assert(sizeof(SYSTEM_BASIC_INFORMATION_DWM) == 0x40, "SYSTEM_BASIC_INFORMATION layout");

// SECTION_INHERIT
const DWORD c_ViewUnmap = 2;
