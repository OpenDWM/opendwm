// docs/CPartitionThread.md.

#include "CPartitionThread.h"
#include "CPartitionManager.h"
#include "Partition.h"
#include "Instrumentation.h"
#include "EtwEvents.h"

// 0x7FF4E0FEA40 CPartitionThread::CPartitionThread
CPartitionThread::CPartitionThread(CPartitionManager *pManager, int priority)
    : m_hThread(nullptr), m_priority(priority), m_pManager(pManager)
{
    // m_threadId is set by StartThread (the object is allocated zeroed).
}

// 0x7FF4E0FF734 CPartitionThread::~CPartitionThread
CPartitionThread::~CPartitionThread()
{
}

// 0x7FF4E141D00 CPartitionThread::GetFeedbackReader
// Only the vblank scheduler publishes timing.
HRESULT CPartitionThread::GetFeedbackReader(CMrowReader<_DWM_TIMING_INFO_EX> **ppReader)
{
    UNREFERENCED_PARAMETER(ppReader);
    return UCEERR_FEEDBACK_UNSUPPORTED;
}

// 0x7FF4E0FF0B0 CPartitionThread::StartThread
HRESULT CPartitionThread::StartThread()
{
    m_hThread = CreateThread(nullptr, 0, ThreadMain, this, 0, &m_threadId);
    if (!m_hThread)
        return TraceHR(E_OUTOFMEMORY, 105);
    SetThreadPriority(m_hThread, m_priority);
    return S_OK;
}

// 0x7FF4E0FF110 CPartitionThread::ThreadMain
// The manager deletes the thread object once Run returns.
DWORD WINAPI CPartitionThread::ThreadMain(void *pv)
{
    CPartitionThread *pThread = static_cast<CPartitionThread *>(pv);
    CPartitionManager *pManager = pThread->m_pManager;
    DWORD result = pThread->Run();
    pManager->ThreadStopped(pThread);
    return result;
}

// 0x7FF4E0FF4D0 CPartitionThread::Run
DWORD CPartitionThread::Run()
{
    WorkType work;
    do
    {
        ETW_EVENT0(EVTDESC_SCHEDULE_WORK_LOOP_Start);
        Partition *pPartition = nullptr;
        work = m_pManager->GetWork(&pPartition);
        switch (work)
        {
        case WorkType_Render:
            RenderPartition(pPartition);
            break;
        case WorkType_Present:
            PresentPartition(pPartition);
            break;
        case WorkType_Zombie:
            m_pManager->HandleZombiePartition(pPartition);
            break;
        default:
            break;
        }
        ETW_EVENT0(EVTDESC_SCHEDULE_WORK_LOOP_Stop);
    } while (work != WorkType_None);
    return 0;
}

// 0x7FF4E0FF55C CPartitionThread::RenderPartition
// Composes without frame timing; a composition that presented goes on to present work.
void CPartitionThread::RenderPartition(Partition *pPartition)
{
    bool fPresent = false;
    HRESULT hr = pPartition->Compose(&fPresent, nullptr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 129);
        m_pManager->ZombifyPartitionAndCompleteProcessing(pPartition, hr);
    }
    else if (fPresent)
    {
        m_pManager->SchedulePresentAndCompleteProcessing(pPartition);
    }
    else
    {
        pPartition->FlushChannels(false);
        m_pManager->CompleteProcessing(pPartition);
    }
}

// 0x7FF4E143F7C CPartitionThread::PresentPartition
void CPartitionThread::PresentPartition(Partition *pPartition)
{
    HRESULT hr = pPartition->Present(m_pManager, nullptr);
    if (SUCCEEDED(hr))
    {
        pPartition->FlushChannels(false);
        m_pManager->CompleteProcessing(pPartition);
    }
    else
    {
        DoStackCapture(hr, 176);
        m_pManager->ZombifyPartitionAndCompleteProcessing(pPartition, hr);
    }
}
