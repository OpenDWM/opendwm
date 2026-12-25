#pragma once

// docs/CHwDestinationTexture.md: a copy of part of the render target in a texture (render-target format, SHADER_RESOURCE
// | RENDER_TARGET), as a textured colour source for effects that read the destination (the blur's first pass, glass).
// Pooled per device by CHwDestinationTexturePool; the texture only grows.

#include "CMILPoolResource.h"
#include "CHwTexturedColorSource.h"
#include "TMilRect.h"

class CHwDestinationTexturePool;
class CHwSurfaceRenderTarget;
class CD3DVidMemOnlyTexture;

class CHwDestinationTexture : public CMILPoolResource, public CHwTexturedColorSource
{
    friend class CHwDestinationTexturePool;

public:
    // CMILPoolResource (vtable 0x7FF4E176408) and CHwTexturedColorSource (0x7FF4E179650): the reference count is the
    // pool resource's.
    // 0x7FF4E0CE840 / 0x7FF4E0CE830 [thunk] CHwDestinationTexture::AddRef / Release`adjustor{24}' (compiler-made)
    ULONG AddRef() override { return CMILPoolResource::AddRef(); }
    ULONG Release() override { return CMILPoolResource::Release(); }

    bool IsOpaque() const override;
    HRESULT Realize() override { return S_OK; }     // (folded: 0x7FF4E0B44A8)
    HRESULT SendDeviceStates(DWORD dwStage, DWORD dwSampler) override;

    HRESULT SetContents(CHwSurfaceRenderTarget *pRenderTarget, const CMILSurfaceRect &rcDestRect,
                        const CMILSurfaceRect *prgSubDestRects, UINT cSubDestRects, UINT uAlignment,
                        UINT uReserved, UINT uInflate);
    HRESULT Contains(const CHwSurfaceRenderTarget *pRenderTarget, const CMILSurfaceRect &rcDestRect, UINT uReserved1,
                     UINT uReserved2, UINT uInflate, bool *pfContains) const;

    static void TransformDeviceSpaceBoundsToInflatedDeviceSpaceBounds(UINT uAlignment, UINT uReserved, UINT uInflate,
                                                                      UINT uWidth, UINT uHeight,
                                                                      const CMILSurfaceRect &rcBounds,
                                                                      CMILSurfaceRect *prcInflated);
    static void TransformDeviceSpaceBoundsToTextureSpaceBounds(const D2DVector2 &vecOrigin,
                                                               const CMILSurfaceRect &rcBounds,
                                                               CMILSurfaceRect *prcTexture);
    static void TransformDeviceSpaceToTextureCoordinates(const D2DVector2 &vecOrigin, const D2DVector2 &vecTexelSize,
                                                         const CMilRectL &rcBounds, CMilRectF *prcTextureCoordinates);

    const D2DVector2 &GetOrigin() const { return m_vecOrigin; }
    const D2DVector2 &GetTexelSize() const { return m_vecTexelSize; }
    CD3DVidMemOnlyTexture *GetTextureNoRef() const { return m_pTexture; }

    DECLARE_PROCESS_HEAP_DELETE

    CHwDestinationTexture(CD3DDeviceLevel1 *pDevice, CHwDestinationTexturePool *pPool);    // use Create

private:
    ~CHwDestinationTexture() override;

    static HRESULT Create(CD3DDeviceLevel1 *pDevice, CHwDestinationTexturePool *pPool, CHwDestinationTexture **ppTexture);
    static void CalculateSourceRect(UINT uWidth, UINT uHeight, const CMILSurfaceRect &rcBounds, UINT uAlignment,
                                    UINT uReserved, UINT uInflate, CMILSurfaceRect *prcSource);
    HRESULT UpdateSourceRect(const CMILSurfaceRect &rcSource, const POINT *pptDest, CHwSurfaceRenderTarget *pRenderTarget);

public:
    CHwSurfaceRenderTarget *m_pRenderTarget;    // +0x78 the target of the last SetContents (not AddRef'd)
    CD3DVidMemOnlyTexture *m_pTexture;          // +0x80
    D2DVector2 m_vecTexelSize;                  // +0x88 (1 / texture width, 1 / texture height)
    D2DVector2 m_vecOrigin;                     // +0x90 the device position of texel (0, 0)
    D2DVector2 m_vecHalfTexel;                  // +0x98 the texel size times g_fTranslucent_Draw_Scale (0.5)
    D2DVector2 m_vecOneAndHalfTexels;           // +0xA0 the texel size times 1.5
    DXGI_FORMAT m_fmtTexture;                   // +0xA8
    UINT m_uTextureWidth;                       // +0xAC
    UINT m_uTextureHeight;                      // +0xB0
    bool m_fValidContents;                      // +0xB4 a copy succeeded since the texture was made
    UINT m_uSourceWidth;                        // +0xB8 the copied rectangle's size
    UINT m_uSourceHeight;                       // +0xBC
    UINT m_uPadX;                               // +0xC0 where the copy starts in the texture (right/bottom-aligned
    UINT m_uPadY;                               // +0xC4  when the source reaches the target's edge)
    CMILSurfaceRect m_rcSource;                 // +0xC8 the copied rectangle of the target
    LIST_ENTRY m_link;                          // +0xD8 the pool's unused list
    DWORD m_dwUnusedSince;                      // +0xE8 OpenDWM: GetTickCount when it went onto that list
};
static_assert(offsetof(CHwDestinationTexture, m_pRenderTarget) == 0x78, "CHwDestinationTexture layout");
static_assert(offsetof(CHwDestinationTexture, m_vecOrigin) == 0x90, "CHwDestinationTexture layout");
static_assert(offsetof(CHwDestinationTexture, m_fmtTexture) == 0xA8, "CHwDestinationTexture layout");
static_assert(offsetof(CHwDestinationTexture, m_rcSource) == 0xC8, "CHwDestinationTexture layout");
static_assert(offsetof(CHwDestinationTexture, m_link) == 0xD8, "CHwDestinationTexture layout");
static_assert(sizeof(CHwDestinationTexture) == 0xF0, "CHwDestinationTexture layout");
