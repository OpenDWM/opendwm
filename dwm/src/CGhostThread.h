#pragma once

// docs/CGhostThread.md: the thread that owns the ghost windows of one desktop.

#include "CDynamicCountedObjectArray.h"
#include "CGhostWindow.h"
#include "CLock.h"

enum tagGHOSTTHREADSTATE
{
    GhostThreadNone = 0,        // (guess: names)
    GhostThreadIdle = 1,        // no worker thread
    GhostThreadRunning = 2,
    GhostThreadStopping = 3,
    GhostThreadDead = 4,
};

class CGhostThread : public CCountedObject
{
public:
    CGhostThread();
    ~CGhostThread() override;

    BOOL Initialize(const WCHAR *pszDesktop);
    BOOL IsValid();
    const WCHAR *GetThreadDesktopName();
    BOOL AssignGhostToThread(CGhostWindow *pGhost);
    BOOL ShutdownGhostThread(HANDLE *phThread);

private:
    BOOL DoGhostThreadStuff();
    BOOL CreateWorkerThread();
    DWORD PumpGhostWindowMsgs();
    tagGHOSTTHREADSTATE GetState();
    DWORD WorkerThreadProc();
    tagGHOSTTHREADSTATE SetState(tagGHOSTTHREADSTATE state);
    BOOL CleanupAllGhosts(BOOL fRemoveAll);

    static DWORD WINAPI s_ThreadProc(void *pvParameter);

    CLock m_lock;                   // +0x10
    tagGHOSTTHREADSTATE m_state;    // +0x38
    HANDLE m_hWorkEvent;            // +0x40 auto-reset: a ghost to create, or stop
    WCHAR *m_pszDesktop;            // +0x48 g_hProcessHeap
    HDESK m_hDesktop;               // +0x50
    HANDLE m_hReadyEvent;           // +0x58 only during CreateWorkerThread
    HANDLE m_hThread;               // +0x60
    DWORD m_dwThreadId;             // +0x68
    CDynamicCountedObjectArray m_rgGhosts;  // +0x70
};
static_assert(sizeof(CGhostThread) == 0x90, "CGhostThread layout");
