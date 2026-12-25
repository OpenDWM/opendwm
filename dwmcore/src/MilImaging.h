#pragma once

// The MIL imaging interfaces (docs/CBitmap.md, docs/CBitmapLock.md, docs/CPalette.md, docs/CFormatConverter.md): the
// bitmap source, bitmap, lock and palette contracts shared by the bitmap classes, the format converter, the WIC
// wrappers and the clients (udwm hands IMILBitmapSource objects to MilResource_SendCommandBitmapSource). The slot
// order is the original's (vtables.txt); IWIC* come from the SDK.

#include "dwmcore.h"
#include "PixelFormat.h"
#include <wincodec.h>

class CBitmap;
class CBitmapLock;

// The colour space of a bitmap (DXGIFormatFromIBitmapSource: 1 for the 8-bit and packed formats, 2 for the float and
// fixed-point ones; names (guess)).
enum ColorSpace
{
    ColorSpace_Unknown = 0,
    ColorSpace_sRGB = 1,
    ColorSpace_scRGB = 2,
};

// Lock flags (the WICBitmapLockFlags values).
enum MilBitmapLock
{
    MilBitmapLock_Read = 1,
    MilBitmapLock_Write = 2,
};

namespace MilBitmapCreateCacheOption
{
    enum Enum
    {
        CacheOnDemand = 0,      // CSourceBitmap (guess: names, from the classes HrCreateBitmapFromSource makes)
        CacheDemandBands = 1,   // CDemandBitmap
        CacheOnLoad = 2,        // CSystemMemoryBitmap
    };
}

extern const IID IID_IMILBitmapSource;          // 0x7FF4E17C268
extern const IID IID_IMILBitmap;                // 0x7FF4E17AD50
extern const IID IID_IMILBitmapLock;            // 0x7FF4E17E1C0
extern const IID IID_IMILCBitmapLock;           // 0x7FF4E17E1E0 (answered with the CBitmapLock object itself)
extern const IID IID_IMILPalette;               // 0x7FF4E180DF8
extern const IID IID_IMILFormatConverter;       // 0x7FF4E180DE8
extern const IID IID_IMILBitmapScaler;          // 0x7FF4E17F5D8
extern const IID IID_IDWMCBitmapThis;           // 0x7FF4E17AD80
extern const IID IID_IDWMPixelFormat;           // 0x7FF4E17AD70 (GUID_18a0a88e_..., name (guess))

struct IMILPalette;

struct IMILBitmapSource : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetSize(UINT *puiWidth, UINT *puiHeight) = 0;                       // +0x18
    virtual HRESULT STDMETHODCALLTYPE GetPixelFormat(MilPixelFormat::Enum *pFormat) = 0;                  // +0x20
    virtual HRESULT STDMETHODCALLTYPE GetResolution(double *pDpiX, double *pDpiY) = 0;                    // +0x28
    virtual HRESULT STDMETHODCALLTYPE CopyPalette(IMILPalette *pPalette) = 0;                             // +0x30
    virtual HRESULT STDMETHODCALLTYPE CopyPixels(const WICRect *prc, UINT cbStride, UINT cbBufferSize,
                                                 BYTE *pbBuffer) = 0;                                    // +0x38
    virtual HRESULT STDMETHODCALLTYPE GetCBitmapNoRef(CBitmap **ppBitmap) = 0;                            // +0x40
};

struct IMILBitmapLock : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetSize(UINT *puiWidth, UINT *puiHeight) = 0;                       // +0x18
    virtual HRESULT STDMETHODCALLTYPE GetStride(UINT *pcbStride) = 0;                                     // +0x20
    virtual HRESULT STDMETHODCALLTYPE GetDataPointer(UINT *pcbBufferSize, BYTE **ppbData) = 0;            // +0x28
    virtual HRESULT STDMETHODCALLTYPE GetPixelFormat(MilPixelFormat::Enum *pFormat) = 0;                  // +0x30
};

// The MIL view of WIC's bitmap scaler (CHwBitmapColorSource::FillTexture).
struct IMILBitmapScaler : public IMILBitmapSource
{
    virtual HRESULT STDMETHODCALLTYPE Initialize(IMILBitmapSource *pSource, UINT uiWidth, UINT uiHeight,
                                                 WICBitmapInterpolationMode mode) = 0;                       // +0x48
};

struct IMILBitmap : public IMILBitmapSource
{
    virtual HRESULT STDMETHODCALLTYPE Lock(const WICRect *prcLock, DWORD flags, IMILBitmapLock **ppLock) = 0; // +0x48
    virtual HRESULT STDMETHODCALLTYPE Unlock(CBitmapLock *pLock) = 0;                                     // +0x50
    virtual HRESULT STDMETHODCALLTYPE SetPalette(IMILPalette *pPalette) = 0;                              // +0x58
    virtual HRESULT STDMETHODCALLTYPE SetResolution(double dpiX, double dpiY) = 0;                        // +0x60
    virtual HRESULT STDMETHODCALLTYPE AddDirtyRect(const RECT *prc) = 0;                                  // +0x68
};

struct IMILPalette : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE InitializePredefined(MilBitmapPaletteType::Enum type, BOOL fAddTransparent) = 0;
    virtual HRESULT STDMETHODCALLTYPE InitializeCustom(UINT *pColors, UINT cCount) = 0;
    virtual HRESULT STDMETHODCALLTYPE InitializeFromBitmap(IMILBitmapSource *pSource, UINT cCount,
                                                           BOOL fAddTransparent) = 0;
    virtual HRESULT STDMETHODCALLTYPE InitializeFromPalette(IMILPalette *pPalette) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetType(MilBitmapPaletteType::Enum *pType) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetColorCount(UINT *pcCount) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetColors(UINT cCount, UINT *pColors, UINT *pcActual) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsBlackWhite(BOOL *pfIsBlackWhite) = 0;
    virtual HRESULT STDMETHODCALLTYPE IsGrayscale(BOOL *pfIsGrayscale) = 0;
    virtual HRESULT STDMETHODCALLTYPE HasAlpha(BOOL *pfHasAlpha) = 0;
};

struct IMILFormatConverter : public IMILBitmapSource
{
    virtual HRESULT STDMETHODCALLTYPE Initialize(IMILBitmapSource *pSource, MilPixelFormat::Enum dstFormat,
                                                 MilBitmapDitherType::Enum dither, IMILPalette *pPalette,
                                                 double alphaThreshold, MilBitmapPaletteType::Enum paletteType) = 0;
    // CanConvert checks its source with slot 10 and its destination with slot 11; both are one folded body
    // (CheckDstPixelFormat in the PDB).
    virtual HRESULT STDMETHODCALLTYPE CheckSrcPixelFormat(MilPixelFormat::Enum format) = 0;               // +0x50
    virtual HRESULT STDMETHODCALLTYPE CheckDstPixelFormat(MilPixelFormat::Enum format) = 0;               // +0x58
};

HRESULT GetBitmapSourceBounds(struct IMILBitmapSource *pSource, MilRectF *prc);

struct IDWMCBitmapThis : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetDWMCBitmapNoRef(CBitmap **ppBitmap) = 0;                         // +0x18
};

// The DXGI view of a pixel source. Slot 5 returns 0 and slot 7 E_NOTIMPL in every implementation (names unknown).
struct IDWMPixelFormat : public IUnknown
{
    virtual HRESULT STDMETHODCALLTYPE GetPixelFormat(DXGI_FORMAT *pFormat) = 0;                           // +0x18
    virtual BOOL STDMETHODCALLTYPE HasPremultipliedAlpha() = 0;                                           // +0x20
    virtual HRESULT STDMETHODCALLTYPE Reserved5() { return S_OK; }                                        // +0x28
    virtual ColorSpace STDMETHODCALLTYPE GetColorSpace() = 0;                                             // +0x30
    virtual HRESULT STDMETHODCALLTYPE Reserved7() { return E_NOTIMPL; }                                   // +0x38
};

// ---- Free functions (Globals.md section 6.4) -------------------------------------------------------------------------

HRESULT DXGIFormatFromIBitmapSource(IMILBitmapSource *pSource, DXGI_FORMAT *pFormat, bool *pfPremultiplied,
                                    ColorSpace *pColorSpace);
HRESULT DXGIFormatFromIBitmapLock(IMILBitmapLock *pLock, DXGI_FORMAT *pFormat, bool *pfPremultiplied,
                                  ColorSpace *pColorSpace);
HRESULT MILHrCreateBitmapFromMemory(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied,
                                    ColorSpace colorSpace, UINT stride, UINT cbBuffer, BYTE *pbBuffer,
                                    IMILBitmap **ppBitmap);
HRESULT MILCreateBitmapFromMemory(UINT width, UINT height, DXGI_FORMAT format, bool fPremultiplied,
                                  ColorSpace colorSpace, UINT stride, UINT cbBuffer, BYTE *pbBuffer,
                                  IMILBitmap **ppBitmap);
HRESULT HrCreateBitmapFromSource(IMILBitmapSource *pSource, MilBitmapCreateCacheOption::Enum option,
                                 CBitmap **ppBitmap);
