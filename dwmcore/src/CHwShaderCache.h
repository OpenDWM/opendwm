#pragma once

// docs/CHwShaderCache.md: the device's cache of pipeline shaders (CHwSurfaceRenderTargetSharedData +0x28): a trie per
// vertex type whose levels are the pipeline items (CHwShaderCacheNode). A shader is derived the first time an item
// list is drawn and kept; a failed derivation is remembered too.

#include "CHwPipeline.h"
#include "CMILRefCountBase.h"

class CD3DDeviceLevel1;
class CHwPipelineShader;
class CHwShaderCacheNode;

class CHwShaderCache : public CMILRefCountBase
{
public:
    static HRESULT Create(CD3DDeviceLevel1 *pDevice, CHwShaderCache **ppCache);

    HRESULT GetHwShader(const HwPipelineItem *rgItems, UINT cItems, VertexType::Enum vertexType,
                        CHwPipelineShader **ppShader);

    CHwShaderCache(CD3DDeviceLevel1 *pDevice);  // use Create

private:
    ~CHwShaderCache() override;

    HRESULT Init();
    HRESULT LocateNode(const HwPipelineItem *rgItems, UINT cItems, VertexType::Enum vertexType,
                       CHwShaderCacheNode **ppNode);

public:
    CD3DDeviceLevel1 *m_pDevice;                            // +0x10
    CHwShaderCacheNode *m_rgpRoots[VertexType::Count];      // +0x18 owned
};
static_assert(sizeof(CHwShaderCache) == 0x38, "CHwShaderCache layout");
