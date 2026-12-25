#pragma once

// Globals.md 2.3: the composition engine behind the MilCompositionEngine_* exports (the process's partition manager,
// created by the first user and shut down by the last one, under g_csCompositionEngine), and the scheduler's
// diagnostics helpers.

#include "milcore.h"

template <typename T> class CMrowReader;

extern LONG g_cRefInitialization;      // 0x7FF4E1890D0

HRESULT EnsurePartitionManager(int priority, void *hDxEvent, MilScheduleType::Enum scheduleType);
void ReleasePartitionManager();
HRESULT UpdateSchedulerSettings(int priority, MilScheduleType::Enum scheduleType);
HRESULT GetCompositionEngineFeedbackReader(CMrowReader<_DWM_TIMING_INFO_EX> **ppReader);
HRESULT GetCompositionEngineComposedEventId(UINT *pId);

HRESULT OpenComposedEvent(UINT compositionId, DWORD access, HANDLE *phEvent);
DWORD GetChipSetInfo();
