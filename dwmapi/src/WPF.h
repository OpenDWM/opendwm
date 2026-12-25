#pragma once

// docs/Globals.md section 1.3: the process heap every allocation of dwmapi.dll goes through. _DllMainStartup creates it
// before the CRT starts (the static constructors do not allocate, but everything after them does) and destroys it after
// the CRT's detach. Copied from ../dwm/src/WPF.h and checked against this binary.

#include <windows.h>

// Placement new without <new> (no C++ standard library in this build). Same guard as vcruntime_new.h.
#ifndef __PLACEMENT_NEW_INLINE
#define __PLACEMENT_NEW_INLINE
inline void *__cdecl operator new(size_t, void *pv) noexcept { return pv; }
inline void __cdecl operator delete(void *, void *) noexcept {}
#endif

namespace WPF
{
    // Vtable WPF::ProcessHeapImpl::`vftable': slot 0 the deleting destructor (0x7FF70F63FCC), then Alloc (+0x08),
    // AllocClear, Realloc, Free (+0x20).
    class HeapBase
    {
    public:
        virtual ~HeapBase() {}
        virtual void *Alloc(SIZE_T cb) = 0;
        virtual void *AllocClear(SIZE_T cb) = 0;
        virtual HRESULT Realloc(void **ppv, SIZE_T cb) = 0;
        virtual void Free(void *pv) = 0;

        // AvDestroyProcessHeap calls the destructor with flag 0, so this one never runs.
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

    extern HeapBase *g_pProcessHeap;        // 0x7FF70F6E198
}

extern HANDLE g_hProcessHeap;               // 0x7FF70F6E1A0

HRESULT AvCreateProcessHeap();
HRESULT AvDestroyProcessHeap();

// Classes whose deleting destructor frees through the process heap (the original's pattern: ~X(), then
// g_pProcessHeap->Free(this)). Put it in the root of each hierarchy with a virtual destructor.
#define DECLARE_PROCESS_HEAP_DELETE                                         \
    static void __cdecl operator delete(void *pv) { WPF::g_pProcessHeap->Free(pv); }

// Allocates an object through the process heap and constructs it, or returns NULL.
template <typename T, typename... Args>
T *HeapNew(Args... args)
{
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(T));
    return pv ? new (pv) T(args...) : nullptr;
}
