#pragma once

// Makes a function of this executable jump to another.

#include <windows.h>

namespace Detour
{
    // Overwrites c_cb bytes, which it saves in pbSaved for Remove.
    const int c_cb = 12;
    void Set(void *pTarget, void *pfn, BYTE *pbSaved);
    void Remove(void *pTarget, const BYTE *pbSaved);
}
