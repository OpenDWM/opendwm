#pragma once

// docs/CMilExpressionDuce.md: OpenDWM's expression (type 0x4F27, command 0x4F53), 10240's CExpression: a program of
// nodes in a shared section (constants, references to resources' properties, operators) that leaves the expression's
// value on the value stack, and a cache of the referenced values in another, writable, section. Not in the original.

#include "CMilBaseExpressionDuce.h"
#include "DynArray.h"

class CMilSharedSectionDuce;

class CMilExpressionDuce : public CMilBaseExpressionDuce
{
public:
    explicit CMilExpressionDuce(CComposition *pComposition);
    ~CMilExpressionDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessSetNodesInfo(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                const MILCMD_EXPRESSION_SETNODESINFO *pCmd);
    HRESULT ProcessSetNodesInfo19041(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                     const MILCMD_EXPRESSION_SETNODESINFO19041 *pCmd);
    HRESULT ProcessSetReferenceInfo(const MILCMD_EXPRESSION_SETREFERENCEINFO *pCmd, const void *pvData, UINT cbData);
    HRESULT ProcessSetSources(const MILCMD_EXPRESSION_SETSOURCES *pCmd, const void *pvData, UINT cbData);

    // The cache entry at ib (10240's ReadValueFromCache 0x1801102A8, StoreValueToCache 0x1801104F0): a
    // MilExpressionType at +0 (0: empty), the floats at +8.
    HRESULT ReadValueFromCache(UINT ib, CMilExpressionValue *pValue, bool *pfFound) const;
    HRESULT StoreValueToCache(UINT ib, const CMilExpressionValue &value);

protected:
    HRESULT CalculateValueWorker(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle) override;
    bool MustRecomputeValue() const override { return m_fMustRecompute; }

private:
    HRESULT EnsureCacheBounds(UINT ib, UINT cb) const;
    BYTE *GetCache() const;
    HRESULT ProcessReferenceNode(CMilExpressionValueStack *pStack, const MilExpressionReferenceNode &node, UINT64 frame);
    HRESULT QueryObjectPropertyValue(CMilExpressionValueStack *pStack, const MilExpressionReferenceNode &node,
                                     UINT64 frame, CMilExpressionValue *pValue);
    HRESULT ProcessReferenceNode19041(CMilExpressionValueStack *pStack, UINT refIndex, UINT64 frame);
    HRESULT QueryObjectPropertyValue19041(CMilExpressionValueStack *pStack, const MilExpressionReferenceInfo19041 &ref,
                                          UINT64 frame, CMilExpressionValue *pValue);
    HRESULT CalculateValueWorker19041(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle);

public:
    CMilSharedSectionDuce *m_pNodeSection;  // a reference (+0x88)
    UINT m_cbNodes;                         // (+0x90)
    UINT m_ibNodes;                         // (+0x94)
    CMilSharedSectionDuce *m_pCacheSection; // a reference, or nullptr (+0xA0)
    UINT m_ibCache;                         // (10240 keeps the address, +0xA8; ours resolves it at each use)
    UINT m_cbCache;                         // (+0xB0)
    UINT m_cCacheEntries;                   // (+0xB4)
    bool m_fMustRecompute;                  // (+0xB8) computed each frame, else once
    bool m_fFormat19041;                    // 19041 bytecode & cache type codes
    DynArray<MilExpressionReferenceInfo19041, 0> m_references;
    DynArray<HMIL_RESOURCE, 0> m_sources;
};
