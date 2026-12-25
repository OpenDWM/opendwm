#pragma once

// docs/CDemandBitmap.md: a bitmap that reads its source on demand, in bands of rows kept in a sorted list.

#include "CSystemMemoryBitmap.h"

class CDemandBitmap : public CSystemMemoryBitmap
{
public:
    // A cached band of rows [top, bottom) (0x20 bytes, process heap).
    struct BitmapEntry
    {
        BitmapEntry *pNext;     // +0x00 next band down
        BitmapEntry *pPrev;     // +0x08
        UINT top;               // +0x10
        UINT bottom;            // +0x14
        BYTE *pbData;           // +0x18 (bottom - top) * stride bytes (GpFree)
    };
    static_assert(sizeof(BitmapEntry) == 0x20, "BitmapEntry layout");

    // The request (0x18 bytes on the stack).
    struct LockState
    {
        IMILBitmapSource *pSource;  // +0x00 NULL: the rows are not read (a whole-row write lock)
        UINT width;                 // +0x08
        UINT stride;                // +0x0C
        UINT top;                   // +0x10
        UINT bottom;                // +0x14
    };
    static_assert(sizeof(LockState) == 0x18, "LockState layout");

    CDemandBitmap();
    ~CDemandBitmap() override;

    // Vtable 0x7FF4E177DC0 (CMILCOMBase), 0x7FF4E1789D0 (IMILBitmap), 0x7FF4E1835D0 (CMTALock).
    HRESULT HrInit(IMILBitmapSource *pSource) override;
    using CSystemMemoryBitmap::HrInit;
    HRESULT STDMETHODCALLTYPE Lock(const WICRect *prcLock, DWORD flags, IMILBitmapLock **ppLock) override;
    using CBitmap::Lock;

private:
    HRESULT HrGetCacheEntry(LockState *pState, BitmapEntry **ppEntry);
    HRESULT HrLookupCacheEntries(LockState *pState, BitmapEntry **ppTop, BitmapEntry **ppBottom);
    HRESULT HrInsertCacheEntry(LockState *pState, BitmapEntry *pEntry);
    HRESULT HrMergeCacheEntries(LockState *pState, BitmapEntry *pExisting, BitmapEntry *pEntry);
    HRESULT HrGetDataFromSource(LockState *pState, BitmapEntry **ppEntry);
    void RetireEntry(BitmapEntry *pEntry);
    void FreeRetiredEntries();

public:
    IMILBitmapSource *m_pSource;    // +0x110 AddRef'd
    UINT m_cReadAheadRows;          // +0x118 height / 96: rows read beyond a request
    BitmapEntry *m_pEntries;        // +0x120 sorted by top
    BitmapEntry *m_pRetired;        // +0x128 BUG FIX (dwmcore.md §16.4): covered bands kept while locks are out
};
static_assert(offsetof(CDemandBitmap, m_pSource) == 0x110, "CDemandBitmap layout");
static_assert(offsetof(CDemandBitmap, m_pEntries) == 0x120, "CDemandBitmap layout");
// The original is 0x128 bytes; m_pRetired is ours (only HrCreateBitmapFromSource creates the class).
static_assert(sizeof(CDemandBitmap) == 0x130, "CDemandBitmap layout");
