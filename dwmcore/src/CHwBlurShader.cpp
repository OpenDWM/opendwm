// docs/CHwBlurShader.md

#include "CHwBlurShader.h"
#include "CBlurEffect.h"
#include "CCommonRegistryData.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DSurface.h"
#include "CD3DVidMemOnlyTexture.h"
#include "CHwDestinationTexture.h"
#include "CHwSurfaceRenderTarget.h"
#include "Instrumentation.h"
#include <math.h>

// 0x7FF4E105060 CHwBlurShader::CHwBlurShader
CHwBlurShader::CHwBlurShader(CD3DDeviceLevel1 *pDevice) : CHwShader(pDevice), m_pBlurEffect(nullptr)
{
    m_cPasses = 1;
}

// 0x7FF4E1185A0 CHwBlurShader::~CHwBlurShader
CHwBlurShader::~CHwBlurShader()
{
    if (m_pBlurEffect)
        m_pBlurEffect->Release();
}

// 0x7FF4E1056B0 CHwBlurShader::Create
HRESULT CHwBlurShader::Create(CD3DDeviceLevel1 *pDevice, CHwBlurShader **ppShader)
{
    HRESULT hr;
    *ppShader = nullptr;
    CHwBlurShader *pShader = HeapNew<CHwBlurShader>(pDevice);
    if (!pShader)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 756);
        return hr;
    }
    pShader->AddRef();
    hr = pShader->Init();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 760);
        pShader->Release();
    }
    else
    {
        *ppShader = pShader;
    }
    return hr;
}

// 0x7FF4E105740 CHwBlurShader::Init
HRESULT CHwBlurShader::Init()
{
    HwShaderPassInfo pass = {0, 0};
    HRESULT hr = AddPass(pass);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 790);
        return hr;
    }
    CBlurEffect *pEffect = nullptr;
    hr = CBlurEffect::Create(m_pDevice, &pEffect);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 792);
        if (pEffect)
            pEffect->Release();
        return hr;
    }
    m_pBlurEffect = pEffect;
    return hr;
}

// 0x7FF4E0C9B2C CHwBlurShader::Begin
HRESULT CHwBlurShader::Begin(CHwSurfaceRenderTarget *, const CMilRectL &rcRenderBounds, bool)
{
    m_rcRenderBounds = rcRenderBounds;
    return S_OK;
}

// 0x7FF4E0CAB8C CHwBlurShader::CreateCompatibleVertexBufferBuilder
// An XYZDUV8 builder whose 8 coordinate sets are the second pass's sample positions.
HRESULT CHwBlurShader::CreateCompatibleVertexBufferBuilder(MilVertexFormat mvfIn,
                                                           MilVertexFormatAttribute mvfaAntiAliasScaleLocation,
                                                           CBufferDispenser *pBufferDispenser,
                                                           CHwVertexBuffer::Builder **ppBuilder)
{
    HRESULT hr = CHwVertexBuffer::Builder::Create(mvfIn, MILVFAttrXYZ | MILVFAttrDiffuse | MILVFAttrUV8,
                                                  mvfaAntiAliasScaleLocation, nullptr, m_pDevice, pBufferDispenser,
                                                  ppBuilder);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 614);
        return hr;
    }
    hr = m_pBlurEffect->SetupVertexBuffer(&m_matDeviceToBuffer, *ppBuilder);
    if (FAILED(hr))
        DoStackCapture(hr, 617);
    return hr;
}

// 0x7FF4E0CAAC0 CHwBlurShader::SetupPassVirtual
// The second pass: the accumulation texture as texture 0 and the second pass's shaders.
HRESULT CHwBlurShader::SetupPassVirtual(IGeometryGenerator *, CHwPipeline *, VertexType::Enum *, UINT)
{
    CD3DVidMemOnlyTexture *pTexture = nullptr;
    m_pBlurEffect->GetBlurredResult(&pTexture);
    HRESULT hr = m_pDevice->SetTexture(0, pTexture);
    if (FAILED(hr))
        DoStackCapture(hr, 560);
    else
        m_pBlurEffect->SetupToBlurFromBuffer();
    if (pTexture)
        pTexture->Release();
    return hr;
}

// 0x7FF4E0CB12C CHwBlurShader::SetupBuffers
HRESULT CHwBlurShader::SetupBuffers(DXGI_FORMAT fmt, ColorSpace colorSpace, UINT uWidth, UINT uHeight)
{
    HRESULT hr = m_pBlurEffect->SetupBlurBuffer(fmt, colorSpace, uWidth, uHeight);
    if (FAILED(hr))
        DoStackCapture(hr, 825);
    return hr;
}

// 0x7FF4E0CAD00 CHwBlurShader::BlurFirstStageIntoIntermediate
// The first pass of each non-empty rectangle of the 4, inflated by the blur radius (7) within the target, from the
// source surface into the accumulation texture.
// OpenDWM: pieces (at most c_cMaxPieces, device pixels) are the parts of the rectangles that the second pass will draw;
// with them only their surroundings are blurred. None: all of the rectangles.
HRESULT CHwBlurShader::BlurFirstStageIntoIntermediate(DXGI_FORMAT fmt, ColorSpace colorSpace,
                                                      const CMILSurfaceRect *prgRects,
                                                      const CCapturedGlassColorizationParameters *pColorization,
                                                      const BlurParameters &parameters,
                                                      CHwSurfaceRenderTarget *pRenderTarget,
                                                      const CMILSurfaceRect *prgPieces, UINT cPieces)
{
    ID3D10ShaderResourceView *pSource = parameters.pSource->m_pShaderResourceView;
    UINT uInflate = (UINT)(__int64)ceilf(6.8999996f);
    m_matDeviceToBuffer = parameters.matDeviceToBuffer;

    UINT uWidth, uHeight;
    HRESULT hr = pRenderTarget->GetSize(&uWidth, &uHeight);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 681);
        return hr;
    }
    hr = SetupBuffers(fmt, colorSpace, parameters.pSource->m_desc.Width, parameters.pSource->m_desc.Height);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 686);
        return hr;
    }
    hr = m_pBlurEffect->SetupInitialState(CCommonRegistryData::BlurSigma(), pColorization, pSource);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 690);
        return hr;
    }

    for (UINT i = 0; i < 4; i++)
    {
        const CMILSurfaceRect &rc = prgRects[i];
        if (rc.right > rc.left && rc.bottom > rc.top)
        {
            CMILSurfaceRect rcInflated, rcTexture;
            CHwDestinationTexture::TransformDeviceSpaceBoundsToInflatedDeviceSpaceBounds(1, 1, uInflate, uWidth,
                                                                                         uHeight, rc, &rcInflated);
            CHwDestinationTexture::TransformDeviceSpaceBoundsToTextureSpaceBounds(parameters.vecOrigin, rcInflated,
                                                                                  &rcTexture);
            // At the source's right edge, all of the accumulation texture's last texel (the source is clamped there).
            const int cDivisor = (int)m_pBlurEffect->m_uWidthDivisor;
            if (rcTexture.right == (int)parameters.pSource->m_desc.Width && rcTexture.right % cDivisor)
            {
                rcInflated.right += cDivisor - rcTexture.right % cDivisor;
                rcTexture.right += cDivisor - rcTexture.right % cDivisor;
            }
            CMilRectL rcDevice(rcInflated.left, rcInflated.top, rcInflated.right, rcInflated.bottom);
            CMilRectF rcTextureCoordinates;
            CHwDestinationTexture::TransformDeviceSpaceToTextureCoordinates(parameters.vecOrigin,
                                                                            parameters.vecTexelSize, rcDevice,
                                                                            &rcTextureCoordinates);
            CMilRectL rcBuffer(rcTexture.left, rcTexture.top, rcTexture.right, rcTexture.bottom);
            m_pBlurEffect->AddRectForBlur(rcBuffer, rcTextureCoordinates);
        }
    }

    // A texel more than the rectangles' own reach, against rounding.
    CMILSurfaceRect rgPieces[c_cMaxPieces];
    for (UINT i = 0; i < cPieces; i++)
    {
        CMILSurfaceRect rcInflated;
        CHwDestinationTexture::TransformDeviceSpaceBoundsToInflatedDeviceSpaceBounds(1, 1, uInflate + 1, uWidth, uHeight,
                                                                                     prgPieces[i], &rcInflated);
        CHwDestinationTexture::TransformDeviceSpaceBoundsToTextureSpaceBounds(parameters.vecOrigin, rcInflated,
                                                                              &rgPieces[i]);
    }

    hr = m_pBlurEffect->BlurRectsIntoBuffer(BlurDirection_Horizontal, rgPieces, cPieces);
    if (FAILED(hr))
        DoStackCapture(hr, 721);
    return hr;
}
