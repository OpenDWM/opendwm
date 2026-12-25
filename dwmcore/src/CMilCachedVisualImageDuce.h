#pragma once

// docs/CMilCachedVisualImageDuce.md: an image of a visual subtree (thumbnails, live previews): the part of the root
// visual in the viewbox, rendered offscreen at the render size (layer 9). Frozen (opcode 103), it keeps its image.

#include "CMilImageSource.h"
#include "IMILRenderTarget.h"
#include "CDeviceDependentResource.h"
#include "TMilSlaveValue.h"

class CMilVisual;
class CPreComputeContext;

class CMilCachedVisualImageDuce : public CMilImageSource, public CDeviceDependentResource
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    explicit CMilCachedVisualImageDuce(CComposition *pComposition);
    ~CMilCachedVisualImageDuce() override;

    // Vtables {for CMilSlaveResource} 0x7FF4E177C60, {for IDWMPixelFormat} 0x7FF4E17A960, {for
    // CDeviceDependentResource} 0x7FF4E17EEB8.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                                       // +0x30
    void UnRegisterNotifiers() override;                                                        // +0x38
    BOOL OnChanged(NotificationEventArgs::Flags flags) override;                                // +0x40
    bool HasContent() override;                                                                 // +0x48
    bool IsBitmapContent() override { return false; }                                           // +0x50
    HRESULT Draw(CDrawingContext *pContext, MilBitmapWrapMode::Enum wrapMode) override;         // +0x58
    HRESULT GetBounds(CContentBounder *pBounder, CMilRectF *prcBounds) override;                // +0x60
    HRESULT GetResolution(double *pDpiX, double *pDpiY) override;                               // +0x68
    HRESULT GetBitmapSource(IMILBitmapSource **ppSource) override;                              // +0x70
    bool IsDynamic() override { return true; }                                                  // +0x78

    // IDWMPixelFormat
    HRESULT STDMETHODCALLTYPE GetPixelFormat(DXGI_FORMAT *pFormat) override;
    BOOL STDMETHODCALLTYPE HasPremultipliedAlpha() override;
    ColorSpace STDMETHODCALLTYPE GetColorSpace() override;

    // CDeviceDependentResource
    void ReleaseDeviceResources() override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_CACHEDVISUALIMAGE *pCmd);
    HRESULT ProcessFreeze(CMilSlaveHandleTable *pTable, const MILCMD_CACHEDVISUALIMAGE_FREEZE *pCmd);
    HRESULT ProcessSnapshot(CMilSlaveHandleTable *pTable, const MILCMD_CACHEDVISUALIMAGE_SNAPSHOT *pCmd);  // PORT10
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);
    static HRESULT PreComputeHelper(CPreComputeContext *pContext, CMilVisual *pVisual);

    void SetClearColor(D3DCOLORVALUE &color);
    void SetWindowTargetDimensions(float width, float height);
    HRESULT SetRootVisual(CMilVisual *pVisual);

private:
    bool ScreenReadback();

public:
    MilPointAndSizeD m_viewBox;                     // +0x40
    CMilSlaveRect *m_pViewBoxAnimations;            // +0x60
    MilSizeD m_renderSize;                          // +0x68
    CMilSlaveSize *m_pRenderSizeAnimations;         // +0x78
    CMilVisual *m_pVisual;                          // +0x80 the root
    MilBrushMappingMode::Enum m_viewBoxUnits;       // +0x88
    DXGI_FORMAT m_format;                           // +0x8C
    BOOL m_fPremultiplied;                          // +0x90
    ColorSpace m_colorSpace;                        // +0x94
    IMILRenderTargetBitmap *m_pImage;               // +0x98 the rendered image
    bool m_fFrozen;                                 // +0xA0
    bool m_fDirty;                                  // +0xA1 re-render at the next GetBitmapSource
    bool m_fProtectedContent;                       // +0xA2 the last render drew protected content (CMilImageBrushDuce +0x154)
    bool m_fSnapshot;                               // +0xA3 PORT10: drawn as rendered (ProcessSnapshot)
    D3DCOLORVALUE m_clearColor;                     // +0xA4
    MilStretch::Enum m_stretch;                     // +0xB4 OpenDWM: a visual surface's; else Uniform, Windows 7's
    bool m_fContentsOnly;                           // +0xB8 OpenDWM: a visual surface's: without the root's own offset,
                                                    // transforms and opacity
};
static_assert(offsetof(CMilCachedVisualImageDuce, m_viewBox) == 0x40, "CMilCachedVisualImageDuce layout");
static_assert(offsetof(CMilCachedVisualImageDuce, m_viewBoxUnits) == 0x88, "CMilCachedVisualImageDuce layout");
static_assert(offsetof(CMilCachedVisualImageDuce, m_pImage) == 0x98, "CMilCachedVisualImageDuce layout");
static_assert(offsetof(CMilCachedVisualImageDuce, m_clearColor) == 0xA4, "CMilCachedVisualImageDuce layout");
static_assert(sizeof(CMilCachedVisualImageDuce) == 0xC0, "CMilCachedVisualImageDuce layout");
