// docs/CHwSurfaceRenderTargetSharedData.md

#include "CHwSurfaceRenderTargetSharedData.h"
#include "CD3DDeviceLevel1.h"
#include "CHwDestinationTexturePool.h"
#include "CHwColorComponentSource.h"
#include "CHwColorTransformColorSource.h"
#include "CHwPipeline.h"
#include "CHwPipelineShader.h"
#include "CHwShaderCache.h"
#include "CBrushRealizer.h"
#include "CHwBlurShader.h"
#include "CHwCacheablePoolBrush.h"
#include "CHwDestinationTexture.h"
#include "CHwDiffuseShader.h"
#include "CMILBrushBitmap.h"
#include "CMILBrushGradient.h"
#include "IMILEffectList.h"
#include "Instrumentation.h"
#include "ShaderFunctions.h"

#include "StateTables.inc"

// OpenDWM: BlendModeType's states past the original's: DirectComposition's (10240's g_rgBlendModes 21 and 22) and the
// layer's restore without alpha.
static const D3D10_BLEND_DESC c_rgOpenDwmBlendModes[c_cOpenDwmBlendModes] =
{
    {FALSE, {TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE}, D3D10_BLEND_INV_DEST_COLOR, D3D10_BLEND_INV_SRC_ALPHA,
     D3D10_BLEND_OP_ADD, D3D10_BLEND_ZERO, D3D10_BLEND_ONE, D3D10_BLEND_OP_ADD, {0xF, 0xF, 0xF, 0xF, 0xF, 0xF, 0xF, 0xF}},
    {FALSE, {TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE}, D3D10_BLEND_ONE, D3D10_BLEND_ONE, D3D10_BLEND_OP_MIN,
     D3D10_BLEND_ONE, D3D10_BLEND_ONE, D3D10_BLEND_OP_MIN, {0x7, 0x7, 0x7, 0x7, 0x7, 0x7, 0x7, 0x7}},
    {FALSE, {TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE, TRUE}, D3D10_BLEND_SRC_ALPHA, D3D10_BLEND_INV_SRC_ALPHA,
     D3D10_BLEND_OP_ADD, D3D10_BLEND_SRC_ALPHA, D3D10_BLEND_INV_SRC_ALPHA, D3D10_BLEND_OP_ADD,
     {0x7, 0x7, 0x7, 0x7, 0x7, 0x7, 0x7, 0x7}},
};

// 0x7FF4E1049C0 CHwSurfaceRenderTargetSharedData::CHwSurfaceRenderTargetSharedData
// The input layouts and m_reservedAA0 rely on the device's AllocClear.
CHwSurfaceRenderTargetSharedData::CHwSurfaceRenderTargetSharedData()
    : m_reservedArray0(nullptr, 0), m_reservedArray1(nullptr, 0)
{
    m_index = 0xFFFFFFFF;
    m_pDevice = nullptr;
    m_pScratchDrawBitmapBrush = nullptr;
    m_pBlurShader = nullptr;
    m_pDestinationTexturePool = nullptr;
    m_pReservedA78 = nullptr;
    m_pShaderCache = nullptr;
    m_pReservedF68 = nullptr;
    m_pColorTransformSource = nullptr;
    memset(m_rgpBlendStates, 0, sizeof(m_rgpBlendStates));
    memset(m_rgpOpenDwmBlendStates, 0, sizeof(m_rgpOpenDwmBlendStates));
    memset(m_rgpSamplerStates, 0, sizeof(m_rgpSamplerStates));
    m_rgpRasterizerStates[0] = nullptr;
    m_rgpRasterizerStates[1] = nullptr;
    m_rgpRasterizerStates[2] = nullptr;
    m_rgpRasterizerStates[3] = nullptr;
    memset(m_rgpVertexShaders, 0, sizeof(m_rgpVertexShaders));
    memset(m_rgpPixelShaders, 0, sizeof(m_rgpPixelShaders));
}

// 0x7FF4E117BA0 CHwSurfaceRenderTargetSharedData::~CHwSurfaceRenderTargetSharedData
CHwSurfaceRenderTargetSharedData::~CHwSurfaceRenderTargetSharedData()
{
    if (m_pScratchDrawBitmapBrush)
        m_pScratchDrawBitmapBrush->Release();
    if (m_pBlurShader)
        m_pBlurShader->Release();
    // m_pReservedA78 and m_pReservedF68 are released here in the binary but never set.
    if (m_pShaderCache)
        m_pShaderCache->Release();
    if (m_pColorTransformSource)
        m_pColorTransformSource->Release();
    if (m_pColorComponentSource)
        m_pColorComponentSource->Release();
    if (m_pDestinationTexturePool)
        m_pDestinationTexturePool->Release();

    for (UINT i = 0; i < c_cBlendModes; i++)
    {
        if (m_rgpBlendStates[i])
            m_rgpBlendStates[i]->Release();
    }
    for (ID3D10BlendState *pState : m_rgpOpenDwmBlendStates)
    {
        if (pState)
            pState->Release();
    }
    for (UINT i = 0; i < c_cSamplerModes; i++)
    {
        if (m_rgpSamplerStates[i])
            m_rgpSamplerStates[i]->Release();
    }
    for (UINT i = 0; i < c_cRasterizerModes; i++)
    {
        if (m_rgpRasterizerStates[i])
            m_rgpRasterizerStates[i]->Release();
    }
    for (UINT i = 0; i < VertexType::Count; i++)
    {
        if (m_rgpInputLayouts[i])
            m_rgpInputLayouts[i]->Release();
    }
    for (UINT i = 0; i < c_cVertexShaders; i++)
    {
        if (m_rgpVertexShaders[i])
            m_rgpVertexShaders[i]->Release();
    }
    for (UINT i = 0; i < c_cPixelShaders; i++)
    {
        if (m_rgpPixelShaders[i])
            m_rgpPixelShaders[i]->Release();
    }
}

// 0x7FF4E0BB4BC CHwSurfaceRenderTargetSharedData::ResetPerPrimitiveResourceUsage
void CHwSurfaceRenderTargetSharedData::ResetPerPrimitiveResourceUsage()
{
    m_solidColorTextureSourcePool.ResetUsage();
}

// 0x7FF4E103834 CHwSurfaceRenderTargetSharedData::InitSharedData
HRESULT CHwSurfaceRenderTargetSharedData::InitSharedData(CD3DDeviceLevel1 *pDevice)
{
    m_pDevice = pDevice;
    HRESULT hr = m_brushPool.Init(pDevice);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 180);
        return hr;
    }
    hr = m_solidColorTextureSourcePool.Init(pDevice);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 182);
        return hr;
    }
    hr = CHwDestinationTexturePool::Create(pDevice, &m_pDestinationTexturePool);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 185);
        return hr;
    }
    hr = InitColorComponentSource();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 187);
        return hr;
    }
    hr = InitStateObjects();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 189);
        return hr;
    }
    hr = InitCommonShaders();
    if (FAILED(hr))
        DoStackCapture(hr, 191);
    return hr;
}

// 0x7FF4E104B28 CHwSurfaceRenderTargetSharedData::InitColorComponentSource
HRESULT CHwSurfaceRenderTargetSharedData::InitColorComponentSource()
{
    HRESULT hr = CHwColorComponentSource::Create(&m_pColorComponentSource);
    if (FAILED(hr))
        DoStackCapture(hr, 215);
    return hr;
}

// 0x7FF4E104280 CHwSurfaceRenderTargetSharedData::InitStateObjects
// The blend, sampler and rasterizer states of the tables, and an input layout per vertex type (checked against the
// signature of its precompiled vertex shader).
HRESULT CHwSurfaceRenderTargetSharedData::InitStateObjects()
{
    ID3D10Device1 *pD3DDevice = m_pDevice->GetD3DDeviceNoRef();
    HRESULT hr;

    for (UINT i = 0; i < c_cBlendModes; i++)
    {
        // BUG FIX (dwmcore.md §16.40): the original's SourceAdd state (ONE, ONE) has blending off, which draws it as a
        // copy. No Windows 7 sender sets a compositing mode (D4's blur added its copies with it; D7d draws its blur
        // with its own shaders).
        D3D10_BLEND_DESC desc = g_pBlendModes[i];
        if (i == BlendModeType::CopyAdd)
        {
            for (BOOL &fEnable : desc.BlendEnable)
                fEnable = TRUE;
        }
        hr = pD3DDevice->CreateBlendState(&desc, &m_rgpBlendStates[i]);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 229);
            return hr;
        }
    }
    for (UINT i = 0; i < c_cOpenDwmBlendModes; i++)
    {
        hr = pD3DDevice->CreateBlendState(&c_rgOpenDwmBlendModes[i], &m_rgpOpenDwmBlendStates[i]);
        if (FAILED(hr))
            return TraceHR(hr, 43531);
    }
    for (UINT i = 0; i < c_cSamplerModes; i++)
    {
        hr = pD3DDevice->CreateSamplerState(&g_pSamplerModes[i], &m_rgpSamplerStates[i]);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 235);
            return hr;
        }
    }
    for (UINT i = 0; i < VertexType::Count; i++)
    {
        const ShaderEntry &entry = g_rgVertexShaders[g_rgVertexTypeInputLayoutShaderEntries[i]];
        hr = pD3DDevice->CreateInputLayout(g_rgVertexTypeInputLayouts[i].pElements,
                                           g_rgVertexTypeInputLayouts[i].cElements, entry.pBytecode,
                                           4 * (SIZE_T)entry.cDwords, &m_rgpInputLayouts[i]);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 247);
            return hr;
        }
    }
    for (UINT i = 0; i < c_cRasterizerModes; i++)
    {
        hr = pD3DDevice->CreateRasterizerState(&g_pRasterizerModes[i], &m_rgpRasterizerStates[i]);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 253);
            return hr;
        }
    }
    return hr;
}

// 0x7FF4E1038E0 CHwSurfaceRenderTargetSharedData::InitCommonShaders
// Loads the shaders every target uses (vertex shaders 0..3, pixel shaders 0..5) into the cache.
HRESULT CHwSurfaceRenderTargetSharedData::InitCommonShaders()
{
    static const struct
    {
        bool fVertex;
        UINT index;
        UINT line;
    } c_rgCommon[] = {
        { true, 0, 286 },  { true, 2, 291 },  { false, 4, 296 }, { false, 1, 301 }, { true, 1, 306 },
        { false, 0, 311 }, { false, 3, 316 }, { false, 5, 321 }, { true, 3, 327 },  { false, 2, 333 },
    };

    HRESULT hr = S_OK;
    for (UINT i = 0; i < ARRAYSIZE(c_rgCommon); i++)
    {
        if (c_rgCommon[i].fVertex)
        {
            ID3D10VertexShader *pShader = nullptr;
            hr = LoadVertexShaderFromPrecompiledEntry(c_rgCommon[i].index, &pShader);
            if (pShader)
                pShader->Release();
        }
        else
        {
            ID3D10PixelShader *pShader = nullptr;
            hr = LoadPixelShaderFromPrecompiledEntry(c_rgCommon[i].index, &pShader);
            if (pShader)
                pShader->Release();
        }
        if (FAILED(hr))
        {
            DoStackCapture(hr, c_rgCommon[i].line);
            break;
        }
    }
    return hr;
}

// 0x7FF4E0FA9F0 CHwSurfaceRenderTargetSharedData::LoadVertexShaderFromPrecompiledEntry
HRESULT CHwSurfaceRenderTargetSharedData::LoadVertexShaderFromPrecompiledEntry(DWORD index,
                                                                               ID3D10VertexShader **ppShader)
{
    HRESULT hr = S_OK;
    ID3D10VertexShader **ppCached = &m_rgpVertexShaders[index];
    if (!*ppCached)
    {
        const ShaderEntry &entry = g_rgVertexShaders[index];
        hr = m_pDevice->CreateVertexShader(entry.pBytecode, 4 * (SIZE_T)entry.cDwords, ppCached);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 376);
            return hr;
        }
    }
    *ppShader = *ppCached;
    (*ppCached)->AddRef();
    return hr;
}

// 0x7FF4E0FAA70 CHwSurfaceRenderTargetSharedData::LoadPixelShaderFromPrecompiledEntry
HRESULT CHwSurfaceRenderTargetSharedData::LoadPixelShaderFromPrecompiledEntry(DWORD index,
                                                                              ID3D10PixelShader **ppShader)
{
    HRESULT hr = S_OK;
    ID3D10PixelShader **ppCached = &m_rgpPixelShaders[index];
    if (!*ppCached)
    {
        const ShaderEntry &entry = g_rgPixelShaders[index];
        hr = m_pDevice->CreatePixelShader(entry.pBytecode, 4 * (SIZE_T)entry.cDwords, ppCached);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 417);
            return hr;
        }
    }
    *ppShader = *ppCached;
    (*ppCached)->AddRef();
    return hr;
}

// 0x7FF4E0BB4CC CHwSurfaceRenderTargetSharedData::GetHwShaderCache
// Made on first use.
HRESULT CHwSurfaceRenderTargetSharedData::GetHwShaderCache(CHwShaderCache **ppCache)
{
    HRESULT hr = S_OK;
    if (!m_pShaderCache)
    {
        hr = CHwShaderCache::Create(m_pDevice, &m_pShaderCache);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 674);
            return hr;
        }
    }
    *ppCache = m_pShaderCache;
    m_pShaderCache->AddRef();
    return hr;
}

// 0x7FF4E0FADE8 CHwSurfaceRenderTargetSharedData::DerivePipelineShader
// Picks the precompiled shader pair whose selection row matches the items' definition hashes (the last matching row
// wins: the loop does not stop at the first) and makes the pipeline shader. There are rows for 2, 3 and 4 items only.
HRESULT CHwSurfaceRenderTargetSharedData::DerivePipelineShader(const HwPipelineItem *rgItems, UINT cItems,
                                                               VertexType::Enum vertexType,
                                                               CHwPipelineShader **ppShader)
{
    UNREFERENCED_PARAMETER(vertexType);

    HRESULT hr;
    ID3D10VertexShader *pVertexShader = nullptr;
    ID3D10PixelShader *pPixelShader = nullptr;
    DWORD rgHashes[4];

    // The original hashes every item into a 4-entry stack array (more items overwrite its scratch copy, then fail
    // below); only the first four are needed.
    for (UINT i = 0; i < cItems && i < ARRAYSIZE(rgHashes); i++)
    {
        ShaderPipelineItem item;
        item.definition = rgItems[i].oShaderDef;
        item.mvfaSourceLocation = rgItems[i].mvfaSourceLocation;
        rgHashes[i] = CalcShaderDefinitionHash(item);
    }

    const UINT *pRows = nullptr;
    UINT cRows = 0;
    UINT cRowDwords = 2;
    switch (cItems)
    {
    case 1:
        break;
    case 2:
        cRows = ARRAYSIZE(g_oPipelineEntryTable_2_Elements);
        pRows = reinterpret_cast<const UINT *>(g_oPipelineEntryTable_2_Elements);
        cRowDwords = 4;
        break;
    case 3:
        pRows = reinterpret_cast<const UINT *>(g_oPipelineEntryTable_3_Elements);
        cRows = ARRAYSIZE(g_oPipelineEntryTable_3_Elements);
        cRowDwords = 5;
        break;
    case 4:
        pRows = reinterpret_cast<const UINT *>(g_oPipelineEntryTable_4_Elements);
        cRows = ARRAYSIZE(g_oPipelineEntryTable_4_Elements);
        cRowDwords = 6;
        break;
    default:
        hr = E_FAIL;
        DoStackCapture(hr, 563);
        return hr;
    }

    bool fFound = false;
    UINT uVertexShader = 0;
    UINT uPixelShader = 0;
    for (UINT uRow = 0; uRow < cRows; uRow++, pRows += cRowDwords)
    {
        UINT i = 0;
        while (i < cItems && pRows[2 + i] == rgHashes[i])
            i++;
        if (i == cItems)
        {
            // No break: a later row overrides.
            uVertexShader = pRows[0];
            uPixelShader = pRows[1];
            fFound = true;
        }
    }
    if (!fFound)
    {
        hr = E_FAIL;
        DoStackCapture(hr, 628);
        return hr;
    }

    hr = LoadVertexShaderFromPrecompiledEntry(uVertexShader, &pVertexShader);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 631);
        goto Cleanup;
    }
    hr = LoadPixelShaderFromPrecompiledEntry(uPixelShader, &pPixelShader);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 633);
        goto Cleanup;
    }
    hr = CHwPipelineShader::Create(rgItems, cItems, m_pDevice, pVertexShader, pPixelShader, ppShader);
    if (FAILED(hr))
        DoStackCapture(hr, 642);

Cleanup:
    if (pVertexShader)
        pVertexShader->Release();
    if (pPixelShader)
        pPixelShader->Release();
    return hr;
}

// 0x7FF4E15787C CHwSurfaceRenderTargetSharedData::GetHwColorTransform
// The device's one colour-transform source (made on first use), set to the transform.
HRESULT CHwSurfaceRenderTargetSharedData::GetHwColorTransform(const MilColorTransform &transform,
                                                              CHwColorTransformColorSource **ppSource)
{
    HRESULT hr = S_OK;
    if (!m_pColorTransformSource)
    {
        hr = CHwColorTransformColorSource::Create(&m_pColorTransformSource);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1205);
            return hr;
        }
    }
    m_pColorTransformSource->SetContext(transform);
    *ppSource = m_pColorTransformSource;
    m_pColorTransformSource->AddRef();
    return hr;
}

// 0x7FF4E0D4184 CHwSurfaceRenderTargetSharedData::GetColorComponentSource
void CHwSurfaceRenderTargetSharedData::GetColorComponentSource(CHwColorComponentSource **ppSource)
{
    *ppSource = m_pColorComponentSource;
    m_pColorComponentSource->AddRef();
}

// 0x7FF4E0BB510 CHwSurfaceRenderTargetSharedData::GetCachedBrush
// A linear-gradient brush may hold the HW brush made for it last time, under the device's index; it is reused if it
// accepts the brush and context again, else dropped from the brush's cache.
HRESULT CHwSurfaceRenderTargetSharedData::GetCachedBrush(CMILBrush *pBrush, const CHwBrushContext &context,
                                                         CHwBrush **ppHwBrush)
{
    HRESULT hr = S_OK;
    *ppHwBrush = nullptr;
    if (pBrush->GetType() == BrushGradientLinear && m_index != 0xFFFFFFFF)
    {
        IMILResourceCache *pCache = static_cast<CMILBrushGradient *>(pBrush);
        IMILCacheableResource *pResource = nullptr;
        hr = pCache->GetResource(m_index, &pResource);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 732);
            return hr;
        }
        if (pResource)
        {
            CHwCacheablePoolBrush *pCached = static_cast<CHwCacheablePoolBrush *>(pResource);
            hr = pCached->SetBrushAndContext(pBrush, context);
            if (SUCCEEDED(hr))
            {
                *ppHwBrush = static_cast<CHwBrush *>(pCached);
            }
            else
            {
                pCache->SetResource(m_index, nullptr);
                pResource->Release();
            }
        }
    }
    return hr;
}

// 0x7FF4E0BF6D4 CHwSurfaceRenderTargetSharedData::DeriveHWBrush
HRESULT CHwSurfaceRenderTargetSharedData::DeriveHWBrush(CMILBrush *pBrush, const CHwBrushContext &context,
                                                        CHwBrush **ppHwBrush)
{
    HRESULT hr = S_OK;
    *ppHwBrush = nullptr;
    if (FAILED(GetCachedBrush(pBrush, context, ppHwBrush)) || !*ppHwBrush)
    {
        hr = m_brushPool.GetHwBrush(pBrush, context, ppHwBrush);
        if (FAILED(hr))
            DoStackCapture(hr, 812);
    }
    return hr;
}

// 0x7FF4E0EB5F0 CHwSurfaceRenderTargetSharedData::DeriveHWShader
// The diffuse shader of a realized brush and its effects (the 3-D path). The HW brush's reference goes to the shader
// (and is lost if the shader cannot be made).
HRESULT CHwSurfaceRenderTargetSharedData::DeriveHWShader(CBrushRealizer *pRealizer, const CHwBrushContext &context,
                                                         CHwShader **ppShader)
{
    ResetPerPrimitiveResourceUsage();
    *ppShader = nullptr;
    IMILEffectList *pEffects = nullptr;
    CMILBrush *pBrush = pRealizer->GetRealizedBrushNoRef(true);
    HRESULT hr = pRealizer->GetRealizedEffectsNoRef(&pEffects);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 999);
        return hr;
    }
    CHwBrush *pHwBrush = nullptr;
    hr = DeriveHWBrush(pBrush, context, &pHwBrush);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1005);
        return hr;
    }
    CHwDiffuseShader *pShader = nullptr;
    hr = CHwDiffuseShader::Create(m_pDevice, pHwBrush, pEffects, context, &pShader);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1013);
        return hr;
    }
    *ppShader = pShader;
    return hr;
}

// 0x7FF4E0C8648 CHwSurfaceRenderTargetSharedData::GetHwDestinationTexture
// A pooled destination texture holding the given part of the target (uReserved is passed on as 1).
HRESULT CHwSurfaceRenderTargetSharedData::GetHwDestinationTexture(CHwSurfaceRenderTarget *pRenderTarget,
                                                                  const CMILSurfaceRect &rcDestRect,
                                                                  const CMILSurfaceRect *prgSubDestRects,
                                                                  UINT cSubDestRects, UINT uAlignment, UINT,
                                                                  UINT uInflate, CHwDestinationTexture **ppTexture)
{
    CHwDestinationTexture *pTexture = nullptr;
    HRESULT hr = m_pDestinationTexturePool->GetHwDestinationTexture(&pTexture);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 1113);
    }
    else
    {
        hr = pTexture->SetContents(pRenderTarget, rcDestRect, prgSubDestRects, cSubDestRects, uAlignment, 1, uInflate);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1121);
        }
        else
        {
            *ppTexture = pTexture;
            pTexture = nullptr;
        }
    }
    if (pTexture)
        pTexture->Release();
    return hr;
}

// 0x7FF4E0C9868 CHwSurfaceRenderTargetSharedData::GetHwGaussianBlurShader
HRESULT CHwSurfaceRenderTargetSharedData::GetHwGaussianBlurShader(CHwBlurShader **ppShader)
{
    HRESULT hr = S_OK;
    *ppShader = nullptr;
    if (!m_pBlurShader)
    {
        hr = CHwBlurShader::Create(m_pDevice, &m_pBlurShader);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1043);
            return hr;
        }
    }
    *ppShader = m_pBlurShader;
    m_pBlurShader->AddRef();
    return hr;
}

// 0x7FF4E0D419C CHwSurfaceRenderTargetSharedData::GetScratchDrawBitmapBrushNoAddRef
HRESULT CHwSurfaceRenderTargetSharedData::GetScratchDrawBitmapBrushNoAddRef(CMILBrushBitmap **ppBrush)
{
    HRESULT hr = S_OK;
    if (!m_pScratchDrawBitmapBrush)
    {
        hr = CMILBrushBitmap::Create(nullptr, nullptr, &m_pScratchDrawBitmapBrush);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1250);
            return hr;
        }
    }
    *ppBrush = m_pScratchDrawBitmapBrush;
    return hr;
}
