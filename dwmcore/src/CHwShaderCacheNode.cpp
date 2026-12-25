// docs/CHwShaderCacheNode.md

#include "CHwShaderCacheNode.h"
#include "CHwPipelineShader.h"
#include "Instrumentation.h"

// 0x7FF4E0FACB8 CHwShaderCacheNode::CHwShaderCacheNode
// Only the key fields of the item are copied (dwStage and the source are left as allocated).
CHwShaderCacheNode::CHwShaderCacheNode(const HwPipelineItem &item)
{
    memset(&m_item.oShaderDef, 0, sizeof(m_item.oShaderDef));
    m_pShader = nullptr;
    m_hrBuild = S_OK;
    m_item.dwSampler = item.dwSampler;
    m_item.mvfaSourceLocation = item.mvfaSourceLocation;
    m_item.oShaderDef = item.oShaderDef;
}

// 0x7FF4E117DC8 CHwShaderCacheNode::~CHwShaderCacheNode
CHwShaderCacheNode::~CHwShaderCacheNode()
{
    if (m_pShader)
        m_pShader->Release();
    for (UINT i = 0; i < m_rgChildren.GetCount(); i++)
    {
        if (m_rgChildren[i])
            delete m_rgChildren[i];
    }
}

// 0x7FF4E0C08C8 CHwShaderCacheNode::GetChildNode
// The child whose key matches the item, made (and added) when there is none.
HRESULT CHwShaderCacheNode::GetChildNode(const HwPipelineItem &item, CHwShaderCacheNode **ppChild)
{
    HRESULT hr = S_OK;

    for (UINT i = 0; i < m_rgChildren.GetCount(); i++)
    {
        CHwShaderCacheNode *pChild = m_rgChildren[i];
        if (pChild->m_item.dwSampler == item.dwSampler &&
            pChild->m_item.mvfaSourceLocation == item.mvfaSourceLocation &&
            memcmp(pChild->m_item.oShaderDef.rgVertex, item.oShaderDef.rgVertex, sizeof(item.oShaderDef.rgVertex)) == 0 &&
            memcmp(pChild->m_item.oShaderDef.rgPixel, item.oShaderDef.rgPixel, sizeof(item.oShaderDef.rgPixel)) == 0)
        {
            *ppChild = m_rgChildren[i];
            return hr;
        }
    }

    CHwShaderCacheNode *pNew = HeapNew<CHwShaderCacheNode>(item);
    if (!pNew)
    {
        hr = E_OUTOFMEMORY;
        DoStackCapture(hr, 96);
        return hr;
    }
    hr = m_rgChildren.Add(pNew);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 98);
    }
    else
    {
        *ppChild = pNew;
        pNew = nullptr;
    }
    if (pNew)
        delete pNew;
    return hr;
}
