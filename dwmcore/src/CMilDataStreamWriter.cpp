// docs/CMilDataStreamWriter.md

#include "CMilDataStreamWriter.h"
#include "Instrumentation.h"

static const HRESULT c_hrOverflow = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);

// 0x7FF4E0DA620 CMilDataStreamWriter::CMilDataStreamWriter
CMilDataStreamWriter::CMilDataStreamWriter()
{
    Initialize();
}

// 0x7FF4E0DA9F8 CMilDataStreamWriter::~CMilDataStreamWriter
CMilDataStreamWriter::~CMilDataStreamWriter()
{
    FreeResources();
}

// 0x7FF4E0D9D8C CMilDataStreamWriter::Initialize
void CMilDataStreamWriter::Initialize()
{
    m_blocks.Blink = &m_blocks;
    m_blocks.Flink = &m_blocks;
    m_pCurrent = nullptr;
    m_cbAllocated = 0;
    m_cbWritten = 0;
    m_pItemSize = nullptr;
    m_cbItem = 0;
}

// 0x7FF4E0DA4E0 CMilDataStreamWriter::Initialize
// Allocates the first block (cbInitial rounded up to 4) when cbInitial is not 0.
HRESULT CMilDataStreamWriter::Initialize(UINT cbInitial)
{
    HRESULT hr = S_OK;
    if (cbInitial)
    {
        UINT cbRounded = (cbInitial + 3) & ~3u;
        if (cbRounded < cbInitial)
            IFCFAIL(c_hrOverflow, 322);
        IFC(AllocateNewBlock(cbRounded), 324);
    }
Cleanup:
    return hr;
}

// 0x7FF4E0DA530 CMilDataStreamWriter::AllocateNewBlock
// The previous current block goes to the tail of the list; the new one becomes current.
HRESULT CMilDataStreamWriter::AllocateNewBlock(UINT cb)
{
    HRESULT hr = S_OK;
    MilDataBlock *pBlock = nullptr;

    UINT cbBlock = cb + c_cbMilDataBlockHeader;
    if (cbBlock < cb)
        IFCFAIL(c_hrOverflow, 497);

    pBlock = static_cast<MilDataBlock *>(AllocHeap(cbBlock));
    if (!pBlock)
        IFCFAIL(E_OUTOFMEMORY, 501);

    pBlock->cbUsed = 0;
    pBlock->cbCapacity = cb;
    if (m_cbAllocated + cbBlock < m_cbAllocated)
    {
        m_cbAllocated = 0xFFFFFFFF;
        IFCFAIL(c_hrOverflow, 506);
    }
    m_cbAllocated += cbBlock;

    LinkCurrentBlock();
    m_pCurrent = pBlock;
    pBlock = nullptr;

Cleanup:
    GpFree(pBlock);
    return hr;
}

// 0x7FF4E0DA638 CMilDataStreamWriter::BeginItem
// Opens an item: writes its size DWORD (filled in by EndItem). The caller has made room (EnsureItem).
HRESULT CMilDataStreamWriter::BeginItem()
{
    HRESULT hr = S_OK;

    if (m_pItemSize || m_cbItem || m_pCurrent->cbCapacity - m_pCurrent->cbUsed < 4)
        IFCFAIL(E_UNEXPECTED, 118);

    m_pItemSize = reinterpret_cast<UINT *>(FreePosition());
    *m_pItemSize = 0;
    m_cbItem = 4;
    IFC(IncreaseWrittenByteCount(4), 135);

Cleanup:
    return hr;
}

// 0x7FF4E0DA358 CMilDataStreamWriter::AddItemData
HRESULT CMilDataStreamWriter::AddItemData(const void *pv, UINT cb)
{
    HRESULT hr = S_OK;

    if ((!m_pItemSize && !m_cbItem) || m_pCurrent->cbCapacity - m_pCurrent->cbUsed < cb)
        IFCFAIL(E_UNEXPECTED, 163);

    if (cb)
    {
        memcpy(FreePosition(), pv, cb);
        IFC(IncreaseWrittenByteCount(cb), 175);
        m_cbItem += cb;
    }

Cleanup:
    return hr;
}

// 0x7FF4E0DA3D0 CMilDataStreamWriter::EndItem
// Pads the item to 4 bytes and writes its size.
HRESULT CMilDataStreamWriter::EndItem()
{
    HRESULT hr = S_OK;

    if (!m_pItemSize && !m_cbItem)
        IFCFAIL(E_UNEXPECTED, 204);

    {
        UINT cbItem = m_cbItem;
        UINT cbPadded = (cbItem + 3) & ~3u;
        if (cbPadded < cbItem)
            IFCFAIL(c_hrOverflow, 224);
        m_cbItem = cbPadded;

        IFC(IncreaseWrittenByteCount(m_cbItem - cbItem), 228);
    }

    *m_pItemSize = m_cbItem;
    m_pItemSize = nullptr;
    m_cbItem = 0;

Cleanup:
    return hr;
}

// 0x7FF4E0DA6A0 CMilDataStreamWriter::IncreaseWrittenByteCount
HRESULT CMilDataStreamWriter::IncreaseWrittenByteCount(UINT cb)
{
    HRESULT hr = S_OK;

    UINT cbUsed = m_pCurrent->cbUsed;
    if (cbUsed + cb < cbUsed)
    {
        m_pCurrent->cbUsed = 0xFFFFFFFF;
        IFCFAIL(c_hrOverflow, 541);
    }
    m_pCurrent->cbUsed = cbUsed + cb;

    if (m_cbWritten + cb < m_cbWritten)
    {
        m_cbWritten = 0xFFFFFFFF;
        IFCFAIL(c_hrOverflow, 542);
    }
    m_cbWritten += cb;

Cleanup:
    return hr;
}

// 0x7FF4E0DA700 CMilDataStreamWriter::EnsureItem
// Room for an item of cb payload bytes (plus its size DWORD).
HRESULT CMilDataStreamWriter::EnsureItem(UINT cb)
{
    HRESULT hr = S_OK;
    if (cb + 4 < cb)
        IFCFAIL(c_hrOverflow, 345);
    IFC(EnsureSize(cb + 4), 347);
Cleanup:
    return hr;
}

// 0x7FF4E0DA740 CMilDataStreamWriter::EnsureSize
// Makes room for cb bytes (rounded up to 4) in the current block. A new block holds cb plus the bytes allocated so far
// (at most 64 KB more), so blocks grow with the batch; an empty current block is freed first.
HRESULT CMilDataStreamWriter::EnsureSize(UINT cb)
{
    HRESULT hr = S_OK;

    UINT cbRounded = (cb + 3) & ~3u;
    if (cbRounded < cb)
        IFCFAIL(c_hrOverflow, 369);

    if (!m_pCurrent || m_pCurrent->cbCapacity - m_pCurrent->cbUsed < cbRounded)
    {
        UINT cbExtra = m_cbAllocated < 0x10000 ? m_cbAllocated : 0x10000;
        if (m_pCurrent && m_pCurrent->cbUsed == 0)
        {
            GpFree(m_pCurrent);
            m_pCurrent = nullptr;
        }

        UINT cbBlock = cbExtra + cbRounded;
        if (cbBlock < cbRounded)
            IFCFAIL(c_hrOverflow, 443);
        IFC(AllocateNewBlock(cbBlock), 445);
    }

Cleanup:
    return hr;
}

// 0x7FF4E0DEBB0 CMilDataStreamWriter::AddBlockData
// Appends raw bytes (already framed items, CConnectionContext::SendDataToChannel) outside an item.
HRESULT CMilDataStreamWriter::AddBlockData(const void *pv, UINT cb)
{
    HRESULT hr = S_OK;

    if (m_pItemSize || m_cbItem)
        IFCFAIL(E_UNEXPECTED, 290);

    if (cb)
    {
        IFC(EnsureSize(cb), 295);
        memcpy(FreePosition(), pv, cb);
        IFC(IncreaseWrittenByteCount(cb), 299);
    }

Cleanup:
    return hr;
}

// 0x7FF4E15422C CMilDataStreamWriter::BeginAddEndItem
// EndItem runs even when BeginItem or AddItemData failed; the first failure is returned.
HRESULT CMilDataStreamWriter::BeginAddEndItem(const void *pv, UINT cb)
{
    HRESULT hr = BeginItem();
    if (SUCCEEDED(hr))
    {
        hr = AddItemData(pv, cb);
        if (FAILED(hr))
            DoStackCapture(hr, 265);
    }
    else
    {
        DoStackCapture(hr, 264);
    }

    HRESULT hrEnd = EndItem();
    if (FAILED(hrEnd))
        DoStackCapture(hrEnd, 268);

    if (SUCCEEDED(hr) && FAILED(hrEnd))
        return hrEnd;
    return hr;
}

// 0x7FF4E0DBC90 CMilDataStreamWriter::Reset
void CMilDataStreamWriter::Reset()
{
    FreeResources();
    Initialize();
}

// 0x7FF4E0DAA00 CMilDataStreamWriter::FreeResources
void CMilDataStreamWriter::FreeResources()
{
    while (m_blocks.Flink != &m_blocks)
    {
        LIST_ENTRY *pEntry = m_blocks.Flink;
        m_blocks.Flink = pEntry->Flink;
        pEntry->Flink->Blink = &m_blocks;
        GpFree(pEntry);
    }
    GpFree(m_pCurrent);
}
