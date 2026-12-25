#pragma once

// docs/CThreadHandle.md

#include "CSynchronizableHandle.h"

class CThreadHandle : public CSynchronizableHandle
{
public:
    HRESULT Create(DWORD (*pfnThreadProc)(void *), void *pvParameter);
};
