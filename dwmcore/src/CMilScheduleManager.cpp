// docs/CMilScheduleManager.md

#include "CMilScheduleManager.h"
#include "CMilSlaveResource.h"

// 0x7FF4E0FFFC8 CMilScheduleManager::CMilScheduleManager
CMilScheduleManager::CMilScheduleManager()
{
    m_nextDeadline = 0xFFFFFFFF;
    m_pHead = nullptr;
    m_pFree = nullptr;
    m_now = 0;
}

// 0x7FF4E119BFC CMilScheduleManager::~CMilScheduleManager
CMilScheduleManager::~CMilScheduleManager()
{
    while (m_pHead)
    {
        CMilScheduleRecord *pRecord = m_pHead;
        Unlink(pRecord);
        WPF::g_pProcessHeap->Free(pRecord);
    }
    while (m_pFree)
    {
        CMilScheduleRecord *pRecord = m_pFree;
        m_pFree = pRecord->pNext;
        WPF::g_pProcessHeap->Free(pRecord);
    }
}

// 0x7FF4E0C1690 CMilScheduleManager::GetNextActivityTimeout
DWORD CMilScheduleManager::GetNextActivityTimeout()
{
    return m_nextDeadline - m_now;
}

// 0x7FF4E0C1998 CMilScheduleManager::Tick
// Frees the records unscheduled since the last tick, notifies the due ones (and retires them) and finds the earliest
// deadline left (now - 1, the farthest, when there is none).
void CMilScheduleManager::Tick()
{
    DWORD now = GetTickCount();
    m_now = now;
    m_nextDeadline = now - 1;

    while (m_pFree)
    {
        CMilScheduleRecord *pRecord = m_pFree;
        m_pFree = pRecord->pNext;
        WPF::g_pProcessHeap->Free(pRecord);
    }

    for (CMilScheduleRecord *pRecord = m_pHead; pRecord;)
    {
        CMilScheduleRecord *pNext = pRecord->pNext;
        if (static_cast<int>(pRecord->deadline - m_now) > 0)
        {
            if (pRecord->deadline - m_now < m_nextDeadline - m_now)
                m_nextDeadline = pRecord->deadline;
        }
        else
        {
            pRecord->pResource->NotifyOnChanged(NotificationEventArgs::None);
            Unlink(pRecord);
            pRecord->pNext = m_pFree;
            m_pFree = pRecord;
        }
        pRecord = pNext;
    }
}

// 0x7FF4E148D20 CMilScheduleManager::Unschedule
// The record goes to the free list (the owner's field is cleared by the unlink).
void CMilScheduleManager::Unschedule(CMilScheduleRecord **ppRecord)
{
    CMilScheduleRecord *pRecord = *ppRecord;
    if (pRecord)
    {
        Unlink(pRecord);
        pRecord->pNext = m_pFree;
        m_pFree = pRecord;
    }
}
