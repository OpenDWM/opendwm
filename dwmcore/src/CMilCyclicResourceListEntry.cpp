// docs/CMilCyclicResourceListEntry.md

#include "CMilCyclicResourceListEntry.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E0DEA90 CMilCyclicResourceListEntry::CMilCyclicResourceListEntry
// Inserts the entry at the head of the table's list.
CMilCyclicResourceListEntry::CMilCyclicResourceListEntry(CMilSlaveHandleTable *pTable)
{
    LIST_ENTRY *pHead = pTable->GetCyclicResourceList();
    LIST_ENTRY *pFirst = pHead->Flink;
    m_link.Blink = pHead;
    m_link.Flink = pFirst;
    pFirst->Blink = &m_link;
    pHead->Flink = &m_link;
}

// 0x7FF4E0DE9C4 CMilCyclicResourceListEntry::~CMilCyclicResourceListEntry
// Unlinks the entry (a self-linked entry stays as it is).
CMilCyclicResourceListEntry::~CMilCyclicResourceListEntry()
{
    LIST_ENTRY *pBlink = m_link.Blink;
    LIST_ENTRY *pFlink = m_link.Flink;
    pBlink->Flink = pFlink;
    pFlink->Blink = pBlink;
}
