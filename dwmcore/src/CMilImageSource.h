#pragma once

// docs/CMilImageSource.md: the abstract image source (type 0x24): bitmaps, cached visual images, GDI sprites, flip
// chains and flip-model surfaces. Image brushes and the DrawImage instructions draw it; its IDWMPixelFormat (+0x20)
// describes its pixels.

#include "CMilSlaveResource.h"
#include "MilImaging.h"
#include "TMilRect.h"

class CContentBounder;
class CDrawingContext;

class CMilImageSource : public CMilSlaveResource, public IDWMPixelFormat
{
public:
    // Vtables {for CMilSlaveResource} 0x7FF4E177A20, {for IDWMPixelFormat} 0x7FF4E17AD90 (adjustor thunks to the
    // CMILCOMBase methods, the rest pure).
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;                          // +0x20
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30

    virtual bool HasContent() = 0;                                                      // +0x48
    // (guess: name) true for the bitmaps, false for the cached visual image: with no bitmap source, the image brush
    // draws a bitmap through an intermediate and a cached visual image directly.
    virtual bool IsBitmapContent() { return true; }                                     // +0x50
    virtual HRESULT Draw(CDrawingContext *pContext, MilBitmapWrapMode::Enum wrapMode) = 0;     // +0x58
    virtual HRESULT GetBounds(CContentBounder *pBounder, CMilRectF *prcBounds) = 0;            // +0x60
    virtual HRESULT GetResolution(double *pDpiX, double *pDpiY) = 0;                           // +0x68
    virtual HRESULT GetBitmapSource(IMILBitmapSource **ppSource);                              // +0x70
    // (guess: name) true when the content can change every frame (the cached visual image, the flip chain): the image
    // brush does not cache its realization then.
    virtual bool IsDynamic() { return false; }                                          // +0x78

protected:
    CMilImageSource() {}
};
static_assert(sizeof(CMilImageSource) == 0x28, "CMilImageSource layout");

// 0x7FF4E0EF3F0 GetBitmapCurrentValue: the image source's bitmap, or NULL when there is no image source.
HRESULT GetBitmapCurrentValue(CMilImageSource *pImageSource, IMILBitmapSource **ppSource);
