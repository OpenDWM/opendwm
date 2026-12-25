// docs/CMilPrimitiveColorDuce.md (OpenDWM; 10240's CPrimitiveColor)

#include "CMilPrimitiveColorDuce.h"

bool CMilPrimitiveColorDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_PRIMITIVECOLOR;
}

// 10240's CPrimitiveColor::ProcessSetValue (0x180108478): the colour; the groups that use it draw again when it changes.
HRESULT CMilPrimitiveColorDuce::ProcessSetValue(CMilSlaveHandleTable *pTable, const MILCMD_PRIMITIVECOLOR_SETVALUE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    if (m_color.r != pCmd->color.r || m_color.g != pCmd->color.g || m_color.b != pCmd->color.b ||
        m_color.a != pCmd->color.a)
    {
        m_color = pCmd->color;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}

// 10240's CPrimitiveColor::SetProperty (0x1801084E0): red, green, blue and alpha are 1 to 4.
HRESULT CMilPrimitiveColorDuce::SetProperty(UINT property, float value)
{
    float *pField;
    switch (property)
    {
    case MilAnimatedProperty::PrimitiveColorR:
        pField = &m_color.r;
        break;
    case MilAnimatedProperty::PrimitiveColorG:
        pField = &m_color.g;
        break;
    case MilAnimatedProperty::PrimitiveColorB:
        pField = &m_color.b;
        break;
    case MilAnimatedProperty::PrimitiveColorA:
        pField = &m_color.a;
        break;
    default:
        return TraceHR(E_INVALIDARG, 41911);
    }
    if (*pField != value)
    {
        *pField = value;
        NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}
