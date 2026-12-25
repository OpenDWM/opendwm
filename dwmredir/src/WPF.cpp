#include "WPF.h"

#include <string.h>

WPF::ProcessHeapImpl *WPF::g_pProcessHeap;
HANDLE g_hProcessHeap;

// 0x7FF71995D30 WPF::HeapBase::`scalar deleting destructor'
void __cdecl WPF::HeapBase::operator delete(void *pv)
{
    g_pProcessHeap->Free(pv);
}

// 0x7FF71981CA0 WPF::ProcessHeapImpl::Alloc
void *WPF::ProcessHeapImpl::Alloc(SIZE_T cb)
{
    return HeapAlloc(g_hProcessHeap, 0, cb ? cb : 1);
}

// 0x7FF719824F8 WPF::ProcessHeapImpl::AllocClear
void *WPF::ProcessHeapImpl::AllocClear(SIZE_T cb)
{
    void *pv = HeapAlloc(g_hProcessHeap, 0, cb ? cb : 1);
    if (pv)
        memset(pv, 0, cb);
    return pv;
}

// 0x7FF719847B4 WPF::ProcessHeapImpl::Realloc
// On a failed reallocation *ppv keeps the old block, which is still valid.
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

// 0x7FF71981D00 WPF::ProcessHeapImpl::Free
void WPF::ProcessHeapImpl::Free(void *pv)
{
    if (pv)
        HeapFree(g_hProcessHeap, 0, pv);
}

// 0x7FF7198521C WPF::HrAlloc
HRESULT WPF::HrAlloc(__int64, SIZE_T cb, void **ppv)
{
    if (!ppv || !cb)
        return E_INVALIDARG;
    *ppv = g_pProcessHeap->Alloc(cb);
    return *ppv ? S_OK : E_OUTOFMEMORY;
}

// 0x7FF71987108 AvCreateProcessHeap
HRESULT AvCreateProcessHeap()
{
    g_hProcessHeap = GetProcessHeap();
    void *pv = HeapAlloc(g_hProcessHeap, 0, sizeof(WPF::ProcessHeapImpl));
    WPF::g_pProcessHeap = static_cast<WPF::ProcessHeapImpl *>(pv);
    if (!pv)
        return E_OUTOFMEMORY;
    new (pv) WPF::ProcessHeapImpl();
    return S_OK;
}

// 0x7FF71995D68 AvDestroyProcessHeap
HRESULT AvDestroyProcessHeap()
{
    if (WPF::g_pProcessHeap)
    {
        WPF::g_pProcessHeap->~ProcessHeapImpl();
        HeapFree(g_hProcessHeap, 0, WPF::g_pProcessHeap);
        WPF::g_pProcessHeap = nullptr;
        g_hProcessHeap = nullptr;
    }
    return S_OK;
}

// 0x7FF71981D80 FreeHeap
void FreeHeap(void *pv)
{
    WPF::g_pProcessHeap->Free(pv);
}
