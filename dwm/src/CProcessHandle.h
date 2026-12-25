#pragma once

// docs/CProcessHandle.md

#include "CSynchronizableHandle.h"

class CProcessHandle : public CSynchronizableHandle
{
public:
    explicit CProcessHandle(HANDLE h = nullptr);

    HRESULT Open(DWORD dwProcessId, DWORD dwDesiredAccess);
};
