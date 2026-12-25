#pragma once

// docs/CMilSlaveBitmap.md: a bitmap the clients upload (type 0x36): a CBitmap by reference, the pixels in a command
// or a section, or an encoded image. The bitmap it holds (+0x58) is what the drawing code draws.

#include "CMilImageSource.h"

class CCompressedSourceBitmap;

class CMilSlaveBitmap : public CMilImageSource
{
public:
    explicit CMilSlaveBitmap(CComposition *pComposition);
    ~CMilSlaveBitmap() override;

    // Vtables {for CMilSlaveResource} 0x7FF4E177990, {for IDWMPixelFormat} 0x7FF4E17A810 (named CMilGdiSpriteBitmap's).
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                                       // +0x30
    bool HasContent() override;                                                                 // +0x48
    HRESULT Draw(CDrawingContext *pContext, MilBitmapWrapMode::Enum wrapMode) override;         // +0x58
    HRESULT GetBounds(CContentBounder *pBounder, CMilRectF *prcBounds) override;                // +0x60
    HRESULT GetResolution(double *pDpiX, double *pDpiY) override;                               // +0x68
    HRESULT GetBitmapSource(IMILBitmapSource **ppSource) override;                              // +0x70
    virtual HRESULT ProcessSection(CMilSlaveHandleTable *pTable, const MILCMD_BITMAP_SECTION *pCmd);   // +0x80

    // IDWMPixelFormat
    HRESULT STDMETHODCALLTYPE GetPixelFormat(DXGI_FORMAT *pFormat) override;
    BOOL STDMETHODCALLTYPE HasPremultipliedAlpha() override;
    ColorSpace STDMETHODCALLTYPE GetColorSpace() override;

    HRESULT ProcessSource(CMilSlaveHandleTable *pTable, const MILCMD_BITMAP_SOURCE *pCmd);
    HRESULT ProcessPixels(CMilSlaveHandleTable *pTable, const MILCMD_BITMAP_PIXELS *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT ProcessCompressedPixels(CMilSlaveHandleTable *pTable, const MILCMD_BITMAP_COMPRESSEDPIXELS *pCmd,
                                    const void *pvData, UINT cbData);
    HRESULT ProcessCompressedSource(CMilSlaveHandleTable *pTable, const MILCMD_BITMAP_COMPRESSEDSOURCE *pCmd);

protected:
    void Dispose();
    void UnmapSection();
    HRESULT UpdateSource(IMILBitmap *pBitmap);
    HRESULT Initialize(MilPixelFormat::Enum format, CCompressedSourceBitmap *pBitmap);
    HRESULT SetPixelFormat(MilPixelFormat::Enum format);

public:
    UINT m_width;                       // +0x28
    UINT m_height;                      // +0x2C
    UINT m_stride;                      // +0x30
    UINT m_offset;                      // +0x34
    DXGI_FORMAT m_format;               // +0x38
    bool m_fPremultiplied;              // +0x3C
    ColorSpace m_colorSpace;            // +0x40
    HANDLE m_hSection;                  // +0x48 BITMAP_SECTION: the section and its view, owned
    void *m_pvView;                     // +0x50
    IMILBitmapSource *m_pBitmap;        // +0x58 a reference
};
static_assert(offsetof(CMilSlaveBitmap, m_width) == 0x28, "CMilSlaveBitmap layout");
static_assert(offsetof(CMilSlaveBitmap, m_colorSpace) == 0x40, "CMilSlaveBitmap layout");
static_assert(offsetof(CMilSlaveBitmap, m_pBitmap) == 0x58, "CMilSlaveBitmap layout");
static_assert(sizeof(CMilSlaveBitmap) == 0x60, "CMilSlaveBitmap layout");
