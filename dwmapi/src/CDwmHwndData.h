#pragma once

// docs/CDwmHwndData.md: what dwmapi remembers about a window of this process, in a table keyed by HWND. The elements are
// created by DwmExtendFrameIntoClientArea (the margins, read by DwmDefWindowProc), DwmSetPresentParameters (whether
// presents are queued) and the DX blt path of DwmpDxGetWindowSharedSurface (an event per window), and removed when the
// window is destroyed, by an in-context WinEvent hook that exists while the table is not empty.
//
// Every static member is used with s_cs held. The table owns copies of the elements: a pointer from FindElement or
// InsertElement is valid until s_cs is left.

#include <windows.h>
#include <uxtheme.h>
#include <stddef.h>

#include "CGenericTableMap.h"
#include "platform/DxSurface19041.h"

// A critical section built by a static constructor and deleted by its atexit destructor.
class CDwmCS
{
public:
    CDwmCS() { InitializeCriticalSection(&m_cs); }       // 0x7FF70F61E60
    ~CDwmCS() { DeleteCriticalSection(&m_cs); }         // 0x7FF70F64150

    operator CRITICAL_SECTION *() { return &m_cs; }

private:
    CRITICAL_SECTION m_cs;
};
static_assert(sizeof(CDwmCS) == 0x28, "CDwmCS layout");

class CDwmHwndData
{
public:
    // The key, and the element's fields (the original's are public too: its callers read them by offset).
    HWND m_hwnd;                    // +0x00
    MARGINS m_margins;              // +0x08 DwmExtendFrameIntoClientArea's last margins
    bool m_fQueuedPresent;          // +0x18 DwmSetPresentParameters' last fQueue
    HANDLE m_hDxBltEvent;           // +0x20 DwmDxBltEvent_<id>, closed when the window is destroyed
    ULONGLONG m_ullDxBltEventId;    // +0x28 the <id>
    ULONGLONG m_ullDxUpdateId;      // +0x30 the surface the event was last armed for
    Platform::ProxySurface *m_pProxySurface;    // +0x38 PORT10: 19041's, destroyed with the window

    static CDwmHwndData *FindElement(HWND hwnd);
    static HRESULT InsertElement(HWND hwnd, CDwmHwndData **ppData);
    static BOOL RemoveElement(HWND hwnd);

    static CDwmCS s_cs;                                                     // 0x7FF70F6E048
    static CGenericTableMap<unsigned __int64, CDwmHwndData> s_dwmHwndDataMap; // 0x7FF70F6E070
    static HWINEVENTHOOK s_hCleanupHook;                                    // 0x7FF70F6E190

private:
    static void LayoutCheck();
    static HRESULT EnsureWindowCleanupHook();
    static void RemoveWindowCleanupHook();
    static void CALLBACK WinEventCallback(HWINEVENTHOOK hWinEventHook, DWORD event, HWND hwnd, LONG idObject,
                                          LONG idChild, DWORD idEventThread, DWORD dwmsEventTime);
};
static_assert(sizeof(CDwmHwndData) == 0x40, "CDwmHwndData layout");
