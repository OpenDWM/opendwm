#pragma once

// docs/CAssertEntry.md: an 8-byte record cleared by its constructor.

#include "dwmcore.h"

class CAssertEntry
{
public:
    // 0x7FF4E0DCB00 CAssertEntry::CAssertEntry
    CAssertEntry() : m_dw0(0), m_dw4(0) {}

    DWORD m_dw0;        // +0x00
    DWORD m_dw4;        // +0x04
};
static_assert(sizeof(CAssertEntry) == 8, "CAssertEntry layout");
