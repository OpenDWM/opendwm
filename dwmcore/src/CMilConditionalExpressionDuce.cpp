// docs/CMilConditionalExpressionDuce.md (OpenDWM; 19041's CConditionalExpression)

#include "CMilConditionalExpressionDuce.h"

#include "CComposition.h"
#include "CMilExpressionManager.h"
#include "CMilExpressionValueStack.h"
#include "CMilSlaveHandleTable.h"
#include "Instrumentation.h"

#include <string.h>

CMilConditionalExpressionDuce::CMilConditionalExpressionDuce(CComposition *pComposition)
    : CMilBaseExpressionDuce(pComposition), m_selection(MilConditionalSelection::First), m_selected(c_none),
      m_pDefault(nullptr)
{
}

// 19041's CConditionalExpression::~CConditionalExpression (0x1801BCF14).
CMilConditionalExpressionDuce::~CMilConditionalExpressionDuce()
{
    for (UINT i = 0; i < m_conditions.GetCount(); ++i)
        m_conditions[i]->Release();
    for (UINT i = 0; i < m_values.GetCount(); ++i)
        m_values[i]->Release();
    if (m_pDefault)
        m_pDefault->Release();
}

bool CMilConditionalExpressionDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_CONDITIONALEXPRESSION || CMilBaseExpressionDuce::IsOfType(type);
}

// 19041's CConditionalExpression::ProcessAddConditionAnimationResources (0x1801BDB10): pairs of a condition and its value.
HRESULT CMilConditionalExpressionDuce::ProcessAddConditions(CMilSlaveHandleTable *pTable,
                                                            const MILCMD_CONDITIONALEXPRESSION_ADDCONDITIONS *pCmd,
                                                            const void *pvData, UINT cbData)
{
    if (pCmd->cConditions > cbData / (2 * sizeof(HMIL_RESOURCE)))
        return TraceHR(UCEERR_MALFORMEDPACKET, 44922);
    const BYTE *pb = static_cast<const BYTE *>(pvData);
    for (UINT i = 0; i < pCmd->cConditions; ++i, pb += 2 * sizeof(HMIL_RESOURCE))
    {
        // Both or neither: the arrays stay as long as each other.
        const UINT c = m_conditions.GetCount();
        HRESULT hr = AddExpressions(pTable, 1, pb, sizeof(HMIL_RESOURCE), &m_conditions);
        if (SUCCEEDED(hr))
        {
            hr = AddExpressions(pTable, 1, pb + sizeof(HMIL_RESOURCE), sizeof(HMIL_RESOURCE), &m_values);
            if (FAILED(hr))
            {
                m_conditions[c]->Release();
                m_conditions.RemoveAt(c);
            }
        }
        if (FAILED(hr))
            return TraceHR(hr, 44923);
    }
    return S_OK;
}

// 19041's CConditionalExpression::ProcessSetDefaultAnimation (0x1801BDE6C).
HRESULT CMilConditionalExpressionDuce::ProcessSetDefault(CMilSlaveHandleTable *pTable,
                                                         const MILCMD_CONDITIONALEXPRESSION_SETDEFAULT *pCmd)
{
    CMilBaseExpressionDuce *pDefault = nullptr;
    if (pCmd->hDefault)
    {
        MIL_RESOURCE_TYPE type = pTable->GetObjectType(pCmd->hDefault);
        CMilSlaveResource *pResource = type != TYPE_NULL ? pTable->GetResource(pCmd->hDefault, type) : nullptr;
        if (!pResource || !pResource->IsOfType(TYPE_BASEEXPRESSION))
            return TraceHR(UCEERR_MALFORMEDPACKET, 44924);
        pDefault = static_cast<CMilBaseExpressionDuce *>(pResource);
        pDefault->AddRef();
    }
    if (m_pDefault)
        m_pDefault->Release();
    m_pDefault = pDefault;
    return S_OK;
}

HRESULT CMilConditionalExpressionDuce::ProcessSetSelection(const MILCMD_CONDITIONALEXPRESSION_SETSELECTION *pCmd)
{
    m_selection = pCmd->selection;
    return S_OK;
}

// 19041's CConditionalExpression::CalculateConditionValue (0x1801BD344).
HRESULT CMilConditionalExpressionDuce::CalculateCondition(UINT i, CMilExpressionValueStack *pStack, UINT64 frame,
                                                          bool *pfTrue)
{
    float value = 0.0f;
    HRESULT hr = m_conditions[i]->CalculateDetached(pStack, frame);
    if (SUCCEEDED(hr))
    {
        const CMilExpressionValue &top = pStack->Top();
        if (top.type != MilExpressionType::Scalar)
            hr = E_INVALIDARG;
        value = top.rgf[0];
        pStack->Pop();
    }
    if (FAILED(hr))
        return TraceHR(hr, 44925);
    *pfTrue = value != 0.0f;
    return S_OK;
}

// 19041's CConditionalExpression::IsAnyConditionSatisfied (0x1801BD9C4), after Reset (0x1801BDF10).
HRESULT CMilConditionalExpressionDuce::Select(CMilExpressionValueStack *pStack, UINT64 frame)
{
    m_selected = c_none;
    for (UINT i = 0; i < m_conditions.GetCount(); ++i)
    {
        bool fTrue;
        HRESULT hr = CalculateCondition(i, pStack, frame, &fTrue);
        if (FAILED(hr))
            return hr;
        if (fTrue)
        {
            m_selected = i;
            break;
        }
    }
    return S_OK;
}

// 19041's CConditionalExpression::CalculateValueWorker (0x1801BD430), AddStackValueToSum (0x1801BD0AC).
HRESULT CMilConditionalExpressionDuce::CalculateValueWorker(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle)
{
    UNREFERENCED_PARAMETER(pfCycle);
    if (m_selection == MilConditionalSelection::Sum)
    {
        UINT cTrue = 0;
        for (UINT i = 0; i < m_conditions.GetCount(); ++i)
        {
            bool fTrue;
            HRESULT hr = CalculateCondition(i, pStack, frame, &fTrue);
            if (SUCCEEDED(hr) && fTrue)
            {
                hr = m_values[i]->CalculateDetached(pStack, frame);
                if (SUCCEEDED(hr) && cTrue++)
                    hr = pStack->Add();
            }
            if (FAILED(hr))
                return TraceHR(hr, 44926);
        }
        if (cTrue)
            return S_OK;
    }
    else
    {
        if (m_selected == c_none)
        {
            HRESULT hr = Select(pStack, frame);
            if (FAILED(hr))
                return hr;
        }
        if (m_selected != c_none)
            return TraceHR(m_values[m_selected]->CalculateDetached(pStack, frame), 44927);
    }
    return m_pDefault ? TraceHR(m_pDefault->CalculateDetached(pStack, frame), 44928) : S_FALSE;
}

// 19041's CConditionalExpression::GetValue (0x1801BD804).
HRESULT CMilConditionalExpressionDuce::GetValue(CMilExpressionValueStack *pStack, UINT64 frame, float *pValue)
{
    *pValue = 0.0f;
    HRESULT hr = CalculateDetached(pStack, frame);
    if (FAILED(hr))
        return TraceHR(hr, 44929);
    *pValue = pStack->Top().rgf[0];
    pStack->Pop();
    return S_OK;
}

// 19041's CConditionalExpression::ProcessConditionalExpression (0x1801BDD94), without its change of sign.
HRESULT CMilConditionalExpressionDuce::Evaluate(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfValue,
                                                float *pValue)
{
    HRESULT hr = Select(pStack, frame);
    *pfValue = SUCCEEDED(hr) && HasSelection();
    return *pfValue ? GetValue(pStack, frame, pValue) : hr;
}
