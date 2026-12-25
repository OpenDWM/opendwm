#pragma once

// docs/CMilScheduleManager.md: the timer queue of a composition (CComposition +0x98). A record notifies its resource
// once its deadline (GetTickCount ms) has passed; Tick runs once per frame. Nothing in this binary inserts records:
// the visuals and render data only unschedule theirs.

#include "WPF.h"

class CMilSlaveResource;

struct CMilScheduleRecord
{
    CMilSlaveResource *pResource;           // +0x00 notified when due
    CMilScheduleRecord *pNext;              // +0x08
    CMilScheduleRecord **ppPrevNext;        // +0x10 the pointer that points at this record
    CMilScheduleRecord **ppOwner;           // +0x18 the owner's field (e.g. CMilVisual +0x30), cleared on unlink
    DWORD deadline;                         // +0x20 GetTickCount ms
};
static_assert(sizeof(CMilScheduleRecord) == 0x28, "CMilScheduleRecord layout");

class CMilScheduleManager
{
public:
    CMilScheduleManager();
    ~CMilScheduleManager();

    void Tick();
    DWORD GetNextActivityTimeout();
    void Unschedule(CMilScheduleRecord **ppRecord);

private:
    static void Unlink(CMilScheduleRecord *pRecord)
    {
        *pRecord->ppOwner = nullptr;
        *pRecord->ppPrevNext = pRecord->pNext;
        if (pRecord->pNext)
            pRecord->pNext->ppPrevNext = pRecord->ppPrevNext;
    }

public:
    CMilScheduleRecord *m_pHead;            // +0x00
    CMilScheduleRecord *m_pFree;            // +0x08 unlinked records, freed by the next Tick
    DWORD m_now;                            // +0x10 GetTickCount at the last Tick
    DWORD m_nextDeadline;                   // +0x14
};
static_assert(sizeof(CMilScheduleManager) == 0x18, "CMilScheduleManager layout");
