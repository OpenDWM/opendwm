#include "WPF.h"

WPF::HeapBase *WPF::g_pProcessHeap;
HANDLE g_hProcessHeap;

// 0x7FF72FDEB2C WPF::HeapBase::`scalar deleting destructor' (the free half)
void __cdecl WPF::HeapBase::operator delete(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}

// 0x7FF72FA2484 WPF::ProcessHeapImpl::Alloc
void *WPF::ProcessHeapImpl::Alloc(SIZE_T cb)
{
    if (cb == 0)
        cb = 1;
    return HeapAlloc(g_hProcessHeap, 0, cb);
}

// 0x7FF72FA205C WPF::ProcessHeapImpl::AllocClear
void *WPF::ProcessHeapImpl::AllocClear(SIZE_T cb)
{
    void *pv = HeapAlloc(g_hProcessHeap, 0, cb ? cb : 1);
    if (pv)
        memset(pv, 0, cb);
    return pv;
}

// 0x7FF72FA7368 WPF::ProcessHeapImpl::Realloc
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

// 0x7FF72FA2168 WPF::ProcessHeapImpl::Free
void WPF::ProcessHeapImpl::Free(void *pv)
{
    if (pv)
        HeapFree(g_hProcessHeap, 0, pv);
}

// 0x7FF72FA2560 WPF::HrAlloc
HRESULT WPF::HrAlloc(__int64 unused, SIZE_T cb, void **ppv)
{
    UNREFERENCED_PARAMETER(unused);

    if (!ppv || !cb)
        return E_INVALIDARG;

    *ppv = g_pProcessHeap->Alloc(cb);
    return *ppv ? S_OK : E_OUTOFMEMORY;
}

// 0x7FF72FDEBBC WPF::HrMalloc
// The binary ignores cbElement and always allocates 8 bytes per element (every caller passes 8).
HRESULT WPF::HrMalloc(__int64 unused, SIZE_T cbElement, SIZE_T cElements, void **ppv)
{
    UNREFERENCED_PARAMETER(unused);

    if (!ppv || !cElements || cbElement == 0 || ~(SIZE_T)0 / cElements <= cbElement)
        return E_INVALIDARG;

    *ppv = g_pProcessHeap->Alloc(cbElement * cElements);
    return *ppv ? S_OK : E_OUTOFMEMORY;
}

// 0x7FF72FBA240 AvCreateProcessHeap
HRESULT AvCreateProcessHeap()
{
    g_hProcessHeap = GetProcessHeap();

    void *pv = HeapAlloc(g_hProcessHeap, 0, sizeof(WPF::ProcessHeapImpl));
    if (!pv)
        return E_OUTOFMEMORY;

    WPF::g_pProcessHeap = new (pv) WPF::ProcessHeapImpl();
    return S_OK;
}

// 0x7FF72FDEB70 AvDestroyProcessHeap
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

// 0x7FF72FA8F40 GpMalloc
void *GpMalloc(__int64 unused, SIZE_T cb)
{
    UNREFERENCED_PARAMETER(unused);
    return WPF::g_pProcessHeap->Alloc(cb);
}

// 0x7FF72FA8F54 GpFree
void GpFree(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}
