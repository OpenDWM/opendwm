// docs/CHwShaderCache.md

#include "CHwShaderCache.h"
#include "CD3DDeviceLevel1.h"
#include "CHwPipelineShader.h"
#include "CHwShaderCacheNode.h"
#include "Instrumentation.h"

// 0x7FF4E10501C CHwShaderCache::CHwShaderCache
CHwShaderCache::CHwShaderCache(CD3DDeviceLevel1 *pDevice) : m_pDevice(pDevice)
{
    m_rgpRoots[0] = nullptr;
    m_rgpRoots[1] = nullptr;
    m_rgpRoots[2] = nullptr;
    m_rgpRoots[3] = nullptr;
}

// 0x7FF4E1184E0 CHwShaderCache::~CHwShaderCache
CHwShaderCache::~CHwShaderCache()
{
    for (UINT i = 0; i < VertexType::Count; i++)
    {
        if (m_rgpRoots[i])
            delete m_rgpRoots[i];
    }
}

// 0x7FF4E105538 CHwShaderCache::Create
HRESULT CHwShaderCache::Create(CD3DDeviceLevel1 *pDevice, CHwShaderCache **ppCache)
{
    HRESULT hr;
    CHwShaderCache *pCache = HeapNew<CHwShaderCache>(pDevice);
    if (!pCache)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 160);
        return hr;
    }
    pCache->AddRef();
    hr = pCache->Init();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 164);
    }
    else
    {
        *ppCache = pCache;
        pCache = nullptr;
    }
    if (pCache)
        pCache->Release();
    return hr;
}

// 0x7FF4E1055C4 CHwShaderCache::Init
// One root per vertex type, keyed by an item that matches nothing (sampler and stage 0xFFFFFFFF).
HRESULT CHwShaderCache::Init()
{
    HwPipelineItem root;
    root.dwStage = 0xFFFFFFFF;
    root.dwSampler = 0xFFFFFFFF;
    root.pHwColorSource = nullptr;
    memset(&root.oShaderDef, 0, sizeof(root.oShaderDef));
    root.mvfaSourceLocation = MILVFAttrNone;

    for (UINT i = 0; i < VertexType::Count; i++)
    {
        m_rgpRoots[i] = HeapNew<CHwShaderCacheNode>(root);
        if (!m_rgpRoots[i])
        {
            DoStackCapture(E_OUTOFMEMORY, 353);
            return E_OUTOFMEMORY;
        }
    }
    return S_OK;
}

// 0x7FF4E0C0848 CHwShaderCache::LocateNode
HRESULT CHwShaderCache::LocateNode(const HwPipelineItem *rgItems, UINT cItems, VertexType::Enum vertexType,
                                   CHwShaderCacheNode **ppNode)
{
    HRESULT hr = S_OK;
    CHwShaderCacheNode *pNode = m_rgpRoots[vertexType];
    for (UINT i = 0; i < cItems; i++)
    {
        hr = pNode->GetChildNode(rgItems[i], &pNode);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 397);
            return hr;
        }
    }
    *ppNode = pNode;
    return hr;
}

// 0x7FF4E0C0784 CHwShaderCache::GetHwShader
HRESULT CHwShaderCache::GetHwShader(const HwPipelineItem *rgItems, UINT cItems, VertexType::Enum vertexType,
                                    CHwPipelineShader **ppShader)
{
    *ppShader = nullptr;

    CHwShaderCacheNode *pNode = nullptr;
    HRESULT hr = LocateNode(rgItems, cItems, vertexType, &pNode);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 216);
        return hr;
    }

    CHwPipelineShader *pShader = pNode->m_pShader;
    HRESULT hrBuild = pNode->m_hrBuild;
    if (pShader)
        pShader->AddRef();

    if (FAILED(hrBuild))
    {
        hr = hrBuild;
        DoStackCapture(hr, 258);
    }
    else if (pShader)
    {
        *ppShader = pShader;
        pShader = nullptr;
    }
    else
    {
        hr = m_pDevice->DerivePipelineShader(rgItems, cItems, vertexType, &pShader);
        if (SUCCEEDED(hr))
        {
            pNode->m_pShader = pShader;
            pShader->AddRef();
            *ppShader = pShader;
            pShader = nullptr;
        }
        else
        {
            pNode->m_hrBuild = hr;
            DoStackCapture(hr, 241);
        }
    }

    if (pShader)
        pShader->Release();
    return hr;
}
