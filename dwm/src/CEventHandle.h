#pragma once

// docs/CEventHandle.md

#include "CSynchronizableHandle.h"

class CEventHandle : public CSynchronizableHandle
{
public:
    HRESULT Create(BOOL fManualReset, BOOL fInitialState, const WCHAR *pszName);
    HRESULT Open(const WCHAR *pszName, DWORD dwDesiredAccess);
    HRESULT Set();
};
