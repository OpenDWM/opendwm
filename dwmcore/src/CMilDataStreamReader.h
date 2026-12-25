#pragma once

// docs/CMilDataStreamReader.md and CMilDataBlockReader.md: walk the items written by CMilDataStreamWriter. The stream
// reader validates each item of one block; the block reader walks the blocks of a batch. Both return S_OK with an
// item, S_FALSE (1) at the end, a failure for a malformed stream.

#include "dwmcore.h"

class CMilDataStreamReader
{
public:
    void Initialize(const BYTE *pbBegin, UINT cb)
    {
        m_pbBegin = pbBegin;
        m_pbCursor = pbBegin;
        m_cb = cb;
    }

    HRESULT GetFirstItemSafe(UINT *pOpcode, void **ppCommand, UINT *pcbCommand);
    HRESULT GetNextItemSafe(UINT *pOpcode, void **ppCommand, UINT *pcbCommand);

private:
    const BYTE *m_pbBegin;      // +0x00
    const BYTE *m_pbCursor;     // +0x08 the next item
    UINT m_cb;                  // +0x10 the block's bytes
};
static_assert(sizeof(CMilDataStreamReader) == 0x18, "CMilDataStreamReader layout");

class CMilDataBlockReader
{
public:
    explicit CMilDataBlockReader(LIST_ENTRY *pBlocks);

    HRESULT GetFirstItemSafe(UINT *pOpcode, void **ppCommand, UINT *pcbCommand);
    HRESULT GetNextItemSafe(UINT *pOpcode, void **ppCommand, UINT *pcbCommand);

private:
    void OpenBlock(LIST_ENTRY *pBlock);

    LIST_ENTRY *m_pHead;                // +0x00
    LIST_ENTRY *m_pCurrent;             // +0x08 the block being read
    CMilDataStreamReader m_reader;      // +0x10
};
static_assert(sizeof(CMilDataBlockReader) == 0x28, "CMilDataBlockReader layout");
