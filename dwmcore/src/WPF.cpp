// docs/WPF.md, Globals.md section 1.6.

#include "WPF.h"
#include "Instrumentation.h"

WPF::HeapBase *WPF::g_pProcessHeap;
HANDLE g_hProcessHeap;

// 0x7FF4E154E90 WPF::HeapBase::`scalar deleting destructor' (the free half)
void __cdecl WPF::HeapBase::operator delete(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}

// 0x7FF4E0B1910 WPF::ProcessHeapImpl::Alloc
void *WPF::ProcessHeapImpl::Alloc(SIZE_T cb)
{
    if (cb == 0)
        cb = 1;
    return HeapAlloc(g_hProcessHeap, 0, cb);
}

// 0x7FF4E0D9C1C WPF::ProcessHeapImpl::AllocClear
// Zeroes the requested size (nothing for cb == 0, which still allocates one byte).
void *WPF::ProcessHeapImpl::AllocClear(SIZE_T cb)
{
    void *pv = HeapAlloc(g_hProcessHeap, 0, cb ? cb : 1);
    if (pv)
        memset(pv, 0, cb);
    return pv;
}

// 0x7FF4E0DB50C WPF::ProcessHeapImpl::Realloc
// On failure *ppv keeps the old block.
HRESULT WPF::ProcessHeapImpl::Realloc(void **ppv, SIZE_T cb)
{
    if (*ppv)
    {
        void *pv = HeapReAlloc(g_hProcessHeap, 0, *ppv, cb);
        if (pv)
        {
            *ppv = pv;
            return S_OK;
        }
    }
    else
    {
        *ppv = Alloc(cb);
        if (*ppv)
            return S_OK;
    }
    return E_OUTOFMEMORY;
}

// 0x7FF4E0B10B0 WPF::ProcessHeapImpl::Free
void WPF::ProcessHeapImpl::Free(void *pv)
{
    if (pv)
        HeapFree(g_hProcessHeap, 0, pv);
}

// 0x7FF4E0C7E6C WPF::HrAlloc
HRESULT WPF::HrAlloc(__int64 unused, SIZE_T cb, void **ppv)
{
    UNREFERENCED_PARAMETER(unused);

    if (!ppv || !cb)
        return E_INVALIDARG;

    *ppv = g_pProcessHeap->Alloc(cb);
    return *ppv ? S_OK : E_OUTOFMEMORY;
}

// 0x7FF4E0DAEFC WPF::HrMalloc
HRESULT WPF::HrMalloc(__int64 unused, SIZE_T cbElement, SIZE_T cElements, void **ppv)
{
    UNREFERENCED_PARAMETER(unused);

    if (!ppv || !cElements || !cbElement || cbElement >= ~(SIZE_T)0 / cElements)
        return E_INVALIDARG;

    *ppv = g_pProcessHeap->Alloc(cbElement * cElements);
    return *ppv ? S_OK : E_OUTOFMEMORY;
}

// 0x7FF4E154F14 WPF::HrMallocClear
// The binary is specialized for its only caller: the element size is always 88 (0x58).
HRESULT WPF::HrMallocClear(__int64 unused, SIZE_T cbElement, SIZE_T cElements, void **ppv)
{
    UNREFERENCED_PARAMETER(unused);

    if (!ppv || !cElements || ~(SIZE_T)0 / cElements <= cbElement)
        return E_INVALIDARG;

    *ppv = g_pProcessHeap->AllocClear(cbElement * cElements);
    return *ppv ? S_OK : E_OUTOFMEMORY;
}

// 0x7FF4E106120 AvCreateProcessHeap
HRESULT AvCreateProcessHeap()
{
    g_hProcessHeap = GetProcessHeap();

    void *pv = HeapAlloc(g_hProcessHeap, 0, sizeof(WPF::ProcessHeapImpl));
    WPF::g_pProcessHeap = static_cast<WPF::HeapBase *>(pv);
    if (!pv)
        return E_OUTOFMEMORY;

    new (pv) WPF::ProcessHeapImpl();
    return S_OK;
}

// 0x7FF4E154EC8 AvDestroyProcessHeap
// Runs the destructor without freeing (flag 0), then gives the block back to the Win32 heap.
HRESULT AvDestroyProcessHeap()
{
    if (WPF::g_pProcessHeap)
    {
        WPF::g_pProcessHeap->~HeapBase();
        HeapFree(g_hProcessHeap, 0, WPF::g_pProcessHeap);
        WPF::g_pProcessHeap = nullptr;
        g_hProcessHeap = nullptr;
    }
    return S_OK;
}

// 0x7FF4E0DA5E0 AllocHeap
void *AllocHeap(SIZE_T cb)
{
    return WPF::g_pProcessHeap->Alloc(cb);
}

// 0x7FF4E0E3314 GpMalloc
void *GpMalloc(__int64 unused, SIZE_T cb)
{
    UNREFERENCED_PARAMETER(unused);
    return WPF::g_pProcessHeap->Alloc(cb);
}

// 0x7FF4E0D7200 GpFree
void GpFree(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}

// 0x7FF4E0FA738 ReallocHeap
// NULL when the reallocation fails (the old block is then still valid).
void *ReallocHeap(void *pv, SIZE_T cb)
{
    void *pvNew = pv;
    if (WPF::g_pProcessHeap->Realloc(&pvNew, cb) != S_OK)
        return nullptr;
    return pvNew;
}

// 0x7FF4E0F2320 EnsureBufferSize
// Grows *ppBuffer to cbNeeded bytes without keeping its contents.
HRESULT EnsureBufferSize(__int64 unused, UINT cbNeeded, UINT *pcbCurrent, void **ppBuffer)
{
    UNREFERENCED_PARAMETER(unused);

    HRESULT hr = S_OK;
    void *pvNew = nullptr;
    void *pvFree = nullptr;
    if (cbNeeded > *pcbCurrent)
    {
        hr = WPF::HrAlloc(0, cbNeeded, &pvNew);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 205);
            pvFree = pvNew;
        }
        else
        {
            WPF::g_pProcessHeap->Free(*ppBuffer);
            *pcbCurrent = cbNeeded;
            *ppBuffer = pvNew;
        }
    }
    WPF::g_pProcessHeap->Free(pvFree);
    return hr;
}
