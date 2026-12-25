#pragma once

// docs/CMrowReader.md, CMrowWriter.md, CLocalMrowWriter.md: the "multiple readers, one writer" two-row buffer that publishes
// a structure without locks (d:\w7rtm\windows\dwm\common\shared\mrow.h). This module writes one kind of row,
// SharedBufferDataDwm, and hands a reader of it to dwmcore's CFlipChain, inside a command. So the reader's vtable up to
// ReleaseReadPointer is a contract with dwmcore, and the reader's code runs on dwmcore's threads. The opposite direction,
// SharedBufferDataFlipChain, is written by dwmcore: dwmredir only calls that reader through its vtable.
//
// Only the one instance: the original has no others. Slots: +0x00 deleting destructor, +0x08 GetReadPointer,
// +0x10 ReleaseReadPointer, +0x18 GetReadPointerInternal, +0x20 UpdateReadPointer, +0x28 UpgradeToWriteLock,
// and +0x30 GetReader on the writer.

#include <stddef.h>
#include <string.h>

#include "CMILRefCountBase.h"
#include "Instrumentation.h"

// What dwmredir publishes to dwmcore's flip chain, which calls it FLIPCHAIN_CLIENT_DATA and reads the first 16 bytes
// (docs/CMrowReader.md). Copied by the three qwords.
struct SharedBufferDataDwm
{
    UINT64 token;       // +0x00 the update count: only its low half moves
    UINT iRead;         // +0x08 the buffer the flip chain shows next (its m_iClientRead)
    UINT iNextWrite;    // +0x0C the buffer the client writes next (its m_iNextWrite)
    UINT64 tokenLast;   // +0x10 the token of the last update; past dwmcore's 16 bytes, but its init writes it
};
static_assert(sizeof(SharedBufferDataDwm) == 24, "SharedBufferDataDwm layout");

template <typename T>
class CMrowReader
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static const WORD NoData = 0xFFFF;
    static const LONG WriteLock = (LONG)0x80000000;

    // The shared rows (CMrowReader<T>::CDataWrapper::`vftable' 0x7FF71997880).
    class CDataWrapper : public CMILRefCountBase
    {
    public:
        CDataWrapper() { AddRef(); }

        // 0x7FF71989C58 CMrowReader<SharedBufferDataDwm>::CDataWrapper::`vector deleting destructor'
        ~CDataWrapper() override {}

        volatile LONG *Indices() { return reinterpret_cast<volatile LONG *>(const_cast<WORD *>(&m_read)); }

        UINT64 m_cbData;            // +0x10 64, the size of the object less the base: nothing reads it
        volatile WORD m_read;       // +0x18 \ one DWORD for the CASs
        volatile WORD m_pending;    // +0x1A /
        volatile LONG m_cReaders;   // +0x1C readers holding a row, or WriteLock
        T m_rows[2];                // +0x20
    };

    CMrowReader() : m_pData(nullptr) {}

    // Vtable CMrowReader<SharedBufferDataDwm>::`vftable' 0x7FF71997BD8.
    virtual ~CMrowReader();                                             // +0x00
    virtual HRESULT GetReadPointer(int fWait, const T **ppData);        // +0x08
    virtual HRESULT ReleaseReadPointer(const T *pData);                 // +0x10
protected:
    virtual HRESULT GetReadPointerInternal(int fWait, const T **ppData);  // +0x18
    virtual BOOL UpdateReadPointer();                                   // +0x20
    virtual BOOL UpgradeToWriteLock();                                  // +0x28

public:
    // 0x7FF71989950 CMrowReader<SharedBufferDataDwm>::IsUpdatePending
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
    // pInitial is ignored: every row starts zeroed.
    static HRESULT Create(T *pInitial, CLocalMrowWriter **ppWriter);

    // Vtable CLocalMrowWriter<SharedBufferDataDwm>::`vftable' 0x7FF71997BA0: the reader's, then GetReader.
    virtual HRESULT GetReader(CMrowReader<T> **ppReader);               // +0x30
};

static_assert(sizeof(CMrowReader<SharedBufferDataDwm>) == 0x10, "CMrowReader layout");
static_assert(sizeof(CLocalMrowWriter<SharedBufferDataDwm>) == 0x10, "CLocalMrowWriter layout");
static_assert(sizeof(CMrowReader<SharedBufferDataDwm>::CDataWrapper) == 0x50, "CDataWrapper layout");
static_assert(offsetof(CMrowReader<SharedBufferDataDwm>::CDataWrapper, m_read) == 0x18, "CDataWrapper layout");
static_assert(offsetof(CMrowReader<SharedBufferDataDwm>::CDataWrapper, m_cReaders) == 0x1C, "CDataWrapper layout");
static_assert(offsetof(CMrowReader<SharedBufferDataDwm>::CDataWrapper, m_rows) == 0x20, "CDataWrapper layout");

// 0x7FF71989C00 CLocalMrowWriter<SharedBufferDataDwm>::`scalar deleting destructor' (both classes' slot 0: folded)
template <typename T>
CMrowReader<T>::~CMrowReader()
{
    if (m_pData)
    {
        m_pData->Release();
        m_pData = nullptr;
    }
}

// 0x7FF719897B4 CMrowReader<SharedBufferDataDwm>::GetReadPointer
// Takes the Read row; when the writer has published a newer one and this is the only reader, promotes it and takes
// that instead.
template <typename T>
HRESULT CMrowReader<T>::GetReadPointer(int fWait, const T **ppData)
{
    static const LONG s_rgIgnore[] = { c_hrMrowReadLockFailed };    // 0x7FF71998DF8
    const T *pData = nullptr;
    HRESULT hr = GetReadPointerInternal(fWait, &pData);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, s_rgIgnore, ARRAYSIZE(s_rgIgnore), hr, 139);
    }
    else if (pData && UpdateReadPointer())
    {
        hr = GetReadPointerInternal(fWait, &pData);
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, s_rgIgnore, ARRAYSIZE(s_rgIgnore), hr, 146);
    }
    *ppData = pData;
    return hr;
}

// 0x7FF71989830 CMrowReader<SharedBufferDataDwm>::ReleaseReadPointer
// A row that is no longer the Read row is ignored.
template <typename T>
HRESULT CMrowReader<T>::ReleaseReadPointer(const T *pData)
{
    if (!m_pData)
        return TraceHR(c_hrNotInitialized, 259);
    if (!pData)
        return TraceHR(E_INVALIDARG, 244);
    if (pData == &m_pData->m_rows[m_pData->m_read])
    {
        InterlockedAdd(&m_pData->m_cReaders, -1);
        m_pData->Release();
    }
    return S_OK;
}

// 0x7FF71989884 CMrowReader<SharedBufferDataDwm>::GetReadPointerInternal
// A read lock is a reader count; it fails while a reader holds the write lock (with fWait: retried).
template <typename T>
HRESULT CMrowReader<T>::GetReadPointerInternal(int fWait, const T **ppData)
{
    if (!m_pData)
        return TraceHR(c_hrNotInitialized, 180);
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
        return TraceHR(c_hrMrowReadLockFailed, 220);
    m_pData->AddRef();
    *ppData = pData;
    return S_OK;
}

// 0x7FF71989920 CMrowReader<SharedBufferDataDwm>::UpdateReadPointer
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

// 0x7FF7198A18C CMrowReader<SharedBufferDataDwm>::UpgradeToWriteLock
template <typename T>
BOOL CMrowReader<T>::UpgradeToWriteLock()
{
    return InterlockedCompareExchange(&m_pData->m_cReaders, WriteLock, 1) == 1;
}

// 0x7FF7198A690 CMrowReader<SharedBufferDataDwm>::ReleaseWriteLock
// Also drops the reference of the read lock the upgrade replaced.
template <typename T>
BOOL CMrowReader<T>::ReleaseWriteLock()
{
    BOOL fReleased = InterlockedCompareExchange(&m_pData->m_cReaders, 0, WriteLock) == WriteLock;
    if (fReleased)
        m_pData->Release();
    return fReleased;
}

// 0x7FF71989F30 CMrowWriter<SharedBufferDataDwm>::UpdateData
// Withdraws an unread Pending row (unless a reader promoted it meanwhile), writes the row that is not Read and publishes
// it as Pending.
template <typename T>
HRESULT CMrowWriter<T>::UpdateData(T *pData)
{
    typedef typename CMrowReader<T>::CDataWrapper CDataWrapper;
    CDataWrapper *pWrapper = this->m_pData;
    if (!pWrapper)
        return TraceHR(c_hrNotInitialized, 426);

    static const WCHAR c_szFunction[] = L"CMrowWriter<struct SharedBufferDataDwm>::UpdateData";
    static const WCHAR c_szFile[] = L"d:\\w7rtm\\windows\\dwm\\common\\shared\\mrow.h";

    LONG original = *pWrapper->Indices();
    if (HIWORD(original) != CMrowReader<T>::NoData)
    {
        LONG withdrawn = MAKELONG(LOWORD(original), CMrowReader<T>::NoData);
        if (InterlockedCompareExchange(pWrapper->Indices(), withdrawn, original) == original)
        {
            if (pWrapper->m_read != LOWORD(original))
                AssertW(nullptr, L"pData->m_Indices.Read == indicesOriginal.Read", c_szFunction, c_szFile, 0x1C0);
        }
        else if (pWrapper->m_read != HIWORD(original))
        {
            AssertW(nullptr, L"pData->m_Indices.Read == indicesOriginal.Pending", c_szFunction, c_szFile, 0x1C5);
        }
    }
    if (pWrapper->m_pending != CMrowReader<T>::NoData)
        AssertW(nullptr, L"pData->m_Indices.Pending == NoData", c_szFunction, c_szFile, 0x1C9);

    LONG indices = *pWrapper->Indices();
    WORD target = LOWORD(indices) == 0 ? 1 : 0;
    pWrapper->m_rows[target] = *pData;
    InterlockedCompareExchange(pWrapper->Indices(), MAKELONG(LOWORD(indices), target), indices);
    return S_OK;
}

// 0x7FF7198AEFC CLocalMrowWriter<SharedBufferDataDwm>::Create
template <typename T>
HRESULT CLocalMrowWriter<T>::Create(T *, CLocalMrowWriter **ppWriter)
{
    typedef typename CMrowReader<T>::CDataWrapper CDataWrapper;
    CLocalMrowWriter *pWriter = HeapNew<CLocalMrowWriter>();
    if (!pWriter)
        return TraceHR(E_OUTOFMEMORY, 533);

    CDataWrapper *pWrapper = HeapNew<CDataWrapper>();
    pWriter->m_pData = pWrapper;
    if (!pWrapper)
    {
        TraceHR(E_OUTOFMEMORY, 537);
        delete pWriter;
        return E_OUTOFMEMORY;
    }
    pWrapper->m_cbData = 64;
    pWrapper->m_read = 0;
    pWrapper->m_pending = CMrowReader<T>::NoData;
    pWrapper->m_cReaders = 0;
    memset(pWrapper->m_rows, 0, sizeof(pWrapper->m_rows));
    *ppWriter = pWriter;
    return S_OK;
}

// 0x7FF7198AFCC CLocalMrowWriter<SharedBufferDataDwm>::GetReader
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
