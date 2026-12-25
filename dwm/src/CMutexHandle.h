#pragma once

// docs/CMutexHandle.md

#include "CSynchronizableHandle.h"

class CMutexHandle : public CSynchronizableHandle
{
public:
    explicit CMutexHandle(HANDLE h = nullptr);

    HRESULT Create(BOOL fInitialOwner, const WCHAR *pszName);
    HRESULT Release();
};
