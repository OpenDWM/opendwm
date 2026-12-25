#pragma once

// docs/CMILBitmapSourceFromWic.md: an IMILBitmapSource (and IWICBitmapSource) over a WIC bitmap source.

#include "CMILCOMBase.h"
#include "CMTALock.h"
#include "MilImaging.h"

class CMILBitmapSourceFromWic : public CMILCOMBase, public CMTALock, public IMILBitmapSource, public IWICBitmapSource
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    explicit CMILBitmapSourceFromWic(IWICBitmapSource *pSource);
    ~CMILBitmapSourceFromWic() override;

    // Vtable 0x7FF4E178038 (CMILCOMBase), 0x7FF4E17E0C0 (IMILBitmapSource), 0x7FF4E183590 (IWICBitmapSource),
    // 0x7FF4E183588 (CMTALock).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    HRESULT STDMETHODCALLTYPE GetSize(UINT *puiWidth, UINT *puiHeight) override;
    HRESULT STDMETHODCALLTYPE GetPixelFormat(MilPixelFormat::Enum *pFormat) override;
    HRESULT STDMETHODCALLTYPE GetResolution(double *pDpiX, double *pDpiY) override;
    HRESULT STDMETHODCALLTYPE CopyPalette(IMILPalette *pPalette) override;
    HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer) override;
    HRESULT STDMETHODCALLTYPE GetCBitmapNoRef(CBitmap **ppBitmap) override;
    HRESULT STDMETHODCALLTYPE GetPixelFormat(WICPixelFormatGUID *pFormat) override;
    HRESULT STDMETHODCALLTYPE CopyPalette(IWICPalette *pPalette) override;

public:
    IWICBitmapSource *m_pSource;    // +0x58 AddRef'd
};
static_assert(offsetof(CMILBitmapSourceFromWic, m_pSource) == 0x58, "CMILBitmapSourceFromWic layout");
static_assert(sizeof(CMILBitmapSourceFromWic) == 0x60, "CMILBitmapSourceFromWic layout");
