#include "WPF.h"

#include <string.h>

WPF::HeapBase *WPF::g_pProcessHeap;
HANDLE g_hProcessHeap;

void __cdecl WPF::HeapBase::operator delete(void *pv)
{
    g_pProcessHeap->Free(pv);
}

// 0x100001724 WPF::ProcessHeapImpl::Alloc
void *WPF::ProcessHeapImpl::Alloc(SIZE_T cb)
{
    return HeapAlloc(g_hProcessHeap, 0, cb ? cb : 1);
}

// 0x100003EAC WPF::ProcessHeapImpl::AllocClear
void *WPF::ProcessHeapImpl::AllocClear(SIZE_T cb)
{
    void *pv = HeapAlloc(g_hProcessHeap, 0, cb ? cb : 1);
    if (pv)
        memset(pv, 0, cb);
    return pv;
}

// 0x10000FF80 WPF::ProcessHeapImpl::Realloc
HRESULT WPF::ProcessHeapImpl::Realloc(void **ppv, SIZE_T cb)
{
    void *pv;
    if (*ppv)
    {
        pv = HeapReAlloc(g_hProcessHeap, 0, *ppv, cb);
        if (!pv)
            return E_OUTOFMEMORY;
    }
    else
    {
        pv = Alloc(cb);
        if (!pv)
        {
            *ppv = nullptr;
            return E_OUTOFMEMORY;
        }
    }
    *ppv = pv;
    return S_OK;
}

// 0x100006180 WPF::ProcessHeapImpl::Free
void WPF::ProcessHeapImpl::Free(void *pv)
{
    if (pv)
        HeapFree(g_hProcessHeap, 0, pv);
}

// 0x10000582C WPF::HrAlloc
HRESULT WPF::HrAlloc(__int64, SIZE_T cb, void **ppv)
{
    if (!ppv || !cb)
        return E_INVALIDARG;
    *ppv = g_pProcessHeap->Alloc(cb);
    return *ppv ? S_OK : E_OUTOFMEMORY;
}

// 0x10000435C AvCreateProcessHeap
HRESULT AvCreateProcessHeap()
{
    g_hProcessHeap = GetProcessHeap();
    void *pv = HeapAlloc(g_hProcessHeap, 0, sizeof(WPF::ProcessHeapImpl));
    WPF::g_pProcessHeap = static_cast<WPF::HeapBase *>(pv);
    if (!pv)
        return E_OUTOFMEMORY;
    WPF::g_pProcessHeap = new (pv) WPF::ProcessHeapImpl();
    return S_OK;
}

// 0x10000FF2C AvDestroyProcessHeap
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
