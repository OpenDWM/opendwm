#pragma once

#include "udwm.h"

// Placement new without <new> (no C++ standard library in this build). Same guard as vcruntime_new.h.
#ifndef __PLACEMENT_NEW_INLINE
#define __PLACEMENT_NEW_INLINE
inline void *__cdecl operator new(size_t, void *pv) noexcept { return pv; }
inline void __cdecl operator delete(void *, void *) noexcept {}
#endif

// docs/WPF.md: the process-wide heap interface every udwm allocation goes through.

namespace WPF
{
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

    extern HeapBase *g_pProcessHeap;

    // The first parameter is unused by both helpers (callers pass 0).
    HRESULT HrAlloc(__int64 unused, SIZE_T cb, void **ppv);
    HRESULT HrMalloc(__int64 unused, SIZE_T cbElement, SIZE_T cElements, void **ppv);
}

extern HANDLE g_hProcessHeap;

HRESULT AvCreateProcessHeap();
HRESULT AvDestroyProcessHeap();

void *GpMalloc(__int64 unused, SIZE_T cb);
void GpFree(void *pv);

// Allocates a zeroed object through the process heap and constructs it, like the original factories
// (AllocClear, then the constructor). Returns NULL when the allocation fails. Several constructors rely on
// the zeroed memory for the fields they don't initialize.
template <typename T, typename... Args>
T *HeapNew(Args... args)
{
    void *pv = WPF::g_pProcessHeap->AllocClear(sizeof(T));
    return pv ? new (pv) T(args...) : nullptr;
}
