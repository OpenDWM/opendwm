#include "CGhostThread.h"

#include <wchar.h>

#include "DwmImports.h"
#include "Globals.h"

namespace
{
    const ULONG c_cMaxGhostsPerThread = 50;
    const DWORD c_dwIdleTimeout = 60000;
    const DWORD c_dwWakeMask = 0x4FF;       // QS_ALLINPUT before the SDK added QS_TOUCH and QS_POINTER
    const DWORD c_dwExitNoDesktop = ERROR_ACCESS_DENIED;
}

// 0x10000817C CGhostThread::DoGhostThreadStuff
BOOL CGhostThread::DoGhostThreadStuff()
{
    BOOL fChanged = FALSE;
    CDynamicCountedObjectArray *prgToCreate = nullptr;

    m_lock.Acquire();
    if (m_state == GhostThreadRunning)
    {
        prgToCreate = HeapNew<CDynamicCountedObjectArray>();
        if (prgToCreate)
        {
            ULONG cGhosts = m_rgGhosts.GetCount();
            for (ULONG i = cGhosts; i-- > 0;)
            {
                CGhostWindow *pGhost = static_cast<CGhostWindow *>(m_rgGhosts.Get(i));
                switch (pGhost->GetState())
                {
                case GhostNotCreated:
                    prgToCreate->Add(pGhost);
                    break;

                case GhostDestroying:
                    if (!pGhost->DestroyGhostWindow())
                        break;
                    // fall through
                case GhostDestroyed:
                    m_rgGhosts.Remove(i);
                    fChanged = TRUE;
                    break;
                }
            }
        }
    }
    m_lock.Release();

    if (prgToCreate)
    {
        ULONG cGhosts = prgToCreate->GetCount();
        for (ULONG i = cGhosts; i-- > 0;)
        {
            CCountedObject *pObject = prgToCreate->Get(i);
            if (static_cast<CGhostWindow *>(pObject)->CreateGhostWindow())
                fChanged = TRUE;
            else
                SetEvent(m_hWorkEvent);
            prgToCreate->Remove(i);
        }
        delete prgToCreate;
    }
    return fChanged;
}

// 0x100008BC4 CGhostThread::CGhostThread
CGhostThread::CGhostThread()
    : m_state(GhostThreadNone), m_hWorkEvent(nullptr), m_pszDesktop(nullptr), m_hDesktop(nullptr), m_hReadyEvent(nullptr), m_hThread(nullptr),
      m_dwThreadId(0)
{
}

// 0x100008C1C CGhostThread::Initialize
BOOL CGhostThread::Initialize(const WCHAR *pszDesktop)
{
    m_hWorkEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (m_hWorkEvent && pszDesktop)
    {
        SIZE_T cch = wcslen(pszDesktop) + 1;
        m_pszDesktop = static_cast<WCHAR *>(HeapAlloc(g_hProcessHeap, 0, cch * sizeof(WCHAR)));
        if (m_pszDesktop && SUCCEEDED(StringCchCopyW(m_pszDesktop, cch, pszDesktop)))
        {
            m_hDesktop = OpenDesktopW(m_pszDesktop, 0, FALSE, DESKTOP_READOBJECTS | DESKTOP_CREATEWINDOW);
            if (m_hDesktop)
            {
                SetState(GhostThreadIdle);
                return TRUE;
            }
        }
    }
    SetState(GhostThreadDead);
    return FALSE;
}

// 0x100008D80 CGhostThread::IsValid
BOOL CGhostThread::IsValid()
{
    tagGHOSTTHREADSTATE state = GetState();
    return state == GhostThreadIdle || state == GhostThreadRunning;
}

// 0x10000989C CGhostThread::GetThreadDesktopName
const WCHAR *CGhostThread::GetThreadDesktopName()
{
    return m_pszDesktop;
}

// 0x1000098B0 CGhostThread::AssignGhostToThread
BOOL CGhostThread::AssignGhostToThread(CGhostWindow *pGhost)
{
    BOOL fAssigned = FALSE;
    BOOL fStartThread = FALSE;

    m_lock.Acquire();
    tagGHOSTTHREADSTATE state = GetState();
    if (state == GhostThreadIdle)
        fStartThread = TRUE;
    if (state == GhostThreadIdle || state == GhostThreadRunning)
    {
        if (m_rgGhosts.GetCount() < c_cMaxGhostsPerThread && m_rgGhosts.Add(pGhost))
        {
            SetEvent(m_hWorkEvent);
            fAssigned = TRUE;
        }
        else
        {
            fStartThread = FALSE;
        }
        if (fStartThread)
            CreateWorkerThread();
    }
    m_lock.Release();

    // A sibling frost window requested from the ghost thread itself: it waits for nothing there.
    if (fAssigned && GetState() == GhostThreadRunning && GetCurrentThreadId() == m_dwThreadId && pGhost->GetState() == GhostNotCreated &&
        !pGhost->CreateGhostWindow())
    {
        SetEvent(m_hWorkEvent);
    }
    return fAssigned;
}

// 0x100009990 CGhostThread::CreateWorkerThread
BOOL CGhostThread::CreateWorkerThread()
{
    BOOL fStarted = FALSE;
    m_hReadyEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (m_hReadyEvent)
    {
        AddRef();
        if (m_hThread)
            CloseHandle(m_hThread);
        m_hThread = CreateThread(nullptr, 0, s_ThreadProc, this, CREATE_SUSPENDED, &m_dwThreadId);
        if (m_hThread)
        {
            HANDLE rgHandles[2] = {m_hReadyEvent, m_hThread};
            SetState(GhostThreadRunning);
            ResumeThread(m_hThread);
            DWORD dwResult = WaitForMultipleObjectsEx(2, rgHandles, FALSE, INFINITE, FALSE);
            if (dwResult == WAIT_OBJECT_0)
            {
                fStarted = TRUE;
            }
            else if (dwResult == WAIT_OBJECT_0 + 1)
            {
                SetState(GhostThreadIdle);
                m_dwThreadId = 0;
                DWORD dwExitCode;
                if (GetExitCodeThread(m_hThread, &dwExitCode) && dwExitCode == c_dwExitNoDesktop)
                {
                    CleanupAllGhosts(TRUE);
                    SetState(GhostThreadDead);
                }
                CloseHandle(m_hThread);
                m_hThread = nullptr;
            }
            else
            {
                ShutdownGhostThread(nullptr);
            }
        }
        else
        {
            Release();
        }
        CloseHandle(m_hReadyEvent);
        m_hReadyEvent = nullptr;
    }
    return fStarted;
}

// 0x10000A2F0 CGhostThread::PumpGhostWindowMsgs
DWORD CGhostThread::PumpGhostWindowMsgs()
{
    BOOL fContinue = TRUE;
    while (GetState() == GhostThreadRunning)
    {
        m_lock.Acquire();
        DWORD dwTimeout = m_rgGhosts.GetCount() ? INFINITE : c_dwIdleTimeout;
        m_lock.Release();

        DWORD dwResult = MsgWaitForMultipleObjectsEx(1, &m_hWorkEvent, dwTimeout, c_dwWakeMask, MWMO_ALERTABLE);
        if (dwResult == WAIT_OBJECT_0)
        {
            DoGhostThreadStuff();
        }
        else if (dwResult == WAIT_OBJECT_0 + 1)
        {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                if ((!msg.hwnd && !msg.message) || WaitForSingleObject(m_hWorkEvent, 0) == WAIT_OBJECT_0)
                    DoGhostThreadStuff();
                HWND hWndRoot = GetAncestor(msg.hwnd, GA_ROOT);
                if (HungWindowFromGhostWindow(hWndRoot) || !IsDialogMessageW(hWndRoot, &msg))
                {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
            }
        }
        else if (dwResult == WAIT_TIMEOUT)
        {
            m_lock.Acquire();
            if (!m_rgGhosts.GetCount())
                fContinue = FALSE;
            m_lock.Release();
        }
        else if (dwResult == WAIT_FAILED)
        {
            return GetLastError();
        }

        if (!fContinue)
            return 0;
    }
    return 0;
}

// 0x10000A414 CGhostThread::GetState
tagGHOSTTHREADSTATE CGhostThread::GetState()
{
    m_lock.Acquire();
    tagGHOSTTHREADSTATE state = m_state;
    m_lock.Release();
    return state;
}

// 0x10000A494 CGhostThread::s_ThreadProc
DWORD WINAPI CGhostThread::s_ThreadProc(void *pvParameter)
{
    CGhostThread *pThis = static_cast<CGhostThread *>(pvParameter);
    DWORD dwResult = pThis->WorkerThreadProc();
    pThis->Release();
    return dwResult;
}

// 0x10000A4C4 CGhostThread::WorkerThreadProc
DWORD CGhostThread::WorkerThreadProc()
{
    if (!SetThreadDesktop(m_hDesktop) || !SetEvent(m_hReadyEvent))
        return GetLastError();

    DWORD dwResult = PumpGhostWindowMsgs();
    m_lock.Acquire();
    tagGHOSTTHREADSTATE state = GetState() != GhostThreadRunning ? GhostThreadDead : GhostThreadIdle;
    CleanupAllGhosts(state == GhostThreadDead);
    m_dwThreadId = 0;
    SetState(state);
    m_lock.Release();
    return dwResult;
}

// 0x10000A570 CGhostThread::SetState
tagGHOSTTHREADSTATE CGhostThread::SetState(tagGHOSTTHREADSTATE state)
{
    m_lock.Acquire();
    tagGHOSTTHREADSTATE stateOld = m_state;
    m_state = state;
    m_lock.Release();
    return stateOld;
}

// 0x10000A6CC CGhostThread::CleanupAllGhosts
BOOL CGhostThread::CleanupAllGhosts(BOOL fRemoveAll)
{
    BOOL fAllDestroyed = TRUE;
    ULONG cGhosts = m_rgGhosts.GetCount();
    for (ULONG i = cGhosts; i-- > 0;)
    {
        CGhostWindow *pGhost = static_cast<CGhostWindow *>(m_rgGhosts.Get(i));
        GHOSTSTATE state = pGhost->GetState();
        BOOL fRemove = fRemoveAll;
        if (state == GhostDestroyed)
        {
            fRemove = TRUE;
        }
        else if (state >= GhostNotCreated && state <= GhostDestroying)
        {
            if (pGhost->DestroyGhostWindow())
                fRemove = TRUE;
            else
                fAllDestroyed = FALSE;
        }
        if (fRemove)
            m_rgGhosts.Remove(i);
    }
    return fAllDestroyed;
}

// 0x100011D44 CGhostThread::~CGhostThread
CGhostThread::~CGhostThread()
{
    if (m_hThread)
        CloseHandle(m_hThread);
    if (m_hDesktop)
        CloseDesktop(m_hDesktop);
    if (m_pszDesktop)
        HeapFree(g_hProcessHeap, 0, m_pszDesktop);
    if (m_hWorkEvent)
        CloseHandle(m_hWorkEvent);
}

// 0x100011DC4 CGhostThread::ShutdownGhostThread
BOOL CGhostThread::ShutdownGhostThread(HANDLE *phThread)
{
    BOOL fWake = FALSE;
    if (phThread)
        *phThread = nullptr;

    m_lock.Acquire();
    tagGHOSTTHREADSTATE state = GetState();
    if (state == GhostThreadIdle)
    {
        SetState(GhostThreadDead);
    }
    else if (state == GhostThreadRunning || state == GhostThreadStopping)
    {
        if (state == GhostThreadRunning)
            SetState(GhostThreadStopping);
        SetEvent(m_hWorkEvent);
        fWake = TRUE;
    }

    if (phThread && fWake)
        DuplicateHandle(GetCurrentProcess(), m_hThread, GetCurrentProcess(), phThread, 0, FALSE, DUPLICATE_SAME_ACCESS);
    m_lock.Release();
    return state == GhostThreadDead;
}
