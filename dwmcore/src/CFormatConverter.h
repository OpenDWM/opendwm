#pragma once

// docs/CFormatConverter.md: an IMILBitmapSource (and IWICFormatConverter) that presents another source in a different
// pixel format, converting the requested rows on demand through a CScanPipeline (with palettes and dither for indexed
// destinations).

#include "CMILCOMBase.h"
#include "CMTALock.h"
#include "CScanPipeline.h"
#include "MilImaging.h"

// {4BE49267-6E40-48C3-AF9B-4B3DE6D800C9} (0x7FF4E183980): a private interface of WIC's decoder sources. Slot 3 is
// called after a full-image CopyPixels (name (guess)).
extern const IID IID_IWICDecoderBitmapSource;
struct IWICDecoderBitmapSource : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE ReleaseCachedData() = 0;      // +0x18 (guess)
};

class CFormatConverter : public CMILCOMBase, public CMTALock, public IMILFormatConverter, public IDWMPixelFormat,
                         public IWICFormatConverter
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CFormatConverter();
    ~CFormatConverter() override;

    // Vtable 0x7FF4E178060 (CMILCOMBase), 0x7FF4E17E110 (IMILFormatConverter), 0x7FF4E17AB00 (IDWMPixelFormat),
    // 0x7FF4E17E170 (IWICFormatConverter), 0x7FF4E180A58 (CMTALock).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    // IMILBitmapSource (GetSize, GetResolution and CopyPixels serve IWICBitmapSource too)
    HRESULT STDMETHODCALLTYPE GetSize(UINT *puiWidth, UINT *puiHeight) override;
    HRESULT STDMETHODCALLTYPE GetPixelFormat(MilPixelFormat::Enum *pFormat) override;
    HRESULT STDMETHODCALLTYPE GetResolution(double *pDpiX, double *pDpiY) override;
    HRESULT STDMETHODCALLTYPE CopyPalette(IMILPalette *pPalette) override;
    HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer) override;
    HRESULT STDMETHODCALLTYPE GetCBitmapNoRef(CBitmap **ppBitmap) override;
    // IMILFormatConverter
    HRESULT STDMETHODCALLTYPE Initialize(IMILBitmapSource *pSource, MilPixelFormat::Enum dstFormat,
                                         MilBitmapDitherType::Enum dither, IMILPalette *pPalette, double alphaThreshold,
                                         MilBitmapPaletteType::Enum paletteType) override;
    HRESULT STDMETHODCALLTYPE CheckSrcPixelFormat(MilPixelFormat::Enum format) override;
    HRESULT STDMETHODCALLTYPE CheckDstPixelFormat(MilPixelFormat::Enum format) override;
    // IDWMPixelFormat
    HRESULT STDMETHODCALLTYPE GetPixelFormat(DXGI_FORMAT *pFormat) override;
    BOOL STDMETHODCALLTYPE HasPremultipliedAlpha() override;
    ColorSpace STDMETHODCALLTYPE GetColorSpace() override;
    // IWICFormatConverter
    HRESULT STDMETHODCALLTYPE GetPixelFormat(WICPixelFormatGUID *pFormat) override;
    HRESULT STDMETHODCALLTYPE CopyPalette(IWICPalette *pPalette) override;
    HRESULT STDMETHODCALLTYPE Initialize(IWICBitmapSource *pSource, REFWICPixelFormatGUID dstFormat,
                                         WICBitmapDitherType dither, IWICPalette *pPalette, double alphaThreshold,
                                         WICBitmapPaletteType paletteType) override;
    HRESULT STDMETHODCALLTYPE CanConvert(REFWICPixelFormatGUID srcFormat, REFWICPixelFormatGUID dstFormat,
                                         BOOL *pfCanConvert) override;

    // The DXGI form: converts to dstFormat without palettes or dither.
    HRESULT Initialize(IMILBitmapSource *pSource, DXGI_FORMAT dstFormat, bool fPremultiplied, double alphaThreshold);
    static HRESULT HrConvertBitmapNoHalftone(DXGI_FORMAT dstFormat, bool fPremultiplied, IMILBitmapSource *pSource,
                                             IMILBitmapSource **ppConverted);
    static HRESULT HrCheckSrcPixelFormat(MilPixelFormat::Enum format);
    static HRESULT HrCheckDstPixelFormat(DXGI_FORMAT format);

private:
    HRESULT CopyPixelsHelper(int x, int y, UINT width, UINT height, UINT srcStride, UINT cbSrc, BYTE *pbSrc,
                             UINT dstStride, UINT cbDst, BYTE *pbDst);

public:
    IMILBitmapSource *m_pSource;        // +0x060 AddRef'd once initialized
    IMILBitmap *m_pSourceBitmap;        // +0x068 the source as IMILBitmap (locked instead of copied)
    BYTE *m_pRowBuffer;                 // +0x070 one source row (when the source is not an IMILBitmap)
    UINT m_rowStride;                   // +0x078
    IMILPalette *m_pPalette;            // +0x080 destination palette
    BOOL m_fDXGI;                       // +0x088 initialized through the DXGI form
    MilPixelFormat::Enum m_dstFormat;   // +0x08C
    DXGI_FORMAT m_dstDXGIFormat;        // +0x090
    bool m_fDstPremultiplied;           // +0x094
    MilPixelFormat::Enum m_srcFormat;   // +0x098
    DXGI_FORMAT m_srcDXGIFormat;        // +0x09C
    MilBitmapDitherType::Enum m_dither; // +0x0A0
    float m_alphaThreshold;             // +0x0A4 percent
    MilBitmapPaletteType::Enum m_paletteType;   // +0x0A8
    CScanPipeline m_pipeline;           // +0x0B0
    struct
    {
        UINT Flags, Count, Entries[256];
    } m_srcPalette;                     // +0x360 the source's palette (indexed sources)
    struct
    {
        UINT Flags, Count, Entries[256];
    } m_dstPalette;                     // +0x768
    UINT m_width;                       // +0xB70
    UINT m_height;                      // +0xB74
};
static_assert(offsetof(CFormatConverter, m_pSource) == 0x60, "CFormatConverter layout");
static_assert(offsetof(CFormatConverter, m_fDXGI) == 0x88, "CFormatConverter layout");
static_assert(offsetof(CFormatConverter, m_pipeline) == 0xB0, "CFormatConverter layout");
static_assert(offsetof(CFormatConverter, m_srcPalette) == 0x360, "CFormatConverter layout");
static_assert(offsetof(CFormatConverter, m_dstPalette) == 0x768, "CFormatConverter layout");
static_assert(sizeof(CFormatConverter) == 0xB78, "CFormatConverter layout");
