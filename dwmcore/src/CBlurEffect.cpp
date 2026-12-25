// docs/CBlurEffect.md

#include "CBlurEffect.h"
#include "CCapturedGlassColorizationParameters.h"
#include "CD3DDeviceLevel1.h"
#include "CD3DSurface.h"
#include "CD3DVidMemOnlyTexture.h"
#include "CHwRenderStateManager.h"
#include "D3DHelpers.h"
#include "Instrumentation.h"
#include "MILMatrix3x2.h"
#include "MilMath.h"
#include <math.h>
#include <string.h>

// The device's shaders and sampler the blur uses (CHwSurfaceRenderTargetSharedData's tables).
static const UINT c_uBlurVertexShader = 0;
static const UINT c_uBlurFirstPassPixelShader = 3;
static const UINT c_uBlurSecondPassPixelShader = 5;
static const UINT c_uBlurSampler = 4;

// 0x7FF4E1058B8 CBlurEffect::CBlurEffect
// The vertices and coordinates are left uninitialized.
CBlurEffect::CBlurEffect()
    : m_pBufferTexture(nullptr), m_pBufferSurface(nullptr), m_pVertexShader(nullptr), m_pFirstPassPixelShader(nullptr),
      m_pSecondPassPixelShader(nullptr), m_pDevice(nullptr), m_uBufferWidth(0), m_uBufferHeight(0),
      m_fmtBuffer(DXGI_FORMAT_UNKNOWN), m_bufferColorSpace(ColorSpace_Unknown), m_fSamplesValid(FALSE),
      m_uWidthDivisor(4)
{
    memset(m_rgBufferCache, 0, sizeof(m_rgBufferCache));
}

// 0x7FF4E118714 CBlurEffect::~CBlurEffect
CBlurEffect::~CBlurEffect()
{
    if (m_pVertexShader)
        m_pVertexShader->Release();
    if (m_pFirstPassPixelShader)
        m_pFirstPassPixelShader->Release();
    if (m_pSecondPassPixelShader)
        m_pSecondPassPixelShader->Release();
    for (UINT i = 0; i < c_cBlurBufferCache; ++i)
    {
        if (m_rgBufferCache[i].pSurface)
            m_rgBufferCache[i].pSurface->Release();
        if (m_rgBufferCache[i].pTexture)
            m_rgBufferCache[i].pTexture->Release();
    }
    m_pBufferTexture = nullptr;
    m_pBufferSurface = nullptr;
}

// 0x7FF4E1057E0 CBlurEffect::Create
HRESULT CBlurEffect::Create(CD3DDeviceLevel1 *pDevice, CBlurEffect **ppEffect)
{
    HRESULT hr = S_OK;
    *ppEffect = nullptr;
    CBlurEffect *pEffect = HeapNew<CBlurEffect>();
    if (pEffect)
    {
        pEffect->AddRef();
        pEffect->Init(pDevice);
        *ppEffect = pEffect;
    }
    else
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 402);
    }
    return hr;
}

// 0x7FF4E105864 CBlurEffect::Init
// The shaders are the device's common shaders (loaded by InitCommonShaders).
void CBlurEffect::Init(CD3DDeviceLevel1 *pDevice)
{
    m_pDevice = pDevice;
    m_pVertexShader = pDevice->GetCachedVertexShader(c_uBlurVertexShader);
    m_pFirstPassPixelShader = pDevice->GetCachedPixelShader(c_uBlurFirstPassPixelShader);
    m_pSecondPassPixelShader = pDevice->GetCachedPixelShader(c_uBlurSecondPassPixelShader);
    m_pVertexShader->AddRef();
    m_pFirstPassPixelShader->AddRef();
    m_pSecondPassPixelShader->AddRef();
}

// 0x7FF4E0C9E18 CBlurEffect::GetBlurredResult
void CBlurEffect::GetBlurredResult(CD3DVidMemOnlyTexture **ppTexture)
{
    *ppTexture = m_pBufferTexture;
    m_pBufferTexture->AddRef();
}

// 0x7FF4E0CB15C CBlurEffect::SetupBlurBuffer
// The accumulation texture is the source's width / m_uWidthDivisor and its height, at least 1.
// BUG FIX: the original rounds the width down, and stretches the blur over the source: up to 3 pixels (its width modulo 4)
// too far right at the right end of a source whose width is no multiple of 4 (a glass area that reaches the edge of a
// screen 1366 wide, and every later one in the same pooled texture). OpenDWM rounds up, and both passes scale by exactly
// m_uWidthDivisor.
// OpenDWM keeps a small LRU cache so alternating between full-screen glass and window-backdrop layers (UWP acrylic)
// reuses textures without recreating them every frame.
HRESULT CBlurEffect::SetupBlurBuffer(DXGI_FORMAT fmt, ColorSpace colorSpace, UINT uWidth, UINT uHeight)
{
    HRESULT hr = S_OK;
    m_uSourceWidth = uWidth ? uWidth : 1;
    UINT uBufferWidth = (m_uSourceWidth + m_uWidthDivisor - 1) / m_uWidthDivisor;
    UINT uBufferHeight = uHeight ? uHeight : 1;

    if (m_pBufferTexture && uBufferWidth == m_uBufferWidth && uBufferHeight == m_uBufferHeight && fmt == m_fmtBuffer &&
        colorSpace == m_bufferColorSpace)
    {
        m_rgBufferCache[0].dwLastUsed = GetTickCount();
        return hr;
    }

    for (UINT i = 0; i < c_cBlurBufferCache; ++i)
    {
        BlurBufferSlot &slot = m_rgBufferCache[i];
        if (slot.pTexture && slot.uWidth == uBufferWidth && slot.uHeight == uBufferHeight && slot.fmt == fmt &&
            slot.colorSpace == colorSpace)
        {
            BlurBufferSlot found = slot;
            for (UINT j = i; j > 0; --j)
                m_rgBufferCache[j] = m_rgBufferCache[j - 1];
            m_rgBufferCache[0] = found;
            m_rgBufferCache[0].dwLastUsed = GetTickCount();
            m_pBufferTexture = found.pTexture;
            m_pBufferSurface = found.pSurface;
            m_uBufferWidth = found.uWidth;
            m_uBufferHeight = found.uHeight;
            m_fmtBuffer = found.fmt;
            m_bufferColorSpace = found.colorSpace;
            return hr;
        }
    }

    m_uBufferWidth = 0;
    m_uBufferHeight = 0;
    m_fmtBuffer = DXGI_FORMAT_UNKNOWN;
    m_bufferColorSpace = ColorSpace_Unknown;
    m_pBufferTexture = nullptr;
    m_pBufferSurface = nullptr;

    CD3DVidMemOnlyTexture *pTexture = nullptr;
    CD3DSurface *pSurface = nullptr;
    D3D10_TEXTURE2D_DESC desc;
    PopulateSurfaceDesc(uBufferWidth, uBufferHeight, fmt, D3D10_USAGE_DEFAULT,
                        D3D10_BIND_SHADER_RESOURCE | D3D10_BIND_RENDER_TARGET, 0, &desc);
    hr = CD3DVidMemOnlyTexture::Create(&desc, false, m_pDevice, &pTexture, nullptr);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 526);
        return hr;
    }
    hr = pTexture->GetD3DSurfaceLevel(0, &pSurface);
    if (FAILED(hr))
    {
        pTexture->Release();
        DoStackCapture(hr, 528);
        return hr;
    }

    BlurBufferSlot &evict = m_rgBufferCache[c_cBlurBufferCache - 1];
    if (evict.pSurface)
        evict.pSurface->Release();
    if (evict.pTexture)
        evict.pTexture->Release();
    for (UINT j = c_cBlurBufferCache - 1; j > 0; --j)
        m_rgBufferCache[j] = m_rgBufferCache[j - 1];

    m_rgBufferCache[0].pTexture = pTexture;
    m_rgBufferCache[0].pSurface = pSurface;
    m_rgBufferCache[0].uWidth = pSurface->m_desc.Width;
    m_rgBufferCache[0].uHeight = pSurface->m_desc.Height;
    m_rgBufferCache[0].fmt = fmt;
    m_rgBufferCache[0].colorSpace = colorSpace;
    m_rgBufferCache[0].dwLastUsed = GetTickCount();

    m_pBufferTexture = pTexture;
    m_pBufferSurface = pSurface;
    m_uBufferWidth = pSurface->m_desc.Width;
    m_uBufferHeight = pSurface->m_desc.Height;
    m_fmtBuffer = fmt;
    m_bufferColorSpace = colorSpace;
    return hr;
}

bool CBlurEffect::ReleaseUnused(DWORD ms)
{
    // The slots are in order of use: the unused ones are the last ones.
    for (UINT i = c_cBlurBufferCache; i > 0; --i)
    {
        BlurBufferSlot &slot = m_rgBufferCache[i - 1];
        if (!slot.pTexture)
            continue;
        if (GetTickCount() - slot.dwLastUsed < ms)
            return true;
        slot.pSurface->Release();
        slot.pTexture->Release();
        memset(&slot, 0, sizeof(slot));
    }
    m_pBufferTexture = nullptr;     // slot 0's: SetupBlurBuffer makes a new one
    m_pBufferSurface = nullptr;
    return false;
}

// 0x7FF4E1053A4 CBlurEffect::GenerateGaussianSampleOffsetsAndWeights
// Taps -7..7 (the radius is ceil(6.9) whatever sigma is) weighted e^(-x^2 / 2 sigma^2) / sqrt(2 pi sigma^2).
HRESULT CBlurEffect::GenerateGaussianSampleOffsetsAndWeights(float flSigma)
{
    float flSigmaSquared = flSigma * flSigma;
    m_samples.ResetSamples((UINT)(__int64)ceilf(6.8999996f));
    if (m_samples.GetRadius() + 1 > CHw1DConvolutionFilterSampleCalculator::c_cMaxSamples)
        return E_INVALIDARG;

    float flPosition;
    if (m_samples.GetNextSamplePositionForWeightSetting(&flPosition))
    {
        float flTwoSigmaSquared = flSigmaSquared * 2.0f;
        float flScale = 1.0f / sqrtf(flSigmaSquared * 6.2831855f);
        do
        {
            float flExponent = flPosition * flPosition * -1.0f / flTwoSigmaSquared;
            double weight = GpRealInstrinsics::Pow(2.718281828459045, (double)flExponent) * (double)flScale;
            m_samples.SetInputSampleWeight((float)weight);
        } while (m_samples.GetNextSamplePositionForWeightSetting(&flPosition));
    }
    return S_OK;
}

// 0x7FF4E0CA130 CBlurEffect::SetupInitialState
// Prepares the first pass: samples for sigma (kept while it is unchanged), the accumulation texture as target, the
// source as texture 0, the shaders and the constants; no rectangle yet.
HRESULT CBlurEffect::SetupInitialState(float flSigma, const CCapturedGlassColorizationParameters *pColorization,
                                       ID3D10ShaderResourceView *pSource)
{
    HRESULT hr = S_OK;
    if (!m_fSamplesValid || m_flSigma != flSigma)
    {
        hr = GenerateGaussianSampleOffsetsAndWeights(flSigma);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1154);
            return hr;
        }
        m_flSigma = flSigma;
        m_fSamplesValid = TRUE;
    }
    SetInitalAccumulationBufferDeviceState(pSource, m_pBufferSurface);
    SetCommonDeviceState();
    SendSampleWeightsAndBlendColorToDevice(m_samples.GetRadius() + 1, pColorization);
    m_cRects = 0;
    return hr;
}

// 0x7FF4E0CA74C CBlurEffect::SetInitalAccumulationBufferDeviceState
void CBlurEffect::SetInitalAccumulationBufferDeviceState(ID3D10ShaderResourceView *pSource, CD3DSurface *pTarget)
{
    CMILSurfaceRect rcClip(0, 0, (int)pTarget->m_desc.Width, (int)pTarget->m_desc.Height);
    m_pDevice->SetRenderTarget(pTarget);
    m_pDevice->SetClipRect(&rcClip);
    m_pDevice->SetD3DTexture(0, pSource);
}

// 0x7FF4E0C9BC0 CBlurEffect::SetCommonDeviceState
void CBlurEffect::SetCommonDeviceState()
{
    m_pDevice->SetAlphaBlendMode(BlendModeType::Copy, nullptr);
    CHwRenderStateManager *pManager = m_pDevice->GetRenderStateManager();
    pManager->Set2DTransformForVertexShader(0);
    if (pManager->GetVertexShader() != m_pVertexShader)
        pManager->ForceSetVertexShader(m_pVertexShader);
    ID3D10InputLayout *pLayout = m_pDevice->GetInputLayout(VertexType::XYZDUV8);
    if (pManager->GetInputLayout() != pLayout)
        pManager->ForceSetInputLayout(pLayout);
    ID3D10SamplerState *pSampler = m_pDevice->GetSamplerState(c_uBlurSampler);
    D3D10ShaderSamplersState samplers = { 1, &pSampler };
    if (!pManager->GetSamplers().IsSameAs(samplers))
        pManager->ForceSetPSSamplers(&samplers);
    if (pManager->GetPixelShader() != m_pFirstPassPixelShader)
        pManager->ForceSetPixelShader(m_pFirstPassPixelShader);
}

// 0x7FF4E0CA1CC CBlurEffect::SendSampleWeightsAndBlendColorToDevice
// c0..c7: the sample weights (0 beyond cSamples); c8: the afterglow colour (sRGB); c9: (opacity term, 0, 0, 0);
// c10: the glass colour of the buffer's colour space. For another colour space the binary passes an uninitialized
// pointer for c8 and c10; here they get the sRGB colours.
void CBlurEffect::SendSampleWeightsAndBlendColorToDevice(int cSamples,
                                                         const CCapturedGlassColorizationParameters *pColorization)
{
    CHwRenderStateManager *pManager = m_pDevice->GetRenderStateManager();
    const float *pWeights = m_samples.GetWeights();
    UINT uRegister = 0;
    for (int i = 0; i < (int)c_cSamples; i++, uRegister++)
    {
        float rgConstant[4];
        if (i >= cSamples)
        {
            rgConstant[0] = rgConstant[1] = rgConstant[2] = rgConstant[3] = 0.0f;
        }
        else
        {
            rgConstant[0] = rgConstant[1] = rgConstant[2] = rgConstant[3] = pWeights[i];
        }
        pManager->SetPixelShaderConstantF(uRegister, rgConstant, 1);
    }

    const float *pGlass = m_bufferColorSpace == ColorSpace_scRGB ? pColorization->m_glassScRGB
                                                                 : pColorization->m_glassSRGB;
    pManager->SetPixelShaderConstantF(uRegister, pColorization->m_afterglowSRGB, 1);
    uRegister++;
    float rgOpacity[4] = { pColorization->m_opacityTerm, 0.0f, 0.0f, 0.0f };
    pManager->SetPixelShaderConstantF(uRegister, rgOpacity, 1);
    pManager->SetPixelShaderConstantF(uRegister + 1, pGlass, 1);
}

// 0x7FF4E0CB050 CBlurEffect::AddRectForBlur
// rcBuffer: the rectangle in source texels (its x is scaled to the buffer); rcTextureCoordinates: the same in the
// source's texture coordinates.
void CBlurEffect::AddRectForBlur(const CMilRectL &rcBuffer, const CMilRectF &rcTextureCoordinates)
{
    CalculateAccumulationBufferMesh(rcBuffer, m_cRects);
    CalculateAccumulationBufferTextureCoordinates(rcTextureCoordinates, m_cRects);
    m_cRects++;
}

// 0x7FF4E0C9CAC CBlurEffect::CalculateAccumulationBufferMesh
// Two triangles (left-bottom, left-top, right-top; left-bottom, right-top, right-bottom), x divided by m_uWidthDivisor, z 0.5,
// white.
void CBlurEffect::CalculateAccumulationBufferMesh(const CMilRectL &rc, UINT uRect)
{
    static const BYTE c_rgCorners[c_cVerticesPerRect][2] = {{0, 3}, {0, 1}, {2, 1}, {0, 3}, {2, 1}, {2, 3}};
    const LONG *pCoords = &rc.left;
    const float flScale = 1.0f / (float)m_uWidthDivisor;
    for (UINT i = 0; i < c_cVerticesPerRect; i++)
    {
        CD3DVertexXYZDUV8 &vertex = m_rgVertices[c_cVerticesPerRect * uRect + i];
        vertex.X = (float)pCoords[c_rgCorners[i][0]] * flScale;
        vertex.Y = (float)pCoords[c_rgCorners[i][1]];
        vertex.Z = 0.5f;
        vertex.Diffuse = 0xFFFFFFFF;
    }
}

// 0x7FF4E0CB08C CBlurEffect::CalculateAccumulationBufferTextureCoordinates
void CBlurEffect::CalculateAccumulationBufferTextureCoordinates(const CMilRectF &rc, UINT uRect)
{
    static const BYTE c_rgCorners[c_cVerticesPerRect][2] = {{0, 3}, {0, 1}, {2, 1}, {0, 3}, {2, 1}, {2, 3}};
    const float *pCoords = &rc.left;
    for (UINT i = 0; i < c_cVerticesPerRect; i++)
    {
        D2DVector2 &uv = m_rgBaseUV[c_cVerticesPerRect * uRect + i];
        uv.x = pCoords[c_rgCorners[i][0]];
        uv.y = pCoords[c_rgCorners[i][1]];
    }
}

// 0x7FF4E0CAF78 CBlurEffect::CalculateAccumulationBufferSampleCoordinates
// Each sample's coordinates are the base ones moved horizontally by (offset - 0.5) source texels: the middle of 4 source texels is between two of them, and the samples start from a texel's
// centre. At full width a buffer texel's middle is one already, and nothing is taken off.
void CBlurEffect::CalculateAccumulationBufferSampleCoordinates(BlurDirection, UINT cSamples)
{
    float flTexel = 1.0f / (float)m_uSourceWidth;
    float flToCentre = m_uWidthDivisor > 1 ? g_fTranslucent_Draw_Scale : 0.0f;
    const float *pOffsets = m_samples.GetOffsets();
    for (UINT i = 0; i < cSamples; i++)
        SetAccumulationBufferMeshToOffsetedTextureCoordinates(i, (pOffsets[i] - flToCentre) * flTexel, 0.0f);
}

// 0x7FF4E0CAFF0 CBlurEffect::SetAccumulationBufferMeshToOffsetedTextureCoordinates
// Sets the coordinate set iSample of all 24 vertices.
void CBlurEffect::SetAccumulationBufferMeshToOffsetedTextureCoordinates(int iSample, float flOffsetU, float flOffsetV)
{
    for (UINT i = 0; i < c_cMaxRects * c_cVerticesPerRect; i++)
    {
        m_rgVertices[i].UV[iSample][0] = flOffsetU + m_rgBaseUV[i].x;
        m_rgVertices[i].UV[iSample][1] = flOffsetV + m_rgBaseUV[i].y;
    }
}

// 0x7FF4E0CAF04 CBlurEffect::BlurRectsIntoBuffer
// The first (horizontal) pass of the rectangles into the accumulation texture.
// OpenDWM: with pieces (in source texels) only those are drawn. Each draws every rectangle, whole, under a scissor: a
// texel that is drawn has the value it would have without them, to the bit. (The scissor test is in the rasterizer
// state of the caller's EnsureState; without it the pixels are the same, and nothing is saved.)
HRESULT CBlurEffect::BlurRectsIntoBuffer(BlurDirection, const CMILSurfaceRect *prgPieces, UINT cPieces)
{
    m_direction = BlurDirection_Horizontal;
    CalculateAccumulationBufferSampleCoordinates(BlurDirection_Horizontal, m_samples.GetRadius() + 1);
    m_pDevice->GetRenderStateManager()->UpdateConstantBuffers();
    HRESULT hr = S_OK;
    for (UINT i = 0; i < (cPieces ? cPieces : 1); i++)
    {
        if (cPieces)
        {
            const CMILSurfaceRect &rc = prgPieces[i];
            CMILSurfaceRect rcClip(rc.left / (int)m_uWidthDivisor, rc.top,
                                   (rc.right + (int)m_uWidthDivisor - 1) / (int)m_uWidthDivisor, rc.bottom);
            if (m_pDevice->SetClipRect(&rcClip) != S_OK)
                continue;       // nothing of it in the texture
        }
        hr = m_pDevice->DrawPrimitiveUP(D3D10_PRIMITIVE_TOPOLOGY_TRIANGLELIST, m_rgVertices,
                                        c_cVerticesPerRect * m_cRects, sizeof(CD3DVertexXYZDUV8));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 856);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E0CAB34 CBlurEffect::SetupToBlurFromBuffer
// The second pass's shaders (the accumulation texture is set as texture 0 by CHwBlurShader).
void CBlurEffect::SetupToBlurFromBuffer()
{
    CHwRenderStateManager *pManager = m_pDevice->GetRenderStateManager();
    if (pManager->GetVertexShader() != m_pVertexShader)
        pManager->ForceSetVertexShader(m_pVertexShader);
    if (pManager->GetPixelShader() != m_pSecondPassPixelShader)
        pManager->ForceSetPixelShader(m_pSecondPassPixelShader);
    pManager->UpdateConstantBuffers();
}

// 0x7FF4E0CAC04 CBlurEffect::SetupVertexBuffer
// The second pass's texture coordinates: coordinate set i is the device-to-texture transform moved by sample i's
// offset in buffer texels, vertically (m_direction is the first pass's, horizontal = 0).
HRESULT CBlurEffect::SetupVertexBuffer(const MILMatrix3x2 *pmatTransform, CHwVertexBuffer::Builder *pBuilder)
{
    HRESULT hr = S_OK;
    // The transform is to the source's coordinates; the accumulation texture may reach past the source.
    const float flScale = (float)m_uSourceWidth / (float)(m_uWidthDivisor * m_uBufferWidth);
    MILMatrix3x2 mat = *pmatTransform;
    mat.m_11 *= flScale;
    mat.m_21 *= flScale;
    mat.m_dx *= flScale;
    const float flOriginX = mat.m_dx;
    const float *pOffsets = m_samples.GetOffsets();
    float flTexelU = 1.0f / (float)(int)m_uBufferWidth;
    float flTexelV = 1.0f / (float)(int)m_uBufferHeight;
    for (UINT i = 0; i < c_cSamples; i++)
    {
        if (m_direction != BlurDirection_Horizontal)
            mat.m_dx = flTexelU * pOffsets[i] + flOriginX;
        else
            mat.m_dy = flTexelV * pOffsets[i] + pmatTransform->m_dy;
        hr = pBuilder->SetTextureMapping(i, 0xFFFFFFFF, &mat);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 906);
            break;
        }
    }
    return hr;
}
