#pragma once

// docs/CMmcssTask.md: the multimedia class scheduler task the composition thread joins while rendering
// (Partition_SetCurrentMmTask, CComposition::ProcessRenderingStatus). avrt.dll is loaded with the first task.

#include "dwmcore.h"

// MILCMD_PARTITION_SETCURRENTMMTASK's task (144 bytes). An empty name means no task.
struct DWM_MMTASK
{
    WCHAR szTaskName[64];       // +0x00 an MMCSS task ("Window Manager")
    DWORD taskIndex;            // +0x80 AvSetMmThreadCharacteristicsW's index
    int priority;               // +0x84 AVRT_PRIORITY
    HANDLE hTask;               // +0x88 the joined task, or NULL
};
static_assert(offsetof(DWM_MMTASK, hTask) == 0x88, "DWM_MMTASK layout");
static_assert(sizeof(DWM_MMTASK) == 0x90, "DWM_MMTASK layout");

bool AreEqualMmTask(const DWM_MMTASK *pTask1, const DWM_MMTASK *pTask2);

class CMmcssTask
{
public:
    CMmcssTask();
    ~CMmcssTask();

    HRESULT Set(const DWM_MMTASK *pTask);
    HRESULT Apply();
    void Revert();

private:
    HRESULT LoadRuntime();
    void UnloadRuntime();

    typedef HANDLE(WINAPI *PFN_AVSETMMTHREADCHARACTERISTICSW)(LPCWSTR pszTaskName, LPDWORD pTaskIndex);
    typedef BOOL(WINAPI *PFN_AVREVERTMMTHREADCHARACTERISTICS)(HANDLE hTask);
    typedef BOOL(WINAPI *PFN_AVSETMMTHREADPRIORITY)(HANDLE hTask, int priority);

public:
    DWM_MMTASK *m_pTask;                                            // +0x00 a heap copy, or NULL
    HMODULE m_hAvrt;                                                // +0x08
    PFN_AVSETMMTHREADCHARACTERISTICSW m_pfnSetCharacteristics;      // +0x10
    PFN_AVREVERTMMTHREADCHARACTERISTICS m_pfnRevert;                // +0x18
    PFN_AVSETMMTHREADPRIORITY m_pfnSetPriority;                     // +0x20
};
static_assert(sizeof(CMmcssTask) == 0x28, "CMmcssTask layout");
