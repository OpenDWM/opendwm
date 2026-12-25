#pragma once

// docs/CBitmap.md: the abstract base of the MIL bitmaps: size, DXGI format, resolution, palette, content serial and
// dirty rectangles, the lock bookkeeping, and the resource cache the device side keeps its realizations in.

#include "CMILCOMBase.h"
#include "CMILResourceCache.h"
#include "CMTALock.h"
#include "CAssertEntry.h"
#include "CBitmapLockState.h"
#include "MilImaging.h"
#include "TMilRect.h"

class CPalette;

class CBitmap : public CMILCOMBase, public IMILBitmap, public IDWMCBitmapThis, public IDWMPixelFormat,
                public IWICBitmap, public CMILResourceCache, public CMTALock
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    // What backs the pixels (CBitmap slot 6; only CClientMemoryBitmap answers nonzero).
    enum SourceStateEnum
    {
        SourceState_Valid = 0,
        SourceState_NoPixels = 1,       // (guess: name)
        SourceState_DeviceBitmaps = 2,  // CBitmapOfDeviceBitmaps (layer 10)
    };

    CBitmap();
    ~CBitmap() override;

    // Vtable 0x7FF4E177CE0 (CMILCOMBase), 0x7FF4E178750 (IMILBitmap), 0x7FF4E17AD30 (IDWMCBitmapThis), the
    // IDWMPixelFormat table 0x7FF4E17A6D0, the IWICBitmap table 0x7FF4E17E7E0, the CMILResourceCache table
    // 0x7FF4E17AD00, 0x7FF4E17E7D8 (CMTALock).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;      // +0x20
    virtual HRESULT HrInit(IMILBitmapSource *pSource);              // +0x28
    virtual SourceStateEnum SourceState() const;                    // +0x30

    // IMILBitmapSource / IMILBitmap (GetSize, GetResolution, CopyPixels and SetResolution serve IWICBitmap too)
    HRESULT STDMETHODCALLTYPE GetSize(UINT *puiWidth, UINT *puiHeight) override;
    HRESULT STDMETHODCALLTYPE GetPixelFormat(MilPixelFormat::Enum *pFormat) override;
    HRESULT STDMETHODCALLTYPE GetResolution(double *pDpiX, double *pDpiY) override;
    HRESULT STDMETHODCALLTYPE CopyPalette(IMILPalette *pPalette) override;
    HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer) override;
    HRESULT STDMETHODCALLTYPE GetCBitmapNoRef(CBitmap **ppBitmap) override;
    HRESULT STDMETHODCALLTYPE Lock(const WICRect *prcLock, DWORD flags, IMILBitmapLock **ppLock) override = 0;
    HRESULT STDMETHODCALLTYPE Unlock(CBitmapLock *pLock) override;
    HRESULT STDMETHODCALLTYPE SetPalette(IMILPalette *pPalette) override;
    HRESULT STDMETHODCALLTYPE SetResolution(double dpiX, double dpiY) override;
    HRESULT STDMETHODCALLTYPE AddDirtyRect(const RECT *prc) override;
    // IDWMCBitmapThis
    HRESULT STDMETHODCALLTYPE GetDWMCBitmapNoRef(CBitmap **ppBitmap) override;
    // IDWMPixelFormat
    HRESULT STDMETHODCALLTYPE GetPixelFormat(DXGI_FORMAT *pFormat) override;
    BOOL STDMETHODCALLTYPE HasPremultipliedAlpha() override;
    ColorSpace STDMETHODCALLTYPE GetColorSpace() override;
    // IWICBitmap
    HRESULT STDMETHODCALLTYPE GetPixelFormat(WICPixelFormatGUID *pFormat) override;
    HRESULT STDMETHODCALLTYPE CopyPalette(IWICPalette *pPalette) override;
    HRESULT STDMETHODCALLTYPE Lock(const WICRect *prcLock, DWORD flags, IWICBitmapLock **ppLock) override;
    HRESULT STDMETHODCALLTYPE SetPalette(IWICPalette *pPalette) override;
    // IMILResourceCache
    HRESULT GetUniquenessToken(UINT *pToken) override;

    bool GetDirtyRects(const TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> **ppRects, UINT *pcRects,
                       UINT *pSerial);

    IMILBitmap *GetIMILBitmap() { return static_cast<IMILBitmap *>(this); }

protected:
    HRESULT HrCheckPixelRect(const WICRect *prc, RECT *prcOut);
    HRESULT HrInitDataFromBitmapSource(IMILBitmapSource *pSource, WICRect *prc);
    HRESULT HrLock(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied, ColorSpace colorSpace, UINT stride,
                   UINT cbData, void *pvData, ULONG flags, IMILBitmapLock **ppLock, BOOL fOwnsData);
    HRESULT HrLockUnaligned(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied, ColorSpace colorSpace,
                            UINT bitOffset, UINT cBitsPerRow, UINT stride, UINT cbData, void *pvData, ULONG flags,
                            IMILBitmapLock **ppLock);
    void BumpSerial()
    {
        if (m_serial++ == 0xFFFFFFFF)
            m_serial = 1;
    }

private:
    HRESULT CopyPixelsHelper(DXGI_FORMAT format, UINT width, UINT height, UINT srcStride, UINT cbSrc, BYTE *pbSrc,
                             UINT dstStride, UINT cbDst, BYTE *pbDst);

public:
    UINT m_serial;                  // +0xA8 content serial, starts at 1, never 0 after a wrap
    UINT m_reservedAC;              // +0xAC
    CAssertEntry m_assert;          // +0xB0
    UINT m_width;                   // +0xB8
    UINT m_height;                  // +0xBC
    float m_dpiX;                   // +0xC0
    float m_dpiY;                   // +0xC4
    DXGI_FORMAT m_format;           // +0xC8
    bool m_fPremultiplied;          // +0xCC
    ColorSpace m_colorSpace;        // +0xD0
    CPalette *m_pPalette;           // +0xD8 created by SetPalette
    CBitmapLockState m_lockState;   // +0xE0
    TMilRect<UINT, MilRectU, RectUniqueness::NotNeeded> *m_pDirtyRects;     // +0xE8 up to 5
    UINT m_cDirtyRects;             // +0xF0 0 = everything dirty
    UINT m_dirtyBaseSerial;         // +0xF4 serial when the list started
    UINT m_dirtyLastSerial;         // +0xF8 serial after the last AddDirtyRect
    BOOL m_fDirtyListInvalid;       // +0xFC set by GetDirtyRects; the next AddDirtyRect restarts the list
};
static_assert(offsetof(CBitmap, m_serial) == 0xA8, "CBitmap layout");
static_assert(offsetof(CBitmap, m_width) == 0xB8, "CBitmap layout");
static_assert(offsetof(CBitmap, m_pPalette) == 0xD8, "CBitmap layout");
static_assert(offsetof(CBitmap, m_pDirtyRects) == 0xE8, "CBitmap layout");
static_assert(sizeof(CBitmap) == 0x100, "CBitmap layout");
