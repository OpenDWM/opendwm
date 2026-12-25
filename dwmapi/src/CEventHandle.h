#pragma once

// docs/CEventHandle.md: an event, as CSynchronizableHandle. This binary has only Create.

#include "CSynchronizableHandle.h"

class CEventHandle : public CSynchronizableHandle
{
public:
    HRESULT Create(BOOL fManualReset, BOOL fInitialState, const WCHAR *pszName);
};
static_assert(sizeof(CEventHandle) == 8, "CEventHandle layout");
