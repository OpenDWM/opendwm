#pragma once

// docs/CSourceBitmap.md: a bitmap over an IMILBitmapSource that keeps no pixels: CopyPixels forwards to the source, and
// Lock reads the rectangle into a temporary buffer (or forwards to the source's own Lock when it is an IMILBitmap).

#include "CSystemMemoryBitmap.h"

class CSourceBitmap : public CSystemMemoryBitmap
{
public:
    CSourceBitmap();
    ~CSourceBitmap() override;

    // Vtable 0x7FF4E177D50 (CMILCOMBase), 0x7FF4E178830 (IMILBitmap), 0x7FF4E17EEE0 (IWICBitmap).
    HRESULT HrInit(IMILBitmapSource *pSource) override;
    using CSystemMemoryBitmap::HrInit;
    HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer) override;
    HRESULT STDMETHODCALLTYPE Lock(const WICRect *prcLock, DWORD flags, IMILBitmapLock **ppLock) override;
    using CBitmap::Lock;
    HRESULT STDMETHODCALLTYPE Unlock(CBitmapLock *pLock) override;

public:
    IMILBitmapSource *m_pSource;    // +0x110 AddRef'd
    IMILBitmap *m_pSourceBitmap;    // +0x118 the source as IMILBitmap, when it is one
};
static_assert(offsetof(CSourceBitmap, m_pSource) == 0x110, "CSourceBitmap layout");
static_assert(sizeof(CSourceBitmap) == 0x120, "CSourceBitmap layout");

// docs/CSourceBitmap.md: an object on the stack or embedded in another, whose AddRef and Release do nothing (the
// IUnknown slots of every view return 0).
template <class T>
class CUnknownNoRefWrapper : public T
{
public:
    ULONG STDMETHODCALLTYPE AddRef() override { return 0; }
    ULONG STDMETHODCALLTYPE Release() override { return 0; }
};

// docs/CCompressedSourceBitmap.md: a bitmap over encoded image data (an IWICStream), decoded on demand into a WIC
// bitmap; CopyPixels drops the decoded copy again after each call.
class CCompressedSourceBitmap : public CSourceBitmap
{
public:
    CCompressedSourceBitmap();
    CCompressedSourceBitmap(void *pvData, ULONG cbData);
    ~CCompressedSourceBitmap() override;

    // Vtable 0x7FF4E177D88 (CMILCOMBase), 0x7FF4E1788A0 (IMILBitmap), 0x7FF4E17F580 (IWICBitmap).
    HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer) override;

    HRESULT HrInitFromSource(IWICStream *pStream, double dpiX, double dpiY, MilPixelFormat::Enum *pFormat,
                             UINT *puiWidth, UINT *puiHeight);
    HRESULT HrInitFromPixels(void *pvData, ULONG cbData, double dpiX, double dpiY, MilPixelFormat::Enum *pFormat,
                             UINT *puiWidth, UINT *puiHeight);

private:
    HRESULT DecodeBitmap();
    void RemoveSystemMemoryCopy();
    HRESULT GetWICStream(void *pvData, ULONG cbData);

public:
    double m_dpiXSource;            // +0x120 resolution given to the decoded bitmap
    double m_dpiYSource;            // +0x128
    IWICStream *m_pStream;          // +0x130 owned (released by the destructor)
    void *m_pvData;                 // +0x138 the encoded bytes (GpFree)
    ULONG m_cbData;                 // +0x140
};
static_assert(offsetof(CCompressedSourceBitmap, m_pStream) == 0x130, "CCompressedSourceBitmap layout");
static_assert(sizeof(CCompressedSourceBitmap) == 0x148, "CCompressedSourceBitmap layout");
