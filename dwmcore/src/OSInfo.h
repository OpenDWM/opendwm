#pragma once

// docs/OSInfo.md: process-wide OS facts, filled once at startup.

#include "dwmcore.h"

class OSInfo
{
public:
    static void Initialize();

    static BOOL IsNT;               // 0x7FF4E1890BC
    static DWORD MinorVersion;      // 0x7FF4E1890C0
    static DWORD MajorVersion;      // 0x7FF4E1890C4
    static DWORD PageSize;          // 0x7FF4E1890C8
    static DWORD VAllocChunk;       // 0x7FF4E1890CC
};
