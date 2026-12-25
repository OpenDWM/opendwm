// docs/Globals.md section 1.3: the process heap. Copied from ../dwm/src/WPF.cpp; this binary's functions are the same.

#include "WPF.h"

#include <string.h>

WPF::HeapBase *WPF::g_pProcessHeap;
HANDLE g_hProcessHeap;

void __cdecl WPF::HeapBase::operator delete(void *pv)
{
    g_pProcessHeap->Free(pv);
}

// 0x7FF70F61318 WPF::ProcessHeapImpl::Alloc
void *WPF::ProcessHeapImpl::Alloc(SIZE_T cb)
{
    return HeapAlloc(g_hProcessHeap, 0, cb ? cb : 1);
}

// 0x7FF70F69800 WPF::ProcessHeapImpl::AllocClear
// Clears cb bytes, so a zero-byte block (which is allocated as one byte) stays uncleared.
void *WPF::ProcessHeapImpl::AllocClear(SIZE_T cb)
{
    void *pv = HeapAlloc(g_hProcessHeap, 0, cb ? cb : 1);
    if (pv)
        memset(pv, 0, cb);
    return pv;
}

// 0x7FF70F69854 WPF::ProcessHeapImpl::Realloc
// A failed HeapReAlloc keeps the old block; a failed first allocation stores NULL.
HRESULT WPF::ProcessHeapImpl::Realloc(void **ppv, SIZE_T cb)
{
    if (*ppv)
    {
        void *pv = HeapReAlloc(g_hProcessHeap, 0, *ppv, cb);
        if (!pv)
            return E_OUTOFMEMORY;
        *ppv = pv;
    }
    else
    {
        *ppv = Alloc(cb);
        if (!*ppv)
            return E_OUTOFMEMORY;
    }
    return S_OK;
}

// 0x7FF70F612EC WPF::ProcessHeapImpl::Free
void WPF::ProcessHeapImpl::Free(void *pv)
{
    if (pv)
        HeapFree(g_hProcessHeap, 0, pv);
}

// 0x7FF70F61CF0 AvCreateProcessHeap
// The heap object is allocated straight from the process heap, before g_pProcessHeap exists.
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

// 0x7FF70F63FF8 AvDestroyProcessHeap
// The destructor (slot 0, flag 0: no delete), then HeapFree of the object itself.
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
