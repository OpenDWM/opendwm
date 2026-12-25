// docs/CHwDestinationTexture.md

#include "CHwDestinationTexture.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DVidMemOnlyTexture.h"
#include "CHwDestinationTexturePool.h"
#include "CHwSurfaceRenderTarget.h"
#include "Instrumentation.h"
#include "MilMath.h"

// 0x7FF4E0FA80C CHwDestinationTexture::CHwDestinationTexture
CHwDestinationTexture::CHwDestinationTexture(CD3DDeviceLevel1 *pDevice, CHwDestinationTexturePool *pPool)
    : CMILPoolResource(pPool), CHwTexturedColorSource(pDevice), m_pRenderTarget(nullptr), m_pTexture(nullptr),
      m_vecTexelSize(), m_vecOrigin(), m_vecHalfTexel(), m_vecOneAndHalfTexels(), m_fmtTexture(DXGI_FORMAT_UNKNOWN),
      m_uTextureWidth(0), m_uTextureHeight(0), m_fValidContents(false), m_uSourceWidth(0), m_uSourceHeight(0),
      m_uPadX(0), m_uPadY(0)
{
    m_vecTexelSize = {0.0f, 0.0f};
    m_vecOrigin = {0.0f, 0.0f};
    m_vecHalfTexel = {0.0f, 0.0f};
    m_vecOneAndHalfTexels = {0.0f, 0.0f};
}

// 0x7FF4E11862C CHwDestinationTexture::~CHwDestinationTexture
CHwDestinationTexture::~CHwDestinationTexture()
{
    if (m_pTexture)
        m_pTexture->Release();
}

// 0x7FF4E0FA790 CHwDestinationTexture::Create
HRESULT CHwDestinationTexture::Create(CD3DDeviceLevel1 *pDevice, CHwDestinationTexturePool *pPool,
                                      CHwDestinationTexture **ppTexture)
{
    HRESULT hr = S_OK;
    *ppTexture = HeapNew<CHwDestinationTexture>(pDevice, pPool);
    if (*ppTexture)
    {
        (*ppTexture)->AddRef();
    }
    else
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 56);
    }
    return hr;
}

// 0x7FF4E0CE7B0 CHwDestinationTexture::IsOpaque
bool CHwDestinationTexture::IsOpaque() const
{
    return !HasAlphaChannel(m_fmtTexture);
}

// 0x7FF4E0CE7D4 CHwDestinationTexture::SendDeviceStates
HRESULT CHwDestinationTexture::SendDeviceStates(DWORD dwStage, DWORD dwSampler)
{
    HRESULT hr = CHwTexturedColorSource::SendDeviceStates(dwStage, dwSampler);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 245);
        return hr;
    }
    hr = m_pDevice->SetTexture(dwSampler, m_pTexture);
    if (FAILED(hr))
        DoStackCapture(hr, 247);
    return hr;
}

// 0x7FF4E0C8550 CHwDestinationTexture::CalculateSourceRect
// The bounds inflated by uInflate, clipped to the target (signed comparisons), with left and right aligned outwards
// to uAlignment before the right/bottom clip.
void CHwDestinationTexture::CalculateSourceRect(UINT uWidth, UINT uHeight, const CMILSurfaceRect &rcBounds,
                                                UINT uAlignment, UINT, UINT uInflate, CMILSurfaceRect *prcSource)
{
    int width = (int)uWidth;
    int height = (int)uHeight;
    int inflate = (int)uInflate;

    int left = rcBounds.left - inflate > 0 ? rcBounds.left - inflate : 0;
    if (!(left < width))
        left = width;
    int top = rcBounds.top - inflate > 0 ? rcBounds.top - inflate : 0;
    if (!(top < height))
        top = height;
    int right = inflate + rcBounds.right > 0 ? inflate + rcBounds.right : 0;
    int bottom = inflate + rcBounds.bottom > 0 ? inflate + rcBounds.bottom : 0;

    prcSource->left = left;
    prcSource->top = top;
    prcSource->right = right;
    prcSource->bottom = bottom;
    if (uAlignment > 1)
    {
        prcSource->left = (UINT)left & ~(uAlignment - 1);
        prcSource->right = ((UINT)right + uAlignment - 1) & ~(uAlignment - 1);
    }
    if (prcSource->right < width)
        width = prcSource->right;
    if (bottom < height)
        height = bottom;
    prcSource->right = width;
    prcSource->bottom = height;
}

// 0x7FF4E0C8D24 CHwDestinationTexture::TransformDeviceSpaceBoundsToInflatedDeviceSpaceBounds
void CHwDestinationTexture::TransformDeviceSpaceBoundsToInflatedDeviceSpaceBounds(UINT uAlignment, UINT, UINT uInflate,
                                                                                  UINT uWidth, UINT uHeight,
                                                                                  const CMILSurfaceRect &rcBounds,
                                                                                  CMILSurfaceRect *prcInflated)
{
    CalculateSourceRect(uWidth, uHeight, rcBounds, uAlignment, 1, uInflate, prcInflated);
}

// 0x7FF4E0C8D64 CHwDestinationTexture::TransformDeviceSpaceBoundsToTextureSpaceBounds
void CHwDestinationTexture::TransformDeviceSpaceBoundsToTextureSpaceBounds(const D2DVector2 &vecOrigin,
                                                                           const CMILSurfaceRect &rcBounds,
                                                                           CMILSurfaceRect *prcTexture)
{
    prcTexture->left = rcBounds.left - (int)vecOrigin.x;
    prcTexture->top = rcBounds.top - (int)vecOrigin.y;
    prcTexture->right = rcBounds.right - (int)vecOrigin.x;
    prcTexture->bottom = rcBounds.bottom - (int)vecOrigin.y;
}

// 0x7FF4E0C9B40 CHwDestinationTexture::TransformDeviceSpaceToTextureCoordinates
void CHwDestinationTexture::TransformDeviceSpaceToTextureCoordinates(const D2DVector2 &vecOrigin,
                                                                     const D2DVector2 &vecTexelSize,
                                                                     const CMilRectL &rcBounds,
                                                                     CMilRectF *prcTextureCoordinates)
{
    prcTextureCoordinates->left = ((float)rcBounds.left - vecOrigin.x) * vecTexelSize.x;
    prcTextureCoordinates->top = ((float)rcBounds.top - vecOrigin.y) * vecTexelSize.y;
    prcTextureCoordinates->right = ((float)rcBounds.right - vecOrigin.x) * vecTexelSize.x;
    prcTextureCoordinates->bottom = ((float)rcBounds.bottom - vecOrigin.y) * vecTexelSize.y;
}

// 0x7FF4E0C8AD0 CHwDestinationTexture::UpdateSourceRect
// Copies the rectangle of the target to pptDest in the texture (nothing to copy into an empty texture).
HRESULT CHwDestinationTexture::UpdateSourceRect(const CMILSurfaceRect &rcSource, const POINT *pptDest,
                                                CHwSurfaceRenderTarget *pRenderTarget)
{
    HRESULT hr = S_OK;
    if (m_uTextureWidth && m_uTextureHeight)
    {
        hr = pRenderTarget->PopulateDestinationTexture(&rcSource, pptDest, m_pTexture);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 841);
            return hr;
        }
    }
    m_fValidContents = true;
    return hr;
}

// 0x7FF4E0C86F8 CHwDestinationTexture::SetContents
// Copies rcDestRect inflated by uInflate (or, with sub-rectangles, each non-empty one inflated) from the target. The
// texture is remade, never smaller than before, when it is lost, of another format or too small. When the source
// reaches the target's right or bottom edge, the copy is aligned to the texture's right or bottom edge (the pad).
// uReserved is not read (callers pass 1).
HRESULT CHwDestinationTexture::SetContents(CHwSurfaceRenderTarget *pRenderTarget, const CMILSurfaceRect &rcDestRect,
                                           const CMILSurfaceRect *prgSubDestRects, UINT cSubDestRects, UINT uAlignment,
                                           UINT, UINT uInflate)
{
    HRESULT hr;
    UINT uWidth, uHeight;
    DXGI_FORMAT fmtTarget;

    hr = pRenderTarget->GetSize(&uWidth, &uHeight);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 500);
        return hr;
    }
    hr = pRenderTarget->GetPixelFormat(&fmtTarget);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 501);
        return hr;
    }
    bool fPremultiplied = pRenderTarget->HasPremultipliedAlpha();
    ColorSpace colorSpace = pRenderTarget->GetColorSpace();

    CalculateSourceRect(uWidth, uHeight, rcDestRect, uAlignment, 1, uInflate, &m_rcSource);
    m_pRenderTarget = pRenderTarget;
    m_uSourceWidth = m_rcSource.right - m_rcSource.left;
    m_uSourceHeight = m_rcSource.bottom - m_rcSource.top;

    if (!m_pTexture || !m_pTexture->IsValid() || m_fmtTexture != fmtTarget || m_uTextureWidth < m_uSourceWidth ||
        m_uTextureHeight < m_uSourceHeight)
    {
        if (m_pTexture)
        {
            m_pTexture->Release();
            m_pTexture = nullptr;
        }
        if (m_uTextureWidth < m_uSourceWidth)
            m_uTextureWidth = m_uSourceWidth;
        if (m_uTextureHeight < m_uSourceHeight)
            m_uTextureHeight = m_uSourceHeight;
        // OpenDWM: as far from a multiple of 4 as the target's width, so the pad of an area at the target's right edge is
        // one: the blur takes every fourth texel, and would take others of the same area in a texture of another width.
        if (m_uTextureWidth)
            m_uTextureWidth += (uWidth - m_uTextureWidth) & 3;
        if (m_uTextureWidth && m_uTextureHeight)
        {
            m_fValidContents = false;
            D3D10_TEXTURE2D_DESC desc;
            PopulateSurfaceDesc(m_uTextureWidth, m_uTextureHeight, fmtTarget, D3D10_USAGE_DEFAULT,
                                D3D10_BIND_SHADER_RESOURCE | D3D10_BIND_RENDER_TARGET, 0, &desc);
            hr = CD3DVidMemOnlyTexture::Create(&desc, false, m_pDevice, &m_pTexture, nullptr);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 581);
                return hr;
            }
            m_fmtTexture = fmtTarget;
            m_fPremultiplied = fPremultiplied;
            m_colorSpace = colorSpace;
            SetFilterAndWrapModes(MilBitmapInterpolationMode::NearestNeighbor, D3D10_TEXTURE_ADDRESS_CLAMP,
                                  D3D10_TEXTURE_ADDRESS_CLAMP, nullptr);
        }
    }

    m_uPadX = (UINT)m_rcSource.right >= uWidth ? m_uTextureWidth - m_uSourceWidth : 0;
    m_uPadY = (UINT)m_rcSource.bottom >= uHeight ? m_uTextureHeight - m_uSourceHeight : 0;

    m_vecOrigin.x = (float)m_rcSource.left - (float)m_uPadX;
    m_vecOrigin.y = (float)m_rcSource.top - (float)m_uPadY;
    m_vecTexelSize.x = 1.0f / (float)m_uTextureWidth;
    m_vecTexelSize.y = 1.0f / (float)m_uTextureHeight;
    m_vecHalfTexel.x = m_vecTexelSize.x * g_fTranslucent_Draw_Scale;
    m_vecHalfTexel.y = m_vecTexelSize.y * g_fTranslucent_Draw_Scale;
    m_vecOneAndHalfTexels.x = m_vecTexelSize.x * 1.5f;
    m_vecOneAndHalfTexels.y = m_vecTexelSize.y * 1.5f;

    BitmapToXSpaceTransform textureToDevice;
    textureToDevice.matBitmapSpaceToXSpace.SetToIdentity();
    textureToDevice.matBitmapSpaceToXSpace.m[12] = m_vecOrigin.x;
    textureToDevice.matBitmapSpaceToXSpace.m[13] = m_vecOrigin.y;
    hr = CalcTextureTransform(&textureToDevice, m_uTextureWidth, m_uTextureHeight);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 761);
        return hr;
    }

    if (!prgSubDestRects)
    {
        POINT ptDest = {(LONG)m_uPadX, (LONG)m_uPadY};
        hr = UpdateSourceRect(m_rcSource, &ptDest, pRenderTarget);
        if (FAILED(hr))
            DoStackCapture(hr, 799);
        return hr;
    }

    for (UINT i = 0; i < cSubDestRects; i++)
    {
        const CMILSurfaceRect &rc = prgSubDestRects[i];
        if (rc.right > rc.left && rc.bottom > rc.top)
        {
            CMILSurfaceRect rcInflated, rcTexture;
            TransformDeviceSpaceBoundsToInflatedDeviceSpaceBounds(uAlignment, 1, uInflate, uWidth, uHeight, rc,
                                                                  &rcInflated);
            TransformDeviceSpaceBoundsToTextureSpaceBounds(m_vecOrigin, rcInflated, &rcTexture);
            POINT ptDest = {rcTexture.left, rcTexture.top};
            hr = UpdateSourceRect(rcInflated, &ptDest, pRenderTarget);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 790);
                return hr;
            }
        }
    }
    return hr;
}

// 0x7FF4E15D0D0 CHwDestinationTexture::Contains
// Whether the last copy covers rcDestRect inflated by uInflate (aligned to 4); an empty rectangle is covered.
HRESULT CHwDestinationTexture::Contains(const CHwSurfaceRenderTarget *pRenderTarget, const CMILSurfaceRect &rcDestRect,
                                        UINT, UINT, UINT uInflate, bool *pfContains) const
{
    UINT uWidth = 0, uHeight = 0;
    HRESULT hr = pRenderTarget->GetSize(&uWidth, &uHeight);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 153);
        return hr;
    }
    CMILSurfaceRect rc;
    CalculateSourceRect(uWidth, uHeight, rcDestRect, 4, 1, uInflate, &rc);
    *pfContains = rc.right <= rc.left || rc.bottom <= rc.top ||
                  (rc.left >= m_rcSource.left && rc.top >= m_rcSource.top && rc.right <= m_rcSource.right &&
                   rc.bottom <= m_rcSource.bottom);
    return hr;
}
