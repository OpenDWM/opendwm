#pragma once

// docs/CSynchronizableHandle.md: a kernel handle that can be waited on, closed by the destructor.

#include <windows.h>

class CSynchronizableHandle
{
public:
    explicit CSynchronizableHandle(HANDLE h = nullptr);
    ~CSynchronizableHandle();

    void Close();
    HRESULT Wait(DWORD dwMilliseconds);
    HRESULT SignalAndWait(HANDLE hObjectToSignal, DWORD dwMilliseconds);

    HANDLE Get() const { return m_h; }
    bool IsValid() const { return m_h != nullptr; }

    // Gives the handle away: the original clears the field by hand, so that the destructor leaves it open.
    HANDLE Detach()
    {
        HANDLE h = m_h;
        m_h = nullptr;
        return h;
    }

protected:
    HRESULT ProcessWaitResult(DWORD dwResult);

    HANDLE m_h;     // +0x00
};
static_assert(sizeof(CSynchronizableHandle) == 8, "CSynchronizableHandle layout");
