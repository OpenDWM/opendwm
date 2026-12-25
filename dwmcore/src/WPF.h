#pragma once

// docs/WPF.md, Globals.md section 1.6: the process heap every dwmcore allocation goes through.

#include "dwmcore.h"

namespace WPF
{
    // Vtable WPF::ProcessHeapImpl::`vftable' (0x7FF4E175FA8): slot 0 the deleting destructor, then Alloc, AllocClear,
    // Realloc, Free.
    class HeapBase
    {
    public:
        virtual ~HeapBase() {}
        virtual void *Alloc(SIZE_T cb) = 0;
        virtual void *AllocClear(SIZE_T cb) = 0;
        virtual HRESULT Realloc(void **ppv, SIZE_T cb) = 0;
        virtual void Free(void *pv) = 0;

        // The scalar deleting destructor frees through the process heap, like the original.
        static void __cdecl operator delete(void *pv);
    };

    class ProcessHeapImpl : public HeapBase
    {
    public:
        void *Alloc(SIZE_T cb) override;
        void *AllocClear(SIZE_T cb) override;
        HRESULT Realloc(void **ppv, SIZE_T cb) override;
        void Free(void *pv) override;
    };
    static_assert(sizeof(ProcessHeapImpl) == 8, "ProcessHeapImpl layout");

    extern HeapBase *g_pProcessHeap;        // 0x7FF4E189120

    // The first parameter is unused by the helpers (callers pass 0).
    HRESULT HrAlloc(__int64 unused, SIZE_T cb, void **ppv);
    HRESULT HrMalloc(__int64 unused, SIZE_T cbElement, SIZE_T cElements, void **ppv);
    HRESULT HrMallocClear(__int64 unused, SIZE_T cbElement, SIZE_T cElements, void **ppv);

    template <typename T>
    HRESULT HrAlloc(__int64 unused, SIZE_T cb, T **ppv)
    {
        return HrAlloc(unused, cb, reinterpret_cast<void **>(ppv));
    }

    template <typename T>
    HRESULT HrMalloc(__int64 unused, SIZE_T cbElement, SIZE_T cElements, T **ppv)
    {
        return HrMalloc(unused, cbElement, cElements, reinterpret_cast<void **>(ppv));
    }
}

extern HANDLE g_hProcessHeap;               // 0x7FF4E189138

HRESULT AvCreateProcessHeap();
HRESULT AvDestroyProcessHeap();

void *AllocHeap(SIZE_T cb);
void *GpMalloc(__int64 unused, SIZE_T cb);
void GpFree(void *pv);
void *ReallocHeap(void *pv, SIZE_T cb);
HRESULT EnsureBufferSize(__int64 unused, UINT cbNeeded, UINT *pcbCurrent, void **ppBuffer);

// Classes whose deleting destructor frees through the process heap (the original's pattern: ~X(), then
// g_pProcessHeap->Free(this)). Put it in the root of each hierarchy with a virtual destructor.
#define DECLARE_PROCESS_HEAP_DELETE                                         \
    static void __cdecl operator delete(void *pv) { GpFree(pv); }

// Allocates an object through the process heap and constructs it. HeapNewClear zeroes the memory first, like the
// factories that use AllocClear (several constructors rely on it for the fields they do not set). NULL when the
// allocation fails.
template <typename T, typename... Args>
T *HeapNew(Args... args)
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(T));
    return pv ? new (pv) T(args...) : nullptr;
}

template <typename T, typename... Args>
T *HeapNewClear(Args... args)
{
    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(T));
    return pv ? new (pv) T(args...) : nullptr;
}
