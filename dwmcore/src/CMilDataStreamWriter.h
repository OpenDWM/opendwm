#pragma once

// docs/CMilDataStreamWriter.md: writes the item stream of a command batch into a chain of heap blocks. An item is
// {DWORD itemSize; payload}, itemSize counting itself and the padding to 4 bytes. The current block is not in the list
// until the next block is allocated (or CTransportCmdPacker::PackBatch / the readers' owner links it).

#include "WPF.h"

// One block: a LIST_ENTRY, the capacity and the used bytes, then the data (allocated as capacity + 28 bytes).
struct MilDataBlock
{
    LIST_ENTRY link;        // +0x00
    UINT cbCapacity;        // +0x10
    UINT cbUsed;            // +0x14
    BYTE data[4];           // +0x18
};
static_assert(offsetof(MilDataBlock, data) == 0x18, "MilDataBlock layout");
const UINT c_cbMilDataBlockHeader = 28;

class CMilDataStreamWriter
{
public:
    CMilDataStreamWriter();
    ~CMilDataStreamWriter();

    HRESULT Initialize(UINT cbInitial);
    HRESULT BeginItem();
    HRESULT AddItemData(const void *pv, UINT cb);
    HRESULT EndItem();
    HRESULT EnsureItem(UINT cb);
    HRESULT AddBlockData(const void *pv, UINT cb);
    HRESULT BeginAddEndItem(const void *pv, UINT cb);
    void Reset();

    // Links the current block at the tail of the list (inlined in CTransportCmdPacker::PackBatch).
    void LinkCurrentBlock()
    {
        if (m_pCurrent)
        {
            InsertTailList(&m_blocks, &m_pCurrent->link);
            m_pCurrent = nullptr;
        }
    }

    LIST_ENTRY *GetBlockList() { return &m_blocks; }
    UINT GetWrittenByteCount() const { return m_cbWritten; }

protected:
    void Initialize();
    HRESULT AllocateNewBlock(UINT cb);
    HRESULT IncreaseWrittenByteCount(UINT cb);
    HRESULT EnsureSize(UINT cb);
    void FreeResources();

    static void InsertTailList(LIST_ENTRY *pHead, LIST_ENTRY *pEntry)
    {
        LIST_ENTRY *pBlink = pHead->Blink;
        pEntry->Flink = pHead;
        pEntry->Blink = pBlink;
        pBlink->Flink = pEntry;
        pHead->Blink = pEntry;
    }

    BYTE *FreePosition() const { return m_pCurrent->data + m_pCurrent->cbUsed; }

public:
    LIST_ENTRY m_blocks;            // +0x00 the completed blocks
    MilDataBlock *m_pCurrent;       // +0x10 the block being written
    UINT m_cbAllocated;             // +0x18 all blocks, headers included
    UINT m_cbWritten;               // +0x1C
    UINT *m_pItemSize;              // +0x20 the open item's size DWORD
    UINT m_cbItem;                  // +0x28 the open item's bytes (4 for the size DWORD at first)
};
static_assert(offsetof(CMilDataStreamWriter, m_pCurrent) == 0x10, "CMilDataStreamWriter layout");
static_assert(offsetof(CMilDataStreamWriter, m_cbAllocated) == 0x18, "CMilDataStreamWriter layout");
static_assert(offsetof(CMilDataStreamWriter, m_pItemSize) == 0x20, "CMilDataStreamWriter layout");
static_assert(offsetof(CMilDataStreamWriter, m_cbItem) == 0x28, "CMilDataStreamWriter layout");
static_assert(sizeof(CMilDataStreamWriter) == 0x30, "CMilDataStreamWriter layout");
