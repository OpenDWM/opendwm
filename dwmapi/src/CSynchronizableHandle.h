#pragma once

// docs/CSynchronizableHandle.md: a kernel handle that can be waited on, closed by the destructor. Copied from
// ../dwm/src/CSynchronizableHandle.h; this binary has no SignalAndWait.

#include <windows.h>

class CSynchronizableHandle
{
public:
    explicit CSynchronizableHandle(HANDLE h = nullptr);
    ~CSynchronizableHandle();

    void Close();
    HRESULT Wait(DWORD dwMilliseconds);

    HANDLE Get() const { return m_h; }

protected:
    HRESULT ProcessWaitResult(DWORD dwResult);

    HANDLE m_h;     // +0x00
};
static_assert(sizeof(CSynchronizableHandle) == 8, "CSynchronizableHandle layout");
