#pragma once

// docs/CMrowReader.md, CMrowWriter.md, CLocalMrowWriter.md: the "multiple readers, one writer" two-row buffer that
// publishes a structure without locks (d:\w7rtm\windows\dwm\common\shared\mrow.h). The rows live in a reference-counted
// CDataWrapper; Read is the row readers use, Pending the row the writer finished last (NoData: none). A reader counts
// itself in m_cReaders; the only reader can upgrade to the write lock (0x80000000) and promote Pending to Read.
//
// Instances: CMrowReader<_DWM_TIMING_INFO_EX> (the composition timing; dwmredir reads it through the vtable from
// MilCompositionEngine_GetFeedbackReader: +0x00 delete, +0x08 GetReadPointer, +0x10 ReleaseReadPointer, a contract) and
// CMrowReader<SharedBufferDataFlipChain> (layer 10). The writer is a CLocalMrowWriter (CMrowWriter::UpdateData is not
// virtual); the writer and its readers share the CDataWrapper.

#include "CMILRefCountBase.h"
#include "Instrumentation.h"

// How a row is copied into the buffer (_DWM_TIMING_INFO_EX: memcpy; SharedBufferDataFlipChain: its Copy, layer 10).
template <typename T>
struct MrowRowTraits
{
    static HRESULT Copy(T *pDst, const T *pSrc)
    {
        memcpy(pDst, pSrc, sizeof(T));
        return S_OK;
    }
};

template <typename T>
class CMrowReader
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static const WORD NoData = 0xFFFF;
    static const LONG WriteLock = (LONG)0x80000000;

    // The shared rows (CMrowReader<T>::CDataWrapper::`vftable').
    class CDataWrapper : public CMILRefCountBase
    {
    public:
        CDataWrapper() { AddRef(); }
        ~CDataWrapper() override {}

        UINT64 m_cbData;            // +0x10 sizeof(the two rows)
        volatile WORD m_read;       // +0x18 \ one DWORD for the CASs
        volatile WORD m_pending;    // +0x1A /
        volatile LONG m_cReaders;   // +0x1C readers holding a row, or WriteLock
        T m_rows[2];                // +0x20

        volatile LONG *Indices() { return reinterpret_cast<volatile LONG *>(const_cast<WORD *>(&m_read)); }
    };
    static_assert(offsetof(CDataWrapper, m_read) == 0x18, "CDataWrapper layout");
    static_assert(offsetof(CDataWrapper, m_cReaders) == 0x1C, "CDataWrapper layout");
    static_assert(offsetof(CDataWrapper, m_rows) == 0x20, "CDataWrapper layout");

    CMrowReader() : m_pData(nullptr) {}

    // Vtable (CMrowReader<_DWM_TIMING_INFO_EX>::`vftable' 0x7FF4E17E918).
    virtual ~CMrowReader();                                             // +0x00
    virtual HRESULT GetReadPointer(int fWait, const T **ppData);        // +0x08
    virtual HRESULT ReleaseReadPointer(const T *pData);                 // +0x10
protected:
    virtual HRESULT GetReadPointerInternal(int fWait, const T **ppData);  // +0x18
    virtual BOOL UpdateReadPointer();                                   // +0x20
    virtual BOOL UpgradeToWriteLock();                                  // +0x28

public:
    // 0x7FF4E0E07C0 CMrowReader<SharedBufferDataFlipChain>::IsUpdatePending (both instances: folded)
    BOOL IsUpdatePending() const { return m_pData->m_pending != NoData; }

protected:
    BOOL ReleaseWriteLock();

public:
    CDataWrapper *m_pData;          // +0x08 a reference
};

template <typename T>
class CMrowWriter : public CMrowReader<T>
{
public:
    HRESULT UpdateData(T *pData);
};

template <typename T>
class CLocalMrowWriter : public CMrowWriter<T>
{
public:
    static HRESULT Create(T *pInitial, CLocalMrowWriter **ppWriter);

    // Vtable (CLocalMrowWriter<_DWM_TIMING_INFO_EX>::`vftable' 0x7FF4E17E948): the reader's, then GetReader.
    virtual HRESULT GetReader(CMrowReader<T> **ppReader);               // +0x30
};

// 0x7FF4E119264 CLocalMrowWriter<_DWM_TIMING_INFO_EX>::`vector deleting destructor' (the reader's destructor, folded)
// 0x7FF4E1145A4 CLocalMrowWriter<SharedBufferDataFlipChain>::`scalar deleting destructor'
template <typename T>
CMrowReader<T>::~CMrowReader()
{
    if (m_pData)
    {
        m_pData->Release();
        m_pData = nullptr;
    }
}

// 0x7FF4E0E0748 CMrowReader<SharedBufferDataFlipChain>::GetReadPointer (both instances: folded)
// Takes the Read row; when the writer has published a newer one and this is the only reader, promotes it and takes
// that instead.
template <typename T>
HRESULT CMrowReader<T>::GetReadPointer(int fWait, const T **ppData)
{
    static const HRESULT s_rgIgnore[] = { MILERR_MROW_READLOCK_FAILED };
    const T *pData = nullptr;
    HRESULT hr = GetReadPointerInternal(fWait, &pData);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgIgnore, ARRAYSIZE(s_rgIgnore), hr, 139);
    }
    else if (pData && UpdateReadPointer())
    {
        hr = GetReadPointerInternal(fWait, &pData);
        if (FAILED(hr))
            MilInstrumentationCheckHR(MILINSTRUMENTATION_STACKCAPTURE, s_rgIgnore, ARRAYSIZE(s_rgIgnore), hr, 146);
    }
    *ppData = pData;
    return hr;
}

// 0x7FF4E0E5D64 CMrowReader<_DWM_TIMING_INFO_EX>::ReleaseReadPointer
// 0x7FF4E113510 CMrowReader<SharedBufferDataFlipChain>::ReleaseReadPointer
template <typename T>
HRESULT CMrowReader<T>::ReleaseReadPointer(const T *pData)
{
    if (!m_pData)
        return TraceHR(WINCODEC_ERR_NOTINITIALIZED, 259);
    if (!pData)
        return TraceHR(E_INVALIDARG, 244);
    if (pData == &m_pData->m_rows[m_pData->m_read])
    {
        InterlockedAdd(&m_pData->m_cReaders, -1);
        m_pData->Release();
    }
    return S_OK;
}

// 0x7FF4E0E5DBC CMrowReader<_DWM_TIMING_INFO_EX>::GetReadPointerInternal
// 0x7FF4E113564 CMrowReader<SharedBufferDataFlipChain>::GetReadPointerInternal
// A read lock is a reader count; it fails while a reader holds the write lock (with fWait: retried).
template <typename T>
HRESULT CMrowReader<T>::GetReadPointerInternal(int fWait, const T **ppData)
{
    if (!m_pData)
        return TraceHR(WINCODEC_ERR_NOTINITIALIZED, 180);
    if (!ppData)
        return TraceHR(E_INVALIDARG, 183);

    const T *pData = nullptr;
    for (;;)
    {
        CDataWrapper *pWrapper = m_pData;
        LONG cReaders = pWrapper->m_cReaders;
        if (cReaders >= 0 && cReaders + 1 >= 0 &&
            InterlockedCompareExchange(&pWrapper->m_cReaders, cReaders + 1, cReaders) == cReaders)
        {
            pData = &pWrapper->m_rows[pWrapper->m_read];
        }
        if (!fWait || pData)
            break;
        Sleep(0);
    }
    if (!pData)
        return TraceHR(MILERR_MROW_READLOCK_FAILED, 220);
    m_pData->AddRef();
    *ppData = pData;
    return S_OK;
}

// 0x7FF4E0E0718 CMrowReader<_DWM_TIMING_INFO_EX>::UpdateReadPointer (both instances: folded)
// With the write lock (this reader holds the only read lock), Pending becomes Read. The read lock is given up.
template <typename T>
BOOL CMrowReader<T>::UpdateReadPointer()
{
    BOOL fUpdated = FALSE;
    if (IsUpdatePending())
    {
        fUpdated = UpgradeToWriteLock();
        if (fUpdated)
        {
            CDataWrapper *pWrapper = m_pData;
            LONG indices = *pWrapper->Indices();
            if (HIWORD(indices) != NoData)
                InterlockedCompareExchange(pWrapper->Indices(), (LONG)MAKELONG(HIWORD(indices), NoData), indices);
            ReleaseWriteLock();
        }
    }
    return fUpdated;
}

// 0x7FF4E0E08A0 CMrowReader<SharedBufferDataFlipChain>::UpgradeToWriteLock (both instances: folded)
template <typename T>
BOOL CMrowReader<T>::UpgradeToWriteLock()
{
    return InterlockedCompareExchange(&m_pData->m_cReaders, WriteLock, 1) == 1;
}

// 0x7FF4E0E0844 CMrowReader<SharedBufferDataFlipChain>::ReleaseWriteLock (both instances: folded)
// Also drops the reference of the read lock the upgrade replaced.
template <typename T>
BOOL CMrowReader<T>::ReleaseWriteLock()
{
    BOOL fReleased = InterlockedCompareExchange(&m_pData->m_cReaders, 0, WriteLock) == WriteLock;
    if (fReleased)
        m_pData->Release();
    return fReleased;
}

// 0x7FF4E0C6954 CMrowWriter<_DWM_TIMING_INFO_EX>::UpdateData
// 0x7FF4E112E38 CMrowWriter<SharedBufferDataFlipChain>::UpdateData
// Withdraws an unread Pending row (unless a reader promoted it meanwhile), writes the row that is not Read and publishes
// it as Pending.
template <typename T>
HRESULT CMrowWriter<T>::UpdateData(T *pData)
{
    typedef typename CMrowReader<T>::CDataWrapper CDataWrapper;
    CDataWrapper *pWrapper = this->m_pData;
    if (!pWrapper)
        return TraceHR(WINCODEC_ERR_NOTINITIALIZED, 426);

    LONG original = *pWrapper->Indices();
    if (HIWORD(original) != CMrowReader<T>::NoData)
    {
        LONG withdrawn = MAKELONG(LOWORD(original), CMrowReader<T>::NoData);
        if (InterlockedCompareExchange(pWrapper->Indices(), withdrawn, original) == original)
        {
            if (pWrapper->m_read != LOWORD(original))
                AssertW(nullptr, L"pData->m_Indices.Read == indicesOriginal.Read", L"CMrowWriter<T>::UpdateData",
                        L"d:\\w7rtm\\windows\\dwm\\common\\shared\\mrow.h", 0x1C0);
        }
        else if (pWrapper->m_read != HIWORD(original))
        {
            AssertW(nullptr, L"pData->m_Indices.Read == indicesOriginal.Pending", L"CMrowWriter<T>::UpdateData",
                    L"d:\\w7rtm\\windows\\dwm\\common\\shared\\mrow.h", 0x1C5);
        }
    }
    if (pWrapper->m_pending != CMrowReader<T>::NoData)
        AssertW(nullptr, L"pData->m_Indices.Pending == NoData", L"CMrowWriter<T>::UpdateData",
                L"d:\\w7rtm\\windows\\dwm\\common\\shared\\mrow.h", 0x1C9);

    LONG indices = *pWrapper->Indices();
    WORD target = LOWORD(indices) == 0 ? 1 : 0;
    HRESULT hr = MrowRowTraits<T>::Copy(&pWrapper->m_rows[target], pData);
    if (FAILED(hr))
        return TraceHR(hr, 468);
    InterlockedCompareExchange(pWrapper->Indices(), MAKELONG(LOWORD(indices), target), indices);
    return hr;
}

// 0x7FF4E0FB488 CLocalMrowWriter<_DWM_TIMING_INFO_EX>::Create
// 0x7FF4E115738 CLocalMrowWriter<SharedBufferDataFlipChain>::Create (no initial row)
template <typename T>
HRESULT CLocalMrowWriter<T>::Create(T *pInitial, CLocalMrowWriter **ppWriter)
{
    typedef typename CMrowReader<T>::CDataWrapper CDataWrapper;
    CLocalMrowWriter *pWriter = HeapNew<CLocalMrowWriter>();
    if (!pWriter)
        return TraceHR(E_OUTOFMEMORY, 533);

    CDataWrapper *pWrapper = HeapNew<CDataWrapper>();
    pWriter->m_pData = pWrapper;
    if (!pWrapper)
    {
        DoStackCapture(E_OUTOFMEMORY, 537);
        delete pWriter;
        return E_OUTOFMEMORY;
    }
    pWrapper->m_cbData = sizeof(pWrapper->m_rows);
    pWrapper->m_read = 0;
    pWrapper->m_pending = CMrowReader<T>::NoData;
    pWrapper->m_cReaders = 0;
    memset(pWrapper->m_rows, 0, sizeof(pWrapper->m_rows));
    if (pInitial)
        MrowRowTraits<T>::Copy(&pWrapper->m_rows[pWrapper->m_read], pInitial);
    *ppWriter = pWriter;
    return S_OK;
}

// 0x7FF4E0FB268 CLocalMrowWriter<_DWM_TIMING_INFO_EX>::GetReader
// 0x7FF4E114EA0 CLocalMrowWriter<SharedBufferDataFlipChain>::GetReader
// A new reader of the same rows; the caller deletes it through its vtable.
template <typename T>
HRESULT CLocalMrowWriter<T>::GetReader(CMrowReader<T> **ppReader)
{
    if (!ppReader)
        return TraceHR(E_INVALIDARG, 584);
    CMrowReader<T> *pReader = HeapNew<CMrowReader<T>>();
    if (pReader && this->m_pData)
    {
        this->m_pData->AddRef();
        pReader->m_pData = this->m_pData;
    }
    *ppReader = pReader;
    if (!pReader)
        return TraceHR(E_OUTOFMEMORY, 588);
    return S_OK;
}
