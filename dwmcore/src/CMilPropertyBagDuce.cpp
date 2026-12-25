// docs/CMilPropertyBagDuce.md (OpenDWM; 10240's CPropertyBag, CPropertyBagBase)

#include "CMilPropertyBagDuce.h"
#include "Instrumentation.h"

// 10240's CPropertyBag::IsOfType (0x180120F20): 95, and 94, its base's.
bool CMilPropertyBagDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_PROPERTYBAG;
}

// 10240's CPropertyBagBase::ProcessSetScalarProperty (0x180116560), ProcessSetVector2Property (0x1801165E8),
// ProcessSetVector3Property (0x180116678), ProcessSetVector4Property (0x180116730), ProcessSetMatrix3x2Property
// (0x1801163EC) and ProcessSetMatrix4x4Property (0x1801164A4): the command's value through UpdatePropertyValue. The
// dispatcher has checked the command's size, which is the value's.
HRESULT CMilPropertyBagDuce::ProcessSetProperty(CMilSlaveHandleTable *pTable, const MILCMD_PROPERTYBAG_SETPROPERTY *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    UINT valueType;
    switch (pCmd->type)
    {
    case MilCmdPropertyBagSetScalarProperty:
        valueType = MilExpressionType::Scalar;
        break;
    case MilCmdPropertyBagSetVector2Property:
        valueType = MilExpressionType::Vector2;
        break;
    case MilCmdPropertyBagSetVector3Property:
        valueType = MilExpressionType::Vector3;
        break;
    case MilCmdPropertyBagSetVector4Property:
        valueType = MilExpressionType::Vector4;
        break;
    case MilCmdPropertyBagSetMatrix3x2Property:
        valueType = MilExpressionType::Matrix3x2;
        break;
    default:
        valueType = MilExpressionType::Matrix4x4;
        break;
    }
    return TraceHR(UpdatePropertyValue(pCmd->update, pCmd->property, valueType, reinterpret_cast<const float *>(pCmd + 1)),
                   44011);
}

// 10240's CPropertyBag::UpdatePropertyValue (0x180120F30, 0x180120BB0), AddPropertyValue (0x1801207C0) and
// ChangePropertyValue (0x180120A8C): an id added twice fails (E_UNEXPECTED); a change needs the id
// (HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) with a value of the same type (E_INVALIDARG). 10240 also tells a compiled
// effect that uses the bag (D7f) and traces the value for its diagnostics.
HRESULT CMilPropertyBagDuce::UpdatePropertyValue(UINT update, UINT property, UINT valueType, const float *pValue)
{
    if (!GetExpressionTypeChannelCount(valueType))
        return TraceHR(E_INVALIDARG, 44012);
    const bool fQuaternion = (update & MilPropertyBagUpdate::Quaternion) != 0;
    update &= ~MilPropertyBagUpdate::Quaternion;
    Entry *pEntry = FindProperty(property);
    if (update == MilPropertyBagUpdate::Add)
    {
        if (pEntry)
            return TraceHR(E_UNEXPECTED, 44013);
        Entry entry;
        entry.property = property;
        entry.value.Set(valueType, pValue);
        entry.value.fQuaternion = fQuaternion;
        return TraceHR(m_properties.Add(entry), 44014);
    }
    if (update != MilPropertyBagUpdate::Change)
        return TraceHR(E_INVALIDARG, 44015);
    if (!pEntry)
        return TraceHR(HRESULT_FROM_WIN32(ERROR_NOT_FOUND), 44016);
    if (pEntry->value.type != valueType)
        return TraceHR(E_INVALIDARG, 44017);
    // An animation sets a vector4: the property stays what it was made.
    const bool fWas = pEntry->value.fQuaternion;
    pEntry->value.Set(valueType, pValue);
    pEntry->value.fQuaternion = fWas;
    return S_OK;
}

// 10240's CPropertyBagBase::SetProperty (0x1801167E0).
HRESULT CMilPropertyBagDuce::SetProperty(UINT property, UINT valueType, const float *pValue)
{
    return TraceHR(UpdatePropertyValue(MilPropertyBagUpdate::Change, property, valueType, pValue), 44018);
}

// 10240's CPropertyBagBase::GetSourcePropertyValue (0x180115B20) and CPropertyBag::GetPropertyValue (0x180120E50).
HRESULT CMilPropertyBagDuce::GetSourcePropertyValue(UINT property, CMilExpressionValue *pValue) const
{
    const Entry *pEntry = FindProperty(property);
    if (!pEntry)
        return TraceHR(HRESULT_FROM_WIN32(ERROR_NOT_FOUND), 44019);
    *pValue = pEntry->value;
    return S_OK;
}

// 10240 keeps the values in a table by id (CGenericTableMap); a bag holds a few.
CMilPropertyBagDuce::Entry *CMilPropertyBagDuce::FindProperty(UINT property) const
{
    for (UINT i = 0; i < m_properties.GetCount(); ++i)
    {
        if (m_properties[i].property == property)
            return &m_properties[i];
    }
    return nullptr;
}
