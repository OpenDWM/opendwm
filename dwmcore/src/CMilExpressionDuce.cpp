// docs/CMilExpressionDuce.md (OpenDWM; 10240's CExpression)

#include "CMilExpressionDuce.h"

#include "CComposition.h"
#include "CMilExpressionManager.h"
#include "CMilInteractionTrackerDuce.h"
#include "CMilExpressionValueStack.h"
#include "CMilSharedSectionDuce.h"
#include "CMilSlaveHandleTable.h"
#include "Instrumentation.h"
#include "MilProperties.h"

#include <string.h>

namespace
{
namespace E = MilExpressionType;
namespace Op = MilExpressionOp;

// A cache entry's size by its type: the type, 4 bytes more, the floats.
UINT GetCacheEntrySize(UINT type)
{
    UINT c = GetExpressionTypeChannelCount(type);
    return c ? 8 + c * sizeof(float) : 0;
}

// 19041 DCOMPOSITION_EXPRESSION_TYPE -> OpenDWM MilExpressionType.
UINT FromType19041(UINT type19041, bool *pfBool)
{
    *pfBool = false;
    switch (type19041)
    {
    case 17: *pfBool = true; return E::Scalar;
    case 18: return E::Scalar;
    case 35: return E::Vector2;
    case 52: return E::Vector3;
    case 69:
    case 70:
    case 71: return E::Vector4;
    case 104: return E::Matrix3x2;
    case 265: return E::Matrix4x4;
    default: return 0;
    }
}

UINT ToType19041(UINT type)
{
    switch (type)
    {
    case E::Scalar: return 18;
    case E::Vector2: return 35;
    case E::Vector3: return 52;
    case E::Vector4: return 69;
    case E::Matrix3x2: return 104;
    case E::Matrix4x4: return 265;
    default: return 0;
    }
}

}

// 10240's CExpression::CExpression (0x18010F074).
CMilExpressionDuce::CMilExpressionDuce(CComposition *pComposition)
    : CMilBaseExpressionDuce(pComposition), m_pNodeSection(nullptr), m_cbNodes(0), m_ibNodes(0),
      m_pCacheSection(nullptr), m_ibCache(0), m_cbCache(0), m_cCacheEntries(0), m_fMustRecompute(false),
      m_fFormat19041(false)
{
}

// 10240's CExpression::~CExpression (0x18010F09C).
CMilExpressionDuce::~CMilExpressionDuce()
{
    if (m_pNodeSection)
        m_pNodeSection->Release();
    if (m_pCacheSection)
        m_pCacheSection->Release();
}

// 10240's CExpression::IsOfType (0x18010F810): types 89, 90 and 92.
bool CMilExpressionDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_EXPRESSION || CMilBaseExpressionDuce::IsOfType(type);
}

// 10240's CExpression::ProcessSetNodesInfo (0x180110024): once. The program's section, and a cache section with a count
// of entries or neither; at least one node's 4 bytes, and 8 bytes for each entry. The cache, which the expression
// writes, may be zeroed first.
HRESULT CMilExpressionDuce::ProcessSetNodesInfo(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                const MILCMD_EXPRESSION_SETNODESINFO *pCmd)
{
    if (m_pNodeSection || !pCmd->hNodeSection)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44401);
    CMilSharedSectionDuce *pNodeSection =
        static_cast<CMilSharedSectionDuce *>(pTable->GetResource(pCmd->hNodeSection, TYPE_SHAREDSECTION));
    if (!pNodeSection)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44402);
    CMilSharedSectionDuce *pCacheSection =
        static_cast<CMilSharedSectionDuce *>(pTable->GetResource(pCmd->hCacheSection, TYPE_SHAREDSECTION));
    if (!pCacheSection != !pCmd->cCacheEntries)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44403);
    if (pCmd->cbNodes < 4 || pCmd->cbCache < 8ull * pCmd->cCacheEntries)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44404);

    pNodeSection->AddRef();
    m_pNodeSection = pNodeSection;
    if (pCacheSection)
        pCacheSection->AddRef();
    m_pCacheSection = pCacheSection;
    m_cbNodes = pCmd->cbNodes;
    m_ibNodes = pCmd->ibNodes;
    m_ibCache = pCmd->ibCache;
    m_cbCache = pCmd->cbCache;
    m_cCacheEntries = pCmd->cCacheEntries;
    m_fMustRecompute = pCmd->fMustRecompute != 0;
    m_outputType = pCmd->outputType;
    HRESULT hr = SetChannel(pChannel);
    if (FAILED(hr))
        return TraceHR(hr, 44405);
    if (pCmd->cCacheEntries)
    {
        BYTE *pbCache = GetCache();
        if (!pbCache)
            return TraceHR(E_OUTOFMEMORY, 44406);
        if (pCmd->fClearCache)
            memset(pbCache, 0, m_cbCache);
    }
    return S_OK;
}

// 19041 CExpression::ProcessSetNodesInfo (0x1800595E0): outputType was already sent on BASEEXPRESSION_SETTARGET.
HRESULT CMilExpressionDuce::ProcessSetNodesInfo19041(IMilServerChannel *pChannel, CMilSlaveHandleTable *pTable,
                                                     const MILCMD_EXPRESSION_SETNODESINFO19041 *pCmd)
{
    m_fFormat19041 = true;
    MILCMD_EXPRESSION_SETNODESINFO cmd10;
    cmd10.type = MilCmdExpressionSetNodesInfo;
    cmd10.handle = pCmd->handle;
    cmd10.hNodeSection = pCmd->hNodeSection;
    cmd10.cbNodes = pCmd->cbNodes;
    cmd10.ibNodes = pCmd->ibNodes;
    cmd10.maxStack = 0;
    cmd10.hCacheSection = pCmd->hCacheSection;
    cmd10.cbCache = pCmd->cbCache;
    cmd10.ibCache = pCmd->ibCache;
    cmd10.fClearCache = pCmd->fClearCache;
    cmd10.cCacheEntries = pCmd->cCacheEntries;
    cmd10.fMustRecompute = pCmd->fMustRecompute;
    cmd10.outputType = m_outputType;
    return ProcessSetNodesInfo(pChannel, pTable, &cmd10);
}

// 19041 CExpression::ProcessSetReferenceInfo (0x180062E64).
HRESULT CMilExpressionDuce::ProcessSetReferenceInfo(const MILCMD_EXPRESSION_SETREFERENCEINFO *pCmd,
                                                    const void *pvData, UINT cbData)
{
    if (!pCmd->cRefs || !pCmd->cTotal ||
        pCmd->cRefs > cbData / sizeof(MilExpressionReferenceInfo19041) ||
        m_references.GetCount() + pCmd->cRefs > pCmd->cTotal)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44430);
    const BYTE *pb = static_cast<const BYTE *>(pvData);
    for (UINT i = 0; i < pCmd->cRefs; ++i)
    {
        MilExpressionReferenceInfo19041 info;
        memcpy(&info, pb + i * sizeof(info), sizeof(info));
        HRESULT hr = m_references.Add(info);
        if (FAILED(hr))
            return TraceHR(hr, 44431);
    }
    return S_OK;
}

// 19041 CExpression::ProcessSetSources (0x18006460C).
HRESULT CMilExpressionDuce::ProcessSetSources(const MILCMD_EXPRESSION_SETSOURCES *pCmd,
                                              const void *pvData, UINT cbData)
{
    if (!pCmd->cSources || !pCmd->cTotal ||
        pCmd->cSources > cbData / sizeof(HMIL_RESOURCE) ||
        m_sources.GetCount() + pCmd->cSources > pCmd->cTotal)
        return TraceHR(UCEERR_MALFORMEDPACKET, 44432);
    const BYTE *pb = static_cast<const BYTE *>(pvData);
    for (UINT i = 0; i < pCmd->cSources; ++i)
    {
        HMIL_RESOURCE h;
        memcpy(&h, pb + i * sizeof(h), sizeof(h));
        HRESULT hr = m_sources.Add(h);
        if (FAILED(hr))
            return TraceHR(hr, 44433);
    }
    return S_OK;
}

// 10240's CSharedSection::ResolveAllocation of the cache, which 10240 makes once; ours at each use, so that the section's
// view is never kept. nullptr: none, or a read-only view (10240 maps every section for writing).
BYTE *CMilExpressionDuce::GetCache() const
{
    return m_pCacheSection ? m_pCacheSection->ResolveWritable(m_ibCache, m_cbCache) : nullptr;
}

// 10240's CExpression::EnsureCacheBounds (0x18010F798).
HRESULT CMilExpressionDuce::EnsureCacheBounds(UINT ib, UINT cb) const
{
    if (ib + cb < ib)
        return TraceHR(HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW), 44407);
    if (ib + cb > m_cbCache)
        return TraceHR(E_BOUNDS, 44408);
    return S_OK;
}

HRESULT CMilExpressionDuce::ReadValueFromCache(UINT ib, CMilExpressionValue *pValue, bool *pfFound) const
{
    HRESULT hr = EnsureCacheBounds(ib, 8);
    if (FAILED(hr))
        return hr;
    const BYTE *pbCache = GetCache();
    if (!pbCache)
        return TraceHR(E_OUTOFMEMORY, 44409);
    UINT rawType;
    memcpy(&rawType, pbCache + ib, sizeof(rawType));
    if (!rawType)
    {
        *pfFound = false;
        return S_OK;
    }
    bool fBool = false;
    UINT type = m_fFormat19041 ? FromType19041(rawType, &fBool) : rawType;
    UINT cb = fBool ? 9 : GetCacheEntrySize(type);
    if (!cb)
        return TraceHR(E_INVALIDARG, 44410);
    hr = EnsureCacheBounds(ib, cb);
    if (FAILED(hr))
        return hr;
    if (fBool)
    {
        pValue->SetScalar(pbCache[ib + 8] ? 1.0f : 0.0f);
    }
    else
    {
        float rgf[16];
        memcpy(rgf, pbCache + ib + 8, cb - 8);
        pValue->Set(type, rgf);
        pValue->fQuaternion = m_fFormat19041 && rawType == 71;
    }
    *pfFound = true;
    return S_OK;
}

// An empty entry takes the value's type; the value's floats are written whatever type the entry has, as 10240's are.
HRESULT CMilExpressionDuce::StoreValueToCache(UINT ib, const CMilExpressionValue &value)
{
    HRESULT hr = EnsureCacheBounds(ib, 8);
    if (FAILED(hr))
        return hr;
    BYTE *pbCache = GetCache();
    if (!pbCache)
        return TraceHR(E_OUTOFMEMORY, 44411);
    UINT rawType;
    memcpy(&rawType, pbCache + ib, sizeof(rawType));
    UINT storeType = !m_fFormat19041 ? value.type : value.fQuaternion ? 71 : ToType19041(value.type);
    if (!rawType)
        memcpy(pbCache + ib, &storeType, sizeof(storeType));
    UINT cb = GetCacheEntrySize(value.type);
    if (!cb)
        return TraceHR(E_INVALIDARG, 44412);
    hr = EnsureCacheBounds(ib, cb);
    if (FAILED(hr))
        return hr;
    memcpy(pbCache + ib + 8, value.rgf, cb - 8);
    return S_OK;
}

// 10240's CExpressionValueStack::QueryObjectPropertyValue (0x1801022D0): the expressions that set the property first,
// then the property, read from its resource (an expression source, MilProperties::Get).
HRESULT CMilExpressionDuce::QueryObjectPropertyValue(CMilExpressionValueStack *pStack,
                                                     const MilExpressionReferenceNode &node, UINT64 frame,
                                                     CMilExpressionValue *pValue)
{
    HRESULT hr = m_pComposition->GetExpressionManager()->CalculateTargetsOf(m_pChannel, node.hSource, node.property,
                                                                            pStack, frame);
    if (FAILED(hr))
        return TraceHR(hr, 44413);
    CMilSlaveResource *pSource;
    MIL_RESOURCE_TYPE type;
    hr = ResolveResource(node.hSource, &pSource, &type);
    if (FAILED(hr))
        return TraceHR(hr, 44414);
    return TraceHR(MilProperties::Get(pSource, type, node.property, pValue), 44415);
}

// 10240's CExpressionValueStack::ProcessReferenceNode (0x180101DA4): a CacheFirst reference reads the property once and
// keeps it; a Live one reads it each time, and the cache's value when it cannot.
HRESULT CMilExpressionDuce::ProcessReferenceNode(CMilExpressionValueStack *pStack, const MilExpressionReferenceNode &node,
                                                 UINT64 frame)
{
    CMilExpressionValue value;
    bool fFound = false;
    HRESULT hr;
    if (node.kind == MilExpressionReference::CacheFirst)
    {
        hr = ReadValueFromCache(node.ibCache, &value, &fFound);
        if (FAILED(hr))
            return TraceHR(hr, 44416);
        if (!fFound)
        {
            hr = QueryObjectPropertyValue(pStack, node, frame, &value);
            if (FAILED(hr))
                return TraceHR(hr, 44417);
            hr = StoreValueToCache(node.ibCache, value);
            if (FAILED(hr))
                return TraceHR(hr, 44418);
        }
    }
    else if (node.kind == MilExpressionReference::Live)
    {
        HRESULT hrQuery = QueryObjectPropertyValue(pStack, node, frame, &value);
        if (FAILED(hrQuery))
        {
            hr = ReadValueFromCache(node.ibCache, &value, &fFound);
            if (FAILED(hr))
                return TraceHR(hr, 44419);
            if (!fFound)
                return TraceHR(hrQuery, 44420);
        }
        else
        {
            hr = StoreValueToCache(node.ibCache, value);
            if (FAILED(hr))
                return TraceHR(hr, 44421);
        }
    }
    else
    {
        return TraceHR(E_UNEXPECTED, 44422);
    }
    return pStack->Push(value);
}

// 10240's CExpression::CalculateValueWorker (0x18010F160): the nodes in order, each at least as long as its operator's;
// an unknown operator (23 among them) fails.
HRESULT CMilExpressionDuce::CalculateValueWorker(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle)
{
    if (m_fFormat19041)
        return CalculateValueWorker19041(pStack, frame, pfCycle);
    UNREFERENCED_PARAMETER(pfCycle);
    const BYTE *pbNodes = m_pNodeSection ? m_pNodeSection->Resolve(m_ibNodes, m_cbNodes) : nullptr;
    if (!pbNodes)
        return TraceHR(E_OUTOFMEMORY, 44423);
    for (UINT ib = 0; ib < m_cbNodes;)
    {
        const BYTE *pbNode = pbNodes + ib;
        UINT cbLeft = m_cbNodes - ib;
        if (cbLeft < 4)
            return TraceHR(E_FAIL, 44424);
        UINT op;
        memcpy(&op, pbNode, sizeof(op));
        UINT cbNode = 4;
        HRESULT hr;
        switch (op)
        {
        case Op::Scalar:
        case Op::Vector2:
        case Op::Vector3:
        case Op::Vector4:
        case Op::Matrix3x2:
        case Op::Matrix4x4:
        {
            static const UINT c_rgType[] = {E::Scalar, E::Vector2, E::Vector3, E::Vector4, E::Matrix3x2, E::Matrix4x4};
            UINT type = c_rgType[op];
            cbNode = 4 + GetExpressionTypeChannelCount(type) * sizeof(float);
            if (cbLeft < cbNode)
                return TraceHR(E_FAIL, 44425);
            float rgf[16];
            memcpy(rgf, pbNode + 4, cbNode - 4);
            hr = pStack->PushValue(type, rgf);
            break;
        }
        case Op::Reference:
        {
            cbNode = sizeof(MilExpressionReferenceNode);
            if (cbLeft < cbNode)
                return TraceHR(E_FAIL, 44426);
            MilExpressionReferenceNode node;
            memcpy(&node, pbNode, sizeof(node));
            hr = ProcessReferenceNode(pStack, node, frame);
            break;
        }
        case Op::Absolute: hr = pStack->Absolute(); break;
        case Op::Negate: hr = pStack->Negate(); break;
        case Op::Add: hr = pStack->Add(); break;
        case Op::Subtract: hr = pStack->Subtract(); break;
        case Op::Multiply: hr = pStack->Multiply(); break;
        case Op::Divide: hr = pStack->Divide(); break;
        case Op::Modulus: hr = pStack->Modulus(); break;
        case Op::Min: hr = pStack->Min(); break;
        case Op::Max: hr = pStack->Max(); break;
        case Op::Clamp: hr = pStack->Clamp(); break;
        case Op::Scale: hr = pStack->Scale(); break;
        case Op::Transform: hr = pStack->Transform(); break;
        case Op::MakeVector2: hr = pStack->MakeVector(2); break;
        case Op::MakeVector3: hr = pStack->MakeVector(3); break;
        case Op::MakeVector4: hr = pStack->MakeVector(4); break;
        case Op::MakeMatrix4x4: hr = pStack->MakeMatrix4x4(); break;
        case Op::TranslateMatrix: hr = pStack->TranslateMatrix(); break;
        case Op::ScaleMatrix: hr = pStack->ScaleMatrix(); break;
        case Op::AxisAngleRotateMatrix: hr = pStack->AxisAngleRotateMatrix(); break;
        case Op::MakeMatrix3x2: hr = pStack->MakeMatrix3x2(); break;
        case Op::Swizzle:
        case Op::SwizzleMatrix:
        {
            // The swizzle at +4 of a 16-byte node, +8 of a 24-byte one. BUG FIX: a matrix swizzle's indices run 4 bytes
            // past the 16-byte node, which 10240 reads; ours reads what is left of the program and zeros after it.
            UINT ibSwizzle = op == Op::Swizzle ? 4 : 8;
            cbNode = op == Op::Swizzle ? 16 : 24;
            if (cbLeft < cbNode)
                return TraceHR(E_FAIL, 44427);
            MilExpressionSwizzle swizzle;
            memset(&swizzle, 0, sizeof(swizzle));
            UINT cbSwizzle = cbLeft - ibSwizzle < sizeof(swizzle) ? cbLeft - ibSwizzle : sizeof(swizzle);
            memcpy(&swizzle, pbNode + ibSwizzle, cbSwizzle);
            hr = pStack->Swizzle(reinterpret_cast<const BYTE *>(&swizzle));
            break;
        }
        default:
            return TraceHR(E_FAIL, 44428);
        }
        if (FAILED(hr))
            return TraceHR(hr, 44429);
        ib += cbNode;
    }
    return S_OK;
}

// 19041 CExpressionValueStack::QueryObjectPropertyValue (0x1802007FC).
HRESULT CMilExpressionDuce::QueryObjectPropertyValue19041(CMilExpressionValueStack *pStack,
                                                          const MilExpressionReferenceInfo19041 &ref, UINT64 frame,
                                                          CMilExpressionValue *pValue)
{
    if (ref.sourceIndex >= m_sources.GetCount())
        return TraceHR(E_FAIL, 44434);
    HMIL_RESOURCE hSource = m_sources[ref.sourceIndex];
    CMilSlaveHandleTable *pTable = m_pChannel ? m_pChannel->GetChannelTable() : nullptr;
    if (!pTable || pTable->GetObjectType(hSource) == TYPE_NULL)
        return E_INVALIDARG;
    CMilSlaveResource *pSource;
    MIL_RESOURCE_TYPE type;
    HRESULT hr = ResolveResource(hSource, &pSource, &type);
    if (FAILED(hr))
        return hr;
    UINT mappedProp = MilProperties::MapFrom19041(type, ref.property);
    hr = m_pComposition->GetExpressionManager()->CalculateTargetsOf(m_pChannel, hSource, mappedProp, pStack, frame);
    if (FAILED(hr))
        return hr == E_INVALIDARG ? hr : TraceHR(hr, 44436);
    if (type == TYPE_INTERACTIONTRACKER)
    {
        // Its position and scale are this frame's for every property that is of them.
        CMilExpressionManager *pManager = m_pComposition->GetExpressionManager();
        pManager->CalculateTargetsOf(m_pChannel, hSource, MilAnimatedProperty::TrackerScale, pStack, frame);
        pManager->CalculateTargetsOf(m_pChannel, hSource, MilAnimatedProperty::TrackerPosition, pStack, frame);
        static_cast<CMilInteractionTrackerDuce *>(pSource)->CalculateBound(pStack, frame);
        static_cast<CMilInteractionTrackerDuce *>(pSource)->CalculateInertia(pStack, frame);
    }
    hr = MilProperties::Get(pSource, type, mappedProp, pValue);
    if (FAILED(hr))
        return TraceHR(hr, 44437);
    if (ref.fApplyTargetMask == 1)
    {
        hr = ApplyTargetMask(pValue);
        if (FAILED(hr))
            return TraceHR(hr, 44438);
    }
    return S_OK;
}

// 19041 CExpressionValueStack::ProcessReferenceNode (0x18005C160).
HRESULT CMilExpressionDuce::ProcessReferenceNode19041(CMilExpressionValueStack *pStack, UINT refIndex, UINT64 frame)
{
    if (refIndex >= m_references.GetCount())
        return TraceHR(E_FAIL, 44439);
    const MilExpressionReferenceInfo19041 &ref = m_references[refIndex];
    CMilExpressionValue value;
    bool fFound = false;
    HRESULT hr;
    if (ref.mode == MilExpressionReference::CacheFirst)
    {
        hr = ReadValueFromCache(ref.ibCache, &value, &fFound);
        if (FAILED(hr))
            return TraceHR(hr, 44440);
        if (!fFound)
        {
            hr = QueryObjectPropertyValue19041(pStack, ref, frame, &value);
            if (FAILED(hr))
                return TraceHR(hr, 44441);
            hr = StoreValueToCache(ref.ibCache, value);
            if (FAILED(hr))
                return TraceHR(hr, 44442);
        }
    }
    else if (ref.mode == MilExpressionReference::Live)
    {
        HRESULT hrQuery = QueryObjectPropertyValue19041(pStack, ref, frame, &value);
        if (FAILED(hrQuery))
        {
            hr = ReadValueFromCache(ref.ibCache, &value, &fFound);
            if (FAILED(hr))
                return TraceHR(hr, 44443);
            if (!fFound)
                return hrQuery == E_INVALIDARG ? hrQuery : TraceHR(hrQuery, 44444);
        }
        else if (m_pCacheSection)
        {
            hr = StoreValueToCache(ref.ibCache, value);
            if (FAILED(hr))
                return TraceHR(hr, 44445);
        }
    }
    else
    {
        return TraceHR(E_UNEXPECTED, 44446);
    }
    return pStack->Push(value);
}

// 19041 CExpression::CalculateValueWorker (0x18005A4B0).
HRESULT CMilExpressionDuce::CalculateValueWorker19041(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle)
{
    UNREFERENCED_PARAMETER(pfCycle);
    const BYTE *pbNodes = m_pNodeSection ? m_pNodeSection->Resolve(m_ibNodes, m_cbNodes) : nullptr;
    if (!pbNodes)
        return TraceHR(E_OUTOFMEMORY, 44447);

    struct CondBlock
    {
        UINT savedEnd;
        UINT nextIb;
    };
    CondBlock rgBlocks[32];
    UINT cBlocks = 0;
    UINT curEnd = m_cbNodes;

    for (UINT ib = 0;;)
    {
        while (ib >= curEnd)
        {
            if (!cBlocks)
                return S_OK;
            --cBlocks;
            curEnd = rgBlocks[cBlocks].savedEnd;
            ib = rgBlocks[cBlocks].nextIb;
        }
        const BYTE *pbNode = pbNodes + ib;
        UINT cbLeft = m_cbNodes - ib;
        if (cbLeft < 4)
            return TraceHR(E_FAIL, 44448);
        UINT op;
        memcpy(&op, pbNode, sizeof(op));
        UINT cbNode = 4;
        HRESULT hr = S_OK;

        switch (op)
        {
        case 0: // Bool (8B)
        {
            cbNode = 8;
            if (cbLeft < cbNode)
                return TraceHR(E_FAIL, 44449);
            float v = pbNode[4] ? 1.0f : 0.0f;
            hr = pStack->PushValue(E::Scalar, &v);
            break;
        }
        case 1: // Scalar
        case 2: // Vector2
        case 3: // Vector3
        case 4: // Vector4
        case 5: // Color (4 floats)
        case 6: // Quaternion (4 floats)
        case 7: // Matrix3x2
        case 8: // Matrix4x4
        {
            static const UINT c_rgType[] = {0, E::Scalar, E::Vector2, E::Vector3, E::Vector4,
                                            E::Vector4, E::Vector4, E::Matrix3x2, E::Matrix4x4};
            UINT type = c_rgType[op];
            cbNode = 4 + GetExpressionTypeChannelCount(type) * sizeof(float);
            if (cbLeft < cbNode)
                return TraceHR(E_FAIL, 44450);
            float rgf[16];
            memcpy(rgf, pbNode + 4, cbNode - 4);
            hr = pStack->PushValue(type, rgf);
            if (SUCCEEDED(hr))
                pStack->Top().fQuaternion = op == 6;
            break;
        }
        case 9: // Reference (8B: op, refIndex)
        {
            cbNode = 8;
            if (cbLeft < cbNode)
                return TraceHR(E_FAIL, 44451);
            UINT refIndex;
            memcpy(&refIndex, pbNode + 4, sizeof(refIndex));
            hr = ProcessReferenceNode19041(pStack, refIndex, frame);
            break;
        }
        case 11: hr = pStack->Absolute(); break;
        case 12: hr = pStack->Negate(); break;
        case 13: hr = pStack->Add(); break;
        case 14: hr = pStack->Subtract(); break;
        case 15: hr = pStack->Multiply19041(); break;
        case 16: hr = pStack->Divide19041(); break;
        case 17: hr = pStack->Modulus19041(); break;
        case 18: hr = pStack->Min(); break;
        case 19: hr = pStack->Max(); break;
        case 20: hr = pStack->Clamp(); break;
        case 21: hr = pStack->Scale(); break;
        case 22: hr = pStack->Transform(); break;
        case 23: hr = pStack->Inverse(); break;
        case 24:
        case 27: hr = pStack->Lerp(); break;
        case 25:
        case 26: hr = pStack->ColorLerpHsl(); break;
        case 28: hr = pStack->Length(false); break;
        case 29: hr = pStack->Length(true); break;
        case 30: hr = pStack->Distance(false); break;
        case 31: hr = pStack->Distance(true); break;
        case 32: hr = pStack->Normalize(); break;
        case 33: hr = pStack->Slerp(false); break;
        case 34: hr = pStack->Concatenate(); break;
        case 35: case 36: case 37: case 38: case 39: case 40:
        case 41: case 42: case 43: case 44: case 46: case 47:
        case 48: case 49: case 50:
            hr = pStack->UnaryMath(op);
            break;
        case 45: hr = pStack->Pow(); break;
        case 51: // Conditional (12B: op, cbTrue, cbFalse)
        {
            if (cbLeft < 12 || cBlocks >= 32)
                return TraceHR(E_FAIL, 44452);
            UINT cbTrue, cbFalse;
            memcpy(&cbTrue, pbNode + 4, sizeof(cbTrue));
            memcpy(&cbFalse, pbNode + 8, sizeof(cbFalse));
            if (cbTrue + cbFalse + 12 > cbLeft)
                return TraceHR(E_FAIL, 44453);
            bool fTrue = false;
            hr = pStack->PopCondition(&fTrue);
            if (FAILED(hr))
                return TraceHR(hr, 44454);
            rgBlocks[cBlocks].savedEnd = curEnd;
            rgBlocks[cBlocks].nextIb = ib + 12 + cbTrue + cbFalse;
            ++cBlocks;
            if (fTrue)
            {
                cbNode = 12;
                curEnd = ib + 12 + cbTrue;
            }
            else
            {
                cbNode = 12 + cbTrue;
                curEnd = ib + 12 + cbTrue + cbFalse;
            }
            break;
        }
        case 53: case 54: case 55: case 56: case 57: case 58:
            hr = pStack->Compare(op);
            break;
        case 59: case 60:
            hr = pStack->BoolBinary(op);
            break;
        case 61: hr = pStack->BoolNot(); break;
        case 62: hr = pStack->MakeVector(2); break;
        case 63: hr = pStack->MakeVector(3); break;
        case 64: hr = pStack->MakeVector(4); break;
        case 65: hr = pStack->ColorHsl(); break;
        case 66: hr = pStack->ColorRgb(); break;
        case 67: // Quaternion(x,y,z,w)
            hr = pStack->MakeVector(4);
            if (SUCCEEDED(hr))
                pStack->Top().fQuaternion = true;
            break;
        case 68: hr = pStack->MakeMatrix3x2(); break;
        case 69: hr = pStack->MakeMatrix4x4_19041(); break;
        case 70:
        case 71:
        case 72:
        case 73:
        case 74:
        case 75:
        case 77:
        case 78:
        case 79:
        {
            cbNode = 8;
            if (cbLeft < cbNode)
                return TraceHR(E_FAIL, 44455);
            UINT cArgs;
            memcpy(&cArgs, pbNode + 4, sizeof(cArgs));
            if (op == 70) hr = pStack->Matrix3x2FromRotation(cArgs);
            else if (op == 71) hr = pStack->Matrix3x2FromScale(cArgs);
            else if (op == 72) hr = pStack->Matrix3x2FromSkew(cArgs);
            else if (op == 73) hr = pStack->Matrix3x2FromTranslation(cArgs);
            else if (op == 74) hr = pStack->Matrix4x4FromScale(cArgs);
            else if (op == 75) hr = pStack->Matrix4x4FromTranslation(cArgs);
            else hr = pStack->Matrix4x4FromRotationAxis19041(op - 77, cArgs);
            break;
        }
        case 76: hr = pStack->AxisAngleRotateMatrix(true); break;
        case 80: hr = pStack->Matrix4x4FromPerspective(); break;
        case 81: hr = pStack->Matrix4x4FromPerspectiveFieldOfView(); break;
        case 82: hr = pStack->Matrix4x4FromPerspectiveOffCenter(); break;
        case 83: hr = pStack->Matrix4x4FromQuaternion(); break;
        case 84: hr = pStack->FromYawPitchRoll(true); break;
        case 85: hr = pStack->QuaternionFromAxisAngle(); break;
        case 86: hr = pStack->Slerp(true); break;
        case 87: hr = pStack->QuaternionFromRotationMatrix(); break;
        case 88: hr = pStack->FromYawPitchRoll(false); break;
        case 89: // TimeSpan (0x1802014A0) from milliseconds, seconds, minutes: OpenDWM's is the milliseconds
        case 90:
        case 91:
        {
            const float ms = op == 89 ? 1.0f : op == 90 ? 1000.0f : 60000.0f;
            hr = pStack->PushValue(E::Scalar, &ms);
            if (SUCCEEDED(hr))
                hr = pStack->Multiply();
            break;
        }
        case 92: hr = pStack->VectorDot(2); break;
        case 93: hr = pStack->VectorTransform(2, false); break;
        case 94: hr = pStack->VectorTransform(2, true); break;
        case 95: hr = pStack->Vector3Cross(); break;
        case 96: hr = pStack->VectorDot(3); break;
        case 97: hr = pStack->VectorTransform(3, false); break;
        case 98: hr = pStack->VectorTransform(3, true); break;
        case 99: hr = pStack->VectorDot(4); break;
        case 100: hr = pStack->VectorTransform(4, false); break;
        case 101:
        case 102:
        {
            UINT ibSwizzle = op == 101 ? 4 : 8;
            cbNode = op == 101 ? 16 : 24;
            if (cbLeft < cbNode)
                return TraceHR(E_FAIL, 44456);
            // 19041 CExpressionValueStack::Swizzle (0x1800A90C4): SubchannelMaskInfo swaps +0 (kind) and +4 (cIndices)
            // compared to 10240's MilExpressionSwizzle; +8 is the vector byte (op 101, 12B) or matrix QWORD (op 102, 16B).
            const BYTE *pbSwiz = pbNode + ibSwizzle;
            MilExpressionSwizzle swizzle;
            memset(&swizzle, 0, sizeof(swizzle));
            memcpy(&swizzle.kind, pbSwiz, sizeof(swizzle.kind));
            swizzle.cIndices = pbSwiz[4];
            UINT cbData = cbNode - ibSwizzle - 8;
            if (cbData > sizeof(swizzle.data))
                cbData = sizeof(swizzle.data);
            memcpy(&swizzle.data, pbSwiz + 8, cbData);
            hr = pStack->Swizzle(reinterpret_cast<const BYTE *>(&swizzle));
            break;
        }
        default:
            return TraceHR(E_FAIL, 44457);
        }
        if (FAILED(hr))
            return hr == E_INVALIDARG ? hr : TraceHR(hr, 44458);
        ib += cbNode;
    }
}
