#include "CGhostMgr.h"

#include "CCrashFrostWindow.h"
#include "CSiblingFrostWindow.h"
#include "DwmImports.h"
#include "Etw.h"
#include "GhostGlobals.h"
#include "Globals.h"

UINT CGhostMgr::s_uHangRepMsg;
BOOL CGhostMgr::s_bSuperclassed;
CGhostMgr *CGhostMgr::s_pgm;
BOOL CGhostMgr::s_bInShutdown;

namespace
{
    const ULONG c_cMaxGhostThreads = 64;
    const DWORD c_dwSqmHungProcess = 0x8EB;
}

// 0x100004F08 CGhostMgr::Initialize
HRESULT CGhostMgr::Initialize()
{
    if (!s_bSuperclassed)
    {
        HANDLE hThread = CreateThread(nullptr, 0, SuperclassGhostsThreadProc, reinterpret_cast<void *>(CGhostWindow::s_GhostWndProc), 0, nullptr);
        if (hThread)
        {
            s_bSuperclassed = TRUE;
            SetThreadPriority(hThread, THREAD_PRIORITY_HIGHEST);
            CloseHandle(hThread);
        }
    }
    if (!s_uHangRepMsg)
        s_uHangRepMsg = RegisterWindowMessageW(L"WerHangRepMessage");

    if (s_bSuperclassed && s_uHangRepMsg)
    {
        s_pgm = HeapNewClear<CGhostMgr>();
        if (s_pgm)
            return S_OK;
    }
    return E_OUTOFMEMORY;
}

// 0x100004FE0 CGhostMgr::CGhostMgr
CGhostMgr::CGhostMgr()
{
}

// 0x100008E58 CGhostMgr::FindGhostProcess
CGhostProcess *CGhostMgr::FindGhostProcess(DWORD dwProcessId)
{
    CGhostProcess *pProcess = nullptr;
    m_lock.Acquire();
    if (!s_bInShutdown)
    {
        ULONG cProcesses = m_rgProcesses.GetCount();
        for (ULONG i = cProcesses; i-- > 0;)
        {
            pProcess = static_cast<CGhostProcess *>(m_rgProcesses.Get(i));
            if (pProcess && pProcess->IsValid())
            {
                if (pProcess->GetProcessId() == dwProcessId)
                {
                    pProcess->AddRef();
                    m_lock.Release();
                    return pProcess;
                }
            }
            else
            {
                m_rgProcesses.Remove(i);
            }
        }

        pProcess = HeapNewClear<CGhostProcess>(dwProcessId);
        if (pProcess && !m_rgProcesses.Add(pProcess))
        {
            pProcess->Release();
            pProcess = nullptr;
        }
    }
    m_lock.Release();
    return pProcess;
}

// 0x1000097CC CGhostMgr::FindGhostThread
CGhostThread *CGhostMgr::FindGhostThread(const WCHAR *pszDesktop)
{
    CGhostThread *pThread = nullptr;
    m_lock.Acquire();
    if (!s_bInShutdown)
    {
        ULONG cThreads = m_rgThreads.GetCount();
        for (ULONG i = cThreads; i-- > 0;)
        {
            CGhostThread *pCandidate = static_cast<CGhostThread *>(m_rgThreads.Get(i));
            if (!pCandidate->IsValid())
            {
                m_rgThreads.Remove(i);
            }
            else if (lstrcmpiW(pCandidate->GetThreadDesktopName(), pszDesktop) == 0)
            {
                pThread = pCandidate;
                pThread->AddRef();
                m_lock.Release();
                return pThread;
            }
        }

        if (cThreads < c_cMaxGhostThreads)
        {
            pThread = HeapNewClear<CGhostThread>();
            if (pThread && (!pThread->Initialize(pszDesktop) || !m_rgThreads.Add(pThread)))
            {
                pThread->Release();
                pThread = nullptr;
            }
        }
    }
    m_lock.Release();
    return pThread;
}

// 0x100009D58 CGhostMgr::HandleRequest
BOOL CGhostMgr::HandleRequest(const GHOSTINFO *pInfo, GHOSTMSG *pMsg, CGhostWindow **ppGhost)
{
    BOOL fResult = FALSE;
    BOOL fReplyLater = FALSE;
    if (ppGhost)
        *ppGhost = nullptr;

    if (!s_bInShutdown)
    {
        if (pInfo->dwRequest == GhostRequestHung && Cached_WinSqmIsOptedIn())
        {
            WCHAR szName[64];
            HRESULT hr = ProcessNameFromPid(pInfo->dwProcessId, szName);
            if (SUCCEEDED(hr) || hr == HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER))
            {
                SQM_STREAM_ENTRY entry = {2, szName[0] ? szName : L"(null)"};
                WinSqmAddToStream(nullptr, c_dwSqmHungProcess, 1, &entry);
            }
        }

        if (pInfo->dwRequest == GhostRequestWerDialog)
        {
            CGhostProcess *pProcess = FindGhostProcess(pInfo->dwProcessId);
            if (pProcess)
            {
                fResult = pProcess->SetErrorReportingHwnd(pInfo->hWndOther);
                pProcess->Release();
            }
        }
        else
        {
            BOOL fCloseDesktop = FALSE;
            HDESK hDesktop = GetThreadDesktop(pInfo->dwThreadId);
            if (!hDesktop)
            {
                hDesktop = OpenThreadDesktop(pInfo->dwThreadId, 0, FALSE, DESKTOP_READOBJECTS | DESKTOP_CREATEWINDOW);
                fCloseDesktop = hDesktop != nullptr;
            }

            void *pvName;
            if (hDesktop && GetDesktopName(hDesktop, &pvName))
            {
                CGhostThread *pThread = FindGhostThread(static_cast<const WCHAR *>(pvName));
                if (pThread)
                {
                    CGhostProcess *pProcess = FindGhostProcess(pInfo->dwProcessId);
                    if (pProcess)
                    {
                        CGhostWindow *pGhost = nullptr;
                        BOOL fValidRequest = TRUE;
                        switch (pInfo->dwRequest)
                        {
                        case GhostRequestHung:
                            if (EtwEnabled(WERSVC_TRIGGER_PROVIDER_GUID_Context, StartTrigger))
                                TemplateEventDescriptor(Microsoft_Windows_Feedback_Service_TriggerProviderHandle, &StartTrigger);
                            pGhost = HeapNewClear<CGhostWindow>(pInfo->hWnd, pProcess);
                            break;

                        case GhostRequestCrashed:
                            if (pProcess->MarkAsCrashedProcess(pInfo->hWndOther))
                            {
                                pGhost = HeapNewClear<CCrashFrostWindow>(pMsg, pProcess);
                                if (pGhost)
                                    fReplyLater = TRUE;
                            }
                            break;

                        case GhostRequestSiblingFrost:
                            pGhost = HeapNewClear<CSiblingFrostWindow>(pInfo->hWnd, pProcess);
                            break;

                        default:
                            fValidRequest = FALSE;
                            break;
                        }

                        if (fValidRequest && pGhost)
                        {
                            fResult = pThread->AssignGhostToThread(pGhost);
                            if (fResult && ppGhost)
                                *ppGhost = pGhost;
                            else
                            {
                                if (!fResult)
                                    pGhost->DestroyGhostWindow();
                                pGhost->Release();
                            }
                        }
                        pProcess->Release();
                    }
                    pThread->Release();
                }
                HeapFree(g_hProcessHeap, 0, pvName);
            }
            if (fCloseDesktop)
                CloseDesktop(hDesktop);
        }
    }

    if (pMsg && !fReplyLater)
    {
        pMsg->info.ullReply = 0;
        ReplyToSyncGhostMsg(pMsg);
    }
    return fResult;
}

// 0x10000A078 CGhostMgr::GetInstance
CGhostMgr *CGhostMgr::GetInstance()
{
    CGhostMgr *pMgr = nullptr;
    if (!s_bInShutdown)
    {
        pMgr = s_pgm;
        if (pMgr)
            pMgr->AddRef();
    }
    return pMgr;
}

// 0x100010D60 CGhostMgr::~CGhostMgr
CGhostMgr::~CGhostMgr()
{
}

// 0x100010DA4 CGhostMgr::CleanupGhostThreads
void CGhostMgr::CleanupGhostThreads(BOOL)
{
    m_lock.Acquire();
    ULONG cThreads = m_rgThreads.GetCount();
    for (ULONG i = cThreads; i-- > 0;)
    {
        static_cast<CGhostThread *>(m_rgThreads.Get(i))->ShutdownGhostThread(nullptr);
        m_rgThreads.Remove(i);
    }
    m_lock.Release();
}

// 0x100010E80 CGhostMgr::CleanupGhostProcs
void CGhostMgr::CleanupGhostProcs()
{
    m_lock.Acquire();
    for (ULONG i = m_rgProcesses.GetCount(); i-- > 0;)
        m_rgProcesses.Remove(i);
    m_lock.Release();
}

// 0x100010EE0 CGhostMgr::Cleanup
HRESULT CGhostMgr::Cleanup()
{
    CGhostMgr *pMgr = s_pgm;
    if (!pMgr)
        return S_FALSE;

    s_pgm = nullptr;
    pMgr->CleanupGhostThreads(FALSE);
    pMgr->CleanupGhostProcs();
    pMgr->Release();
    return S_OK;
}

// 0x100010F28 CGhostMgr::SetInShutdown
void CGhostMgr::SetInShutdown()
{
    s_bInShutdown = TRUE;
}
