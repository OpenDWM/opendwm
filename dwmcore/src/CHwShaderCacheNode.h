#pragma once

// docs/CHwShaderCacheNode.md: a node of the shader cache's trie. Each level matches one pipeline item (its sampler,
// its fragment definition and its source location); the node reached by a pipeline's whole item list keeps the
// pipeline shader built for it, or the failure of the build.

#include "CHwPipeline.h"
#include "DynArray.h"

class CHwPipelineShader;

class CHwShaderCacheNode
{
    friend class CHwShaderCache;

public:
    DECLARE_PROCESS_HEAP_DELETE

    CHwShaderCacheNode(const HwPipelineItem &item);
    ~CHwShaderCacheNode();

    HRESULT GetChildNode(const HwPipelineItem &item, CHwShaderCacheNode **ppChild);

public:
    DynArray<CHwShaderCacheNode *> m_rgChildren;    // +0x00 owned
    HwPipelineItem m_item;                          // +0x20 the key: only dwSampler, oShaderDef and mvfaSourceLocation
    CHwPipelineShader *m_pShader;                   // +0x58 the cached shader (AddRef'd)
    HRESULT m_hrBuild;                              // +0x60 the failure of the last build (kept: no retry)
};
static_assert(offsetof(CHwShaderCacheNode, m_item) == 0x20, "CHwShaderCacheNode layout");
static_assert(offsetof(CHwShaderCacheNode, m_pShader) == 0x58, "CHwShaderCacheNode layout");
static_assert(sizeof(CHwShaderCacheNode) == 0x68, "CHwShaderCacheNode layout");
