// docs/Partition.md.

#include "Partition.h"

volatile LONG g_PartitionManagerLogIndex;   // 0x7FF4E189044
DWORD g_PartitionManagerLog[1024];          // 0x7FF4E18B5E0

// 0x7FF4E0B113C PartitionManagerLog (sub_7FF4E0B113C in the export)
// The kinds seen: 0x10000000/0x20000000 manager created/destroyed, 0x30000000 scheduler type, 0x40000000/0x50000000
// flags cleared/set, 0x60000000 the new state, 0x70000000/0x80000000 linked/unlinked, 0x90000000 batch queued,
// 0xB0000000/0xC0000000 queue empty/taken, 0xD0000000 batch submitted, 0xE0000000 compose, 0xF0000000 batch processed.
void PartitionManagerLog(DWORD kind, DWORD value)
{
    LONG index;
    LONG next;
    do
    {
        index = g_PartitionManagerLogIndex;
        next = (index + 1) & 0x3FF;
    } while (InterlockedCompareExchange(&g_PartitionManagerLogIndex, next, index) != index);
    g_PartitionManagerLog[next] = kind | (value & 0x0FFFFFFF);
}

// 0x7FF4E0B1128 Partition::ClearStateFlags
void Partition::ClearStateFlags(DWORD flags)
{
    m_state &= ~flags;
    PartitionManagerLog(0x40000000, flags);
}

// 0x7FF4E0B1260 Partition::SetStateFlags
void Partition::SetStateFlags(DWORD flags)
{
    m_state |= flags;
    PartitionManagerLog(0x50000000, flags);
}
