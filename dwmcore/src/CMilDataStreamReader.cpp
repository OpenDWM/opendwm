// docs/CMilDataStreamReader.md, CMilDataBlockReader.md

#include "CMilDataStreamReader.h"
#include "CMilDataStreamWriter.h"


// 0x7FF4E0B54C0 CMilDataStreamReader::GetFirstItemSafe
HRESULT CMilDataStreamReader::GetFirstItemSafe(UINT *pOpcode, void **ppCommand, UINT *pcbCommand)
{
    m_pbCursor = m_pbBegin;
    return GetNextItemSafe(pOpcode, ppCommand, pcbCommand);
}

// 0x7FF4E0B54D0 CMilDataStreamReader::GetNextItemSafe
// An item is valid when its size is at least 8, a multiple of 4 and within the block. The command is the item after
// its size DWORD; its first DWORD is the opcode.
HRESULT CMilDataStreamReader::GetNextItemSafe(UINT *pOpcode, void **ppCommand, UINT *pcbCommand)
{
    SIZE_T cbLeft = m_pbBegin + m_cb - m_pbCursor;
    if (cbLeft == 0)
    {
        *ppCommand = nullptr;
        *pcbCommand = 0;
        return S_FALSE;
    }

    if (cbLeft >= 8)
    {
        const UINT *pItem = reinterpret_cast<const UINT *>(m_pbCursor);
        UINT cbItem = pItem[0];
        if (cbItem >= 8 && (cbItem & 3) == 0 && cbItem <= cbLeft)
        {
            *ppCommand = const_cast<UINT *>(pItem + 1);
            *pOpcode = pItem[1];
            *pcbCommand = cbItem - 4;
            m_pbCursor += cbItem;
            return S_OK;
        }
    }
    return E_FAIL;
}

// 0x7FF4E0B5460 CMilDataBlockReader::CMilDataBlockReader
CMilDataBlockReader::CMilDataBlockReader(LIST_ENTRY *pBlocks)
{
    m_pCurrent = nullptr;
    m_pHead = pBlocks;
}

void CMilDataBlockReader::OpenBlock(LIST_ENTRY *pBlock)
{
    m_pCurrent = pBlock;
    MilDataBlock *pData = CONTAINING_RECORD(pBlock, MilDataBlock, link);
    m_reader.Initialize(pData->data, pData->cbUsed);
}

// 0x7FF4E0B5474 CMilDataBlockReader::GetFirstItemSafe
// S_FALSE for an empty batch; E_FAIL when the first block is empty but more follow.
HRESULT CMilDataBlockReader::GetFirstItemSafe(UINT *pOpcode, void **ppCommand, UINT *pcbCommand)
{
    if (m_pHead == m_pHead->Flink)
        return S_FALSE;

    OpenBlock(m_pHead->Flink);
    HRESULT hr = m_reader.GetFirstItemSafe(pOpcode, ppCommand, pcbCommand);
    if (hr == S_FALSE && m_pCurrent->Flink != m_pHead)
        return E_FAIL;
    return hr;
}

// 0x7FF4E0B5550 CMilDataBlockReader::GetNextItemSafe
// Moves to the next block at the end of one; E_FAIL when that block is empty but more follow.
HRESULT CMilDataBlockReader::GetNextItemSafe(UINT *pOpcode, void **ppCommand, UINT *pcbCommand)
{
    HRESULT hr = m_reader.GetNextItemSafe(pOpcode, ppCommand, pcbCommand);
    if (hr == S_FALSE && m_pCurrent->Flink != m_pHead)
    {
        OpenBlock(m_pCurrent->Flink);
        hr = m_reader.GetNextItemSafe(pOpcode, ppCommand, pcbCommand);
        if (hr == S_FALSE && m_pCurrent->Flink != m_pHead)
            return E_FAIL;
    }
    return hr;
}
