// docs/CDwmHwndData.md. The statics s_cs and s_dwmHwndDataMap are defined in CApiPortClient.cpp, with the two clients,
// so that the CRT constructs the four in the original's order.

#include "CDwmHwndData.h"

#include "Globals.h"
#include "Instrumentation.h"

// Set by DllMain (src/dllmain.cpp); defined here, with its user, so that the host tests link it.
HINSTANCE g_hDwmApiInstance;

HWINEVENTHOOK CDwmHwndData::s_hCleanupHook;

void CDwmHwndData::LayoutCheck()
{
    static_assert(offsetof(CDwmHwndData, m_hwnd) == 0x00, "CDwmHwndData layout");
    static_assert(offsetof(CDwmHwndData, m_margins) == 0x08, "CDwmHwndData layout");
    static_assert(offsetof(CDwmHwndData, m_fQueuedPresent) == 0x18, "CDwmHwndData layout");
    static_assert(offsetof(CDwmHwndData, m_hDxBltEvent) == 0x20, "CDwmHwndData layout");
    static_assert(offsetof(CDwmHwndData, m_ullDxBltEventId) == 0x28, "CDwmHwndData layout");
    static_assert(offsetof(CDwmHwndData, m_ullDxUpdateId) == 0x30, "CDwmHwndData layout");
}

// 0x7FF70F632F0 CDwmHwndData::FindElement
CDwmHwndData *CDwmHwndData::FindElement(HWND hwnd)
{
    CDwmHwndData key = {};
    key.m_hwnd = hwnd;
    return static_cast<CDwmHwndData *>(RtlLookupElementGenericTable(s_dwmHwndDataMap.Table(), &key));
}

// 0x7FF70F6354C CDwmHwndData::InsertElement
// The window's element, new (all zero) or existing. The hook is ensured first, and its failure ignored. Line 0xCA.
HRESULT CDwmHwndData::InsertElement(HWND hwnd, CDwmHwndData **ppData)
{
    CDwmHwndData data = {};
    data.m_hwnd = hwnd;
    HRESULT hr = S_OK;
    EnsureWindowCleanupHook();
    *ppData = static_cast<CDwmHwndData *>(
        RtlInsertElementGenericTable(s_dwmHwndDataMap.Table(), &data, sizeof(data), nullptr));
    if (!*ppData)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 0xCA);
    }
    return hr;
}

// 0x7FF70F633B8 CDwmHwndData::RemoveElement
// The hook goes when the table is empty afterwards, whether or not the window had an element.
BOOL CDwmHwndData::RemoveElement(HWND hwnd)
{
    CDwmHwndData key = {};
    key.m_hwnd = hwnd;
    BOOL fDeleted = RtlDeleteElementGenericTable(s_dwmHwndDataMap.Table(), &key);
    if (!RtlNumberGenericTableElements(s_dwmHwndDataMap.Table()))
        RemoveWindowCleanupHook();
    return fDeleted;
}

// 0x7FF70F635C4 CDwmHwndData::EnsureWindowCleanupHook
// Called with s_cs held, which it leaves to install the hook: EVENT_OBJECT_DESTROY of this process's windows, in
// context, so that the callback runs on the thread that destroys the window. If another thread installed one meanwhile,
// this one is removed again. Line 0x3D.
HRESULT CDwmHwndData::EnsureWindowCleanupHook()
{
    HRESULT hr = S_OK;
    if (s_hCleanupHook)
        return hr;

    LeaveCriticalSection(s_cs);
    SetLastError(0);
    HWINEVENTHOOK hHook = SetWinEventHook(EVENT_OBJECT_DESTROY, EVENT_OBJECT_DESTROY, g_hDwmApiInstance, WinEventCallback,
                                          GetCurrentProcessId(), 0, WINEVENT_INCONTEXT);
    if (hHook)
    {
        EnterCriticalSection(s_cs);
        if (!s_hCleanupHook)
        {
            s_hCleanupHook = hHook;
            return hr;
        }
        LeaveCriticalSection(s_cs);
        UnhookWinEvent(hHook);
    }
    else
    {
        hr = HrFromLastError();
        DoStackCapture(hr, 0x3D);
    }
    EnterCriticalSection(s_cs);
    return hr;
}

// 0x7FF70F6362C CDwmHwndData::RemoveWindowCleanupHook
void CDwmHwndData::RemoveWindowCleanupHook()
{
    if (s_hCleanupHook)
    {
        UnhookWinEvent(s_hCleanupHook);
        s_hCleanupHook = nullptr;
    }
}

// 0x7FF70F63344 CDwmHwndData::WinEventCallback
// A window (OBJID_WINDOW) of this process is destroyed: its DX blt event is closed, its proxy surface destroyed (PORT10)
// and its element removed.
void CALLBACK CDwmHwndData::WinEventCallback(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG idObject, LONG, DWORD, DWORD)
{
    if (event != EVENT_OBJECT_DESTROY || idObject != OBJID_WINDOW)
        return;

    EnterCriticalSection(s_cs);
    CDwmHwndData *pData = FindElement(hwnd);
    if (pData && pData->m_hDxBltEvent)
        CloseHandle(pData->m_hDxBltEvent);
    if (pData)
        Platform::DestroyProxySurface(pData->m_pProxySurface);
    RemoveElement(hwnd);
    LeaveCriticalSection(s_cs);
}
