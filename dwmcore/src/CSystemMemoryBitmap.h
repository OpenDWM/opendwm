#pragma once

// docs/CSystemMemoryBitmap.md: a bitmap whose pixels live in a process-heap buffer it owns.

#include "CBitmap.h"

class CSystemMemoryBitmap : public CBitmap
{
public:
    CSystemMemoryBitmap();
    ~CSystemMemoryBitmap() override;

    // Vtable 0x7FF4E177D18 (CMILCOMBase), 0x7FF4E1787C0 (IMILBitmap), 0x7FF4E17E838 (CMTALock).
    HRESULT HrInit(IMILBitmapSource *pSource) override;
    HRESULT STDMETHODCALLTYPE Lock(const WICRect *prcLock, DWORD flags, IMILBitmapLock **ppLock) override;
    using CBitmap::Lock;

    // The last parameter is ignored in the binary.
    HRESULT HrInit(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied, ColorSpace colorSpace,
                   BOOL fUnused = FALSE);
    HRESULT UnsafeUpdateFromSource(IMILBitmapSource *pSource, MilRectU &rcSource, UINT xDest, UINT yDest);

public:
    BYTE *m_pPixels;            // +0x100
    UINT m_stride;              // +0x108
};
static_assert(offsetof(CSystemMemoryBitmap, m_pPixels) == 0x100, "CSystemMemoryBitmap layout");
static_assert(sizeof(CSystemMemoryBitmap) == 0x110, "CSystemMemoryBitmap layout");

// docs/CClientMemoryBitmap.md: a CSystemMemoryBitmap over a buffer the caller owns (never freed here).
class CClientMemoryBitmap : public CSystemMemoryBitmap
{
public:
    CClientMemoryBitmap() {}
    ~CClientMemoryBitmap() override;

    // Vtable 0x7FF4E177E68 (CMILCOMBase), 0x7FF4E17E840 (CMTALock).
    SourceStateEnum SourceState() const override;

    using CSystemMemoryBitmap::HrInit;
    HRESULT HrInit(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied, ColorSpace colorSpace,
                   UINT cbBuffer, void *pvPixels, UINT stride);
};
static_assert(sizeof(CClientMemoryBitmap) == 0x110, "CClientMemoryBitmap layout");
