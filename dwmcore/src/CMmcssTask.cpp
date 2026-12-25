// docs/CMmcssTask.md.

#include "CMmcssTask.h"
#include "WPF.h"
#include "Instrumentation.h"

// 0x7FF4E110ACC AreEqualMmTask
// The same joined task (index and priority), or the same name.
bool AreEqualMmTask(const DWM_MMTASK *pTask1, const DWM_MMTASK *pTask2)
{
    if (pTask1 == pTask2)
        return true;
    if (!pTask1 || !pTask2)
        return false;
    DWORD index = pTask1->taskIndex;
    return (index == pTask2->taskIndex && index && pTask1->priority == pTask2->priority) ||
           CompareStringOrdinal(pTask1->szTaskName, 64, pTask2->szTaskName, 64, FALSE) == CSTR_EQUAL;
}

// 0x7FF4E0FFFE4 CMmcssTask::CMmcssTask
CMmcssTask::CMmcssTask()
    : m_pTask(nullptr), m_hAvrt(nullptr), m_pfnSetCharacteristics(nullptr), m_pfnRevert(nullptr),
      m_pfnSetPriority(nullptr)
{
}

// 0x7FF4E119C28 CMmcssTask::~CMmcssTask
CMmcssTask::~CMmcssTask()
{
    UnloadRuntime();
}

// 0x7FF4E110A50 CMmcssTask::Set
// Leaves the current task and joins the new one (an empty name: none). Always S_OK: a task that cannot be joined is
// dropped, one whose priority is refused is kept at the normal priority.
HRESULT CMmcssTask::Set(const DWM_MMTASK *pTask)
{
    HRESULT hr;
    const DWM_MMTASK *pNew = pTask->szTaskName[0] ? pTask : nullptr;
    if (AreEqualMmTask(m_pTask, pNew))
        return S_OK;
    if (m_pTask)
        Revert();
    if (!pNew)
        goto Drop;
    if (!m_pTask)
    {
        hr = LoadRuntime();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 108);
            goto Failed;
        }
        m_pTask = static_cast<DWM_MMTASK *>(WPF::g_pProcessHeap->Alloc(sizeof(DWM_MMTASK)));
        if (!m_pTask)
        {
            DoStackCapture(E_OUTOFMEMORY, 117);
            goto Drop;
        }
    }
    memcpy(m_pTask, pNew, sizeof(DWM_MMTASK));
    hr = Apply();
    if (SUCCEEDED(hr))
        return S_OK;
    DoStackCapture(hr, 124);

Failed:
    if (hr == HRESULT_FROM_WIN32(ERROR_INVALID_PRIORITY))
    {
        if (m_pTask)
            m_pTask->priority = 0;
        return S_OK;
    }
Drop:
    if (m_pTask)
    {
        WPF::g_pProcessHeap->Free(m_pTask);
        m_pTask = nullptr;
    }
    return S_OK;
}

// 0x7FF4E0C14A8 CMmcssTask::Apply
// Joins the task (once) on the calling thread.
HRESULT CMmcssTask::Apply()
{
    if (!m_pTask || !m_pTask->szTaskName[0] || m_pTask->hTask)
        return S_OK;
    SetLastError(0);
    m_pTask->hTask = m_pfnSetCharacteristics(m_pTask->szTaskName, &m_pTask->taskIndex);
    if (!m_pTask->hTask)
        return TraceHR(HrFromLastError(), 172);
    SetLastError(0);
    if (!m_pfnSetPriority(m_pTask->hTask, m_pTask->priority))
        return TraceHR(HrFromLastError(), 176);
    return S_OK;
}

// 0x7FF4E0F6444 CMmcssTask::Revert
void CMmcssTask::Revert()
{
    if (m_pTask && m_pTask->hTask)
    {
        m_pfnRevert(m_pTask->hTask);
        m_pTask->hTask = nullptr;
    }
}

// 0x7FF4E110C5C CMmcssTask::LoadRuntime
HRESULT CMmcssTask::LoadRuntime()
{
    HRESULT hr;
    UINT line;
    if (m_hAvrt)
        return S_OK;
    SetLastError(0);
    m_hAvrt = LoadLibraryW(L"avrt.dll");
    if (!m_hAvrt)
    {
        line = 233;
        goto Failed;
    }
    SetLastError(0);
    m_pfnRevert = reinterpret_cast<PFN_AVREVERTMMTHREADCHARACTERISTICS>(
        GetProcAddress(m_hAvrt, "AvRevertMmThreadCharacteristics"));
    if (!m_pfnRevert)
    {
        line = 236;
        goto Failed;
    }
    SetLastError(0);
    m_pfnSetCharacteristics = reinterpret_cast<PFN_AVSETMMTHREADCHARACTERISTICSW>(
        GetProcAddress(m_hAvrt, "AvSetMmThreadCharacteristicsW"));
    if (!m_pfnSetCharacteristics)
    {
        line = 238;
        goto Failed;
    }
    SetLastError(0);
    m_pfnSetPriority = reinterpret_cast<PFN_AVSETMMTHREADPRIORITY>(GetProcAddress(m_hAvrt, "AvSetMmThreadPriority"));
    if (!m_pfnSetPriority)
    {
        line = 240;
        goto Failed;
    }
    return S_OK;

Failed:
    hr = HrFromLastError();
    DoStackCapture(hr, line);
    UnloadRuntime();
    return hr;
}

// 0x7FF4E119C30 CMmcssTask::UnloadRuntime
// As the original (dwmcore.md §16.26): leaving the task clears its index, not its handle.
void CMmcssTask::UnloadRuntime()
{
    if (m_pTask)
    {
        if (m_pfnRevert && m_pTask->hTask)
        {
            m_pfnRevert(m_pTask->hTask);
            m_pTask->taskIndex = 0;
        }
        WPF::g_pProcessHeap->Free(m_pTask);
        m_pTask = nullptr;
    }
    m_pfnRevert = nullptr;
    m_pfnSetCharacteristics = nullptr;
    m_pfnSetPriority = nullptr;
    FreeLibrary(m_hAvrt);
    m_hAvrt = nullptr;
}
