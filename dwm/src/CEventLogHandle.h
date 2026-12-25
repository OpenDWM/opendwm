#pragma once

// docs/CEventLogHandle.md: an event source. Not a CSynchronizableHandle: it cannot be waited on, and the destructor
// deregisters instead of closing.

#include <windows.h>

class CEventLogHandle
{
public:
    CEventLogHandle();
    ~CEventLogHandle();

    HRESULT RegisterSource(const WCHAR *pszSourceName);
    HRESULT Report(WORD wType, DWORD dwEventId, WORD cStrings, const WCHAR **rgpszStrings);

private:
    HANDLE m_h;     // +0x00
};
static_assert(sizeof(CEventLogHandle) == 8, "CEventLogHandle layout");
