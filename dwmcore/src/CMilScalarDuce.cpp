// docs/CMilScalarDuce.md (OpenDWM; 10240's CScalar)

#include "CMilScalarDuce.h"

// 10240's CScalar::~CScalar (0x180108058): a value not yet set goes into the bindings first.
CMilScalarDuce::~CMilScalarDuce()
{
    if (m_fRegistered)
        UpdateAnimateValues();
}

// 10240's CScalar::IsOfType (0x1800FA070).
bool CMilScalarDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_SCALAR || type == TYPE_BASEANIMATION;
}

// 10240's CScalar::ProcessSetValue (0x180108138): a new value is set at the next frame.
HRESULT CMilScalarDuce::ProcessSetValue(CMilSlaveHandleTable *pTable, const MILCMD_SCALAR_SETVALUE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (pCmd->value != m_value)
    {
        RegisterAnimateResource();
        m_value = pCmd->value;
    }
    return S_OK;
}

// 10240's CScalar::OnAddBinding (0x180108100): the bindings get the value at the next frame.
void CMilScalarDuce::OnAddBinding()
{
    RegisterAnimateResource();
}

// 10240's CScalar::UpdateAnimateValues (0x1801081A0): the value into every binding, once.
void CMilScalarDuce::UpdateAnimateValues()
{
    SetBoundProperties(MilExpressionType::Scalar, &m_value);
    UnregisterAnimateResource();
}
