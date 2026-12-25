#pragma once

// docs/CMilConditionalExpressionDuce.md: OpenDWM's conditional expression (type 0x4F4D, commands 0x4F9B-0x4F9D),
// 19041's CConditionalExpression: conditions, each with a value to take when it holds. What an interaction tracker's
// inertia modifiers and center points are. Not in the original.

#include "CMilBaseExpressionDuce.h"

class CMilConditionalExpressionDuce : public CMilBaseExpressionDuce
{
public:
    explicit CMilConditionalExpressionDuce(CComposition *pComposition);
    ~CMilConditionalExpressionDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessAddConditions(CMilSlaveHandleTable *pTable, const MILCMD_CONDITIONALEXPRESSION_ADDCONDITIONS *pCmd,
                                 const void *pvData, UINT cbData);
    HRESULT ProcessSetDefault(CMilSlaveHandleTable *pTable, const MILCMD_CONDITIONALEXPRESSION_SETDEFAULT *pCmd);
    HRESULT ProcessSetSelection(const MILCMD_CONDITIONALEXPRESSION_SETSELECTION *pCmd);

    // The first condition that holds (c_none: none does), from now on: a later value is of the same one.
    HRESULT Select(CMilExpressionValueStack *pStack, UINT64 frame);
    // Whether there is a value to take.
    bool HasSelection() const { return m_selected != c_none || m_pDefault; }
    // The selected one's value, its first float.
    HRESULT GetValue(CMilExpressionValueStack *pStack, UINT64 frame, float *pValue);
    // Select, then the value, if any.
    HRESULT Evaluate(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfValue, float *pValue);

    static const UINT c_none = ~0u;

    // MilConditionalSelection.
    UINT m_selection;
    UINT m_selected;
    DynArray<CMilBaseExpressionDuce *, 0> m_conditions;     // references
    DynArray<CMilBaseExpressionDuce *, 0> m_values;         // references: the conditions'
    CMilBaseExpressionDuce *m_pDefault;                     // a reference

protected:
    HRESULT CalculateValueWorker(CMilExpressionValueStack *pStack, UINT64 frame, bool *pfCycle) override;

private:
    HRESULT CalculateCondition(UINT i, CMilExpressionValueStack *pStack, UINT64 frame, bool *pfTrue);
};
