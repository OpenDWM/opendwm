#pragma once

// docs/CMILResourceIndex.md: holds one resource cache index (0xFFFFFFFF: none) and gives it back on destruction.
// The embedding class sets m_index to -1 in its constructor.

#include "dwmcore.h"

class CMILResourceIndex
{
public:
    ULONG GetIndex() const { return m_index; }

protected:
    HRESULT AcquireIndex();
    ~CMILResourceIndex();

    ULONG m_index;      // +0x00
};
static_assert(sizeof(CMILResourceIndex) == 4, "CMILResourceIndex layout");
