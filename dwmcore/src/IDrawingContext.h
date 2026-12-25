#pragma once

// docs/CDrawingContext.md: what a render data stream is played into: the real drawing context, or the occlusion context,
// which only looks for opaque rectangles. Not a COM interface.

#include "dwmcore.h"
#include "milcore.h"

class CCapturedGlassColorizationParameters;
class CGlyphRunResource;
class CMilBrushDuce;
class CMilGeometry2DDuce;
class CMilGeometryDuce;
class CMilImageSource;
class CMilScene3DDuce;
class CMilSlaveResource;
class CMilTransformDuce;
class CMilVisual;

// The vtables 0x7FF4E17A710 (CDrawingContext) and 0x7FF4E17A790 (COcclusionContext).
struct IDrawingContext
{
    virtual HRESULT DrawRectangle(const MilPointAndSizeD &rc, CMilBrushDuce *pBrush, CMilSlaveResource *pRectAnimations) = 0;  // +0x00
    virtual HRESULT DrawGlass(CMilGeometryDuce *pGeometry1, CMilGeometryDuce *pGeometry2, CMilGeometryDuce *pGeometry3,
                              CMilGeometryDuce *pGeometry4,
                              const CCapturedGlassColorizationParameters *pColorization) = 0;              // +0x08
    virtual HRESULT DrawGeometry(CMilBrushDuce *pBrush, CMilGeometryDuce *pGeometry) = 0;                  // +0x10
    virtual HRESULT DrawImage(CMilSlaveResource *pImage, const MilPointAndSizeD *prc,
                              CMilSlaveResource *pRectAnimations) = 0;                                     // +0x18
    virtual HRESULT DrawGlyphRun(CMilBrushDuce *pBrush, CGlyphRunResource *pGlyphRun) = 0;                 // +0x20
    virtual HRESULT DrawBitmap(CMilSlaveResource *pBitmap) = 0;                                            // +0x28
    virtual HRESULT DrawScene3D(CMilScene3DDuce *pScene) = 0;                                              // +0x30
    virtual HRESULT DrawMesh2D(CMilGeometry2DDuce *pGeometry, CMilImageSource *pImage) = 0;                // +0x38
    virtual HRESULT DrawVisual(CMilVisual *pVisual) = 0;                                                   // +0x40
    virtual HRESULT DrawOcclusionRectangle(const MilPointAndSizeD &rc) = 0;                                // +0x48
    virtual HRESULT PushClip(CMilGeometryDuce *pGeometry) = 0;                                             // +0x50
    virtual HRESULT Pop() = 0;                                                                             // +0x58
    virtual HRESULT PushOpacity(const double &rOpacity, CMilSlaveResource *pOpacityAnimations) = 0;        // +0x60
    virtual HRESULT PushTransform(CMilTransformDuce *pTransform) = 0;                                      // +0x68
    virtual BOOL IsBounding() = 0;                                                                         // +0x70
    virtual void ApplyRenderState() = 0;                                                                   // +0x78
};
