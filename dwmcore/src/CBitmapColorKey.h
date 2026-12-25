#pragma once

// docs/CBitmapColorKey.md: an IMILBitmapSource that makes the pixels of a source inside a colour-key range
// transparent (zero) as they are copied. The source is converted to one of the formats the keying understands.

#include "CMILCOMBase.h"
#include "CColorKey.h"
#include "MilImaging.h"

// The key colours in each pixel layout.
struct GpCC                     // 32bppBGRA (B, G, R, A)
{
    BYTE b, g, r, a;
};
struct GpCCR                    // 32bppRGBA
{
    BYTE r, g, b, a;
};
struct GpCCRf16                 // 64bpp half-float RGBA
{
    WORD r, g, b, a;
};

class CBitmapColorKey : public CMILCOMBase, public IMILBitmapSource, public IDWMPixelFormat
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    static HRESULT Create(IMILBitmapSource *pSource, const CColorKey *pKey, CBitmapColorKey **ppBitmap);

    // Vtable 0x7FF4E177F00 (CMILCOMBase), 0x7FF4E178980 (IMILBitmapSource), 0x7FF4E179360 (IDWMPixelFormat).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    HRESULT STDMETHODCALLTYPE GetSize(UINT *puiWidth, UINT *puiHeight) override;
    HRESULT STDMETHODCALLTYPE GetPixelFormat(MilPixelFormat::Enum *pFormat) override;
    HRESULT STDMETHODCALLTYPE GetResolution(double *pDpiX, double *pDpiY) override;
    HRESULT STDMETHODCALLTYPE CopyPalette(IMILPalette *pPalette) override;
    HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer) override;
    HRESULT STDMETHODCALLTYPE GetCBitmapNoRef(CBitmap **ppBitmap) override;
    HRESULT STDMETHODCALLTYPE GetPixelFormat(DXGI_FORMAT *pFormat) override;
    BOOL STDMETHODCALLTYPE HasPremultipliedAlpha() override;
    ColorSpace STDMETHODCALLTYPE GetColorSpace() override;

    CBitmapColorKey();              // (private in the original; Create is the factory)
    ~CBitmapColorKey() override;

private:
    HRESULT Initialize(IMILBitmapSource *pSource, const CColorKey *pKey);
    HRESULT ProcessColorKey(const CColorKey *pKey);
    HRESULT ApplyColorKeyToBuffer(const WICRect *prc, UINT cbStride, UINT cbBufferSize, BYTE *pbBuffer);
    static HRESULT IsSupportedColorKeyFormat(DXGI_FORMAT format);
    static DXGI_FORMAT GetSupportedColorKeyFormat(DXGI_FORMAT format);

public:
    IMILBitmapSource *m_pSource;    // +0x20 the source in m_format (AddRef'd)
    DXGI_FORMAT m_format;           // +0x28 R32G32B32A32_FLOAT, R16G16B16A16_FLOAT, R8G8B8A8, B8G8R8A8 or B8G8R8X8
    bool m_fPremultiplied;          // +0x2C
    ColorSpace m_colorSpace;        // +0x30
    GpCC m_minCC;                   // +0x34 the key's minimum per format
    GpCCR m_minCCR;                 // +0x38
    GpCCRf16 m_minF16;              // +0x3C
    D3DCOLORVALUE m_minF;           // +0x44
    GpCC m_maxCC;                   // +0x54 and its maximum
    GpCCR m_maxCCR;                 // +0x58
    GpCCRf16 m_maxF16;              // +0x5C
    D3DCOLORVALUE m_maxF;           // +0x64
};
static_assert(offsetof(CBitmapColorKey, m_pSource) == 0x20, "CBitmapColorKey layout");
static_assert(offsetof(CBitmapColorKey, m_minF) == 0x44, "CBitmapColorKey layout");
static_assert(offsetof(CBitmapColorKey, m_maxF) == 0x64, "CBitmapColorKey layout");
static_assert(sizeof(CBitmapColorKey) == 0x78, "CBitmapColorKey layout");
