#pragma once

// docs/CLock.md

#include <windows.h>

class CLock
{
public:
    CLock();
    ~CLock();

    void Acquire();
    void Release();

private:
    CRITICAL_SECTION m_cs;      // +0x00
};
static_assert(sizeof(CLock) == 0x28, "CLock layout");
