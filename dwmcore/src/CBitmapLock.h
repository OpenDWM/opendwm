#pragma once

// docs/CBitmapLock.md: a locked rectangle of a bitmap. Holds a reference on the bitmap's IMILBitmap view and gives the
// lock back through IMILBitmap::Unlock when it is destroyed.

#include "CMILCOMBase.h"
#include "CMTALock.h"
#include "MilImaging.h"

class CBitmapLock : public CMILCOMBase, public CMTALock, public IMILBitmapLock, public IWICBitmapLock,
                    public IDWMPixelFormat
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CBitmapLock();
    ~CBitmapLock() override;

    // Vtable 0x7FF4E177FB8 (CMILCOMBase), 0x7FF4E17E018 (IMILBitmapLock), 0x7FF4E17DFE0 (IWICBitmapLock),
    // 0x7FF4E17AA80 (IDWMPixelFormat), 0x7FF4E17DFD8 (CMTALock).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    // IMILBitmapLock (and IWICBitmapLock for the first three)
    HRESULT STDMETHODCALLTYPE GetSize(UINT *puiWidth, UINT *puiHeight) override;
    HRESULT STDMETHODCALLTYPE GetStride(UINT *pcbStride) override;
    HRESULT STDMETHODCALLTYPE GetDataPointer(UINT *pcbBufferSize, BYTE **ppbData) override;
    HRESULT STDMETHODCALLTYPE GetPixelFormat(MilPixelFormat::Enum *pFormat) override;
    // IWICBitmapLock
    HRESULT STDMETHODCALLTYPE GetPixelFormat(WICPixelFormatGUID *pFormat) override;
    // IDWMPixelFormat
    HRESULT STDMETHODCALLTYPE GetPixelFormat(DXGI_FORMAT *pFormat) override;
    BOOL STDMETHODCALLTYPE HasPremultipliedAlpha() override;
    ColorSpace STDMETHODCALLTYPE GetColorSpace() override;

    HRESULT HrInit(IMILBitmap *pBitmap, UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied,
                   ColorSpace colorSpace, UINT stride, UINT cbData, void *pvData, ULONG flags, BOOL fOwnsData);
    ULONG GetFlags();
    HRESULT CheckValid();

protected:
    void Unlock();

public:
    BOOL m_fValid;                  // +0x60 set by HrInit, cleared by Unlock
    BOOL m_fOwnsData;               // +0x64 m_pbData is freed (GpFree) by Unlock
    UINT m_width;                   // +0x68
    UINT m_height;                  // +0x6C
    UINT m_stride;                  // +0x70
    DXGI_FORMAT m_format;           // +0x74
    bool m_fPremultiplied;          // +0x78
    ColorSpace m_colorSpace;        // +0x7C
    BYTE *m_pbData;                 // +0x80 first byte of the locked rectangle
    UINT m_cbData;                  // +0x88
    UINT m_reserved8C;              // +0x8C
    ULONG m_flags;                  // +0x90 MilBitmapLock_Read / _Write
    IMILBitmap *m_pBitmap;          // +0x98 AddRef'd; NULL after Unlock
};
static_assert(offsetof(CBitmapLock, m_fValid) == 0x60, "CBitmapLock layout");
static_assert(offsetof(CBitmapLock, m_pbData) == 0x80, "CBitmapLock layout");
static_assert(offsetof(CBitmapLock, m_pBitmap) == 0x98, "CBitmapLock layout");
static_assert(sizeof(CBitmapLock) == 0xA0, "CBitmapLock layout");

// docs/CBitmapLockUnaligned.md: a lock on a rectangle whose left edge is not byte aligned. The bits are copied into an
// aligned buffer (read locks) and copied back when the lock ends (write locks).
class CBitmapLockUnaligned : public CBitmapLock
{
public:
    CBitmapLockUnaligned();
    ~CBitmapLockUnaligned() override;

    HRESULT HrInit(IMILBitmap *pBitmap, UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied,
                   ColorSpace colorSpace, UINT srcStride, UINT cbSrc, void *pvSrc, ULONG flags, UINT bitOffset,
                   UINT cBitsPerRow);

protected:
    void UnlockUnaligned();

public:
    BYTE *m_pbSource;               // +0xA0 the unaligned rectangle in the bitmap
    UINT m_srcStride;               // +0xA8
    UINT m_cbSource;                // +0xAC
    UINT m_cBitsPerRow;             // +0xB0
    UINT m_bitOffset;               // +0xB4 bit offset of the rectangle in its first byte
};
static_assert(offsetof(CBitmapLockUnaligned, m_pbSource) == 0xA0, "CBitmapLockUnaligned layout");
static_assert(sizeof(CBitmapLockUnaligned) == 0xB8, "CBitmapLockUnaligned layout");
