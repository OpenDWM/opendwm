// docs/CMilExpressionValue.md (OpenDWM; 10240's CExpressionValue)

#include "CMilExpressionValue.h"
#include "Instrumentation.h"

#include <string.h>

// 10240's GetExpressionTypeChannelCount (0x180101554).
UINT GetExpressionTypeChannelCount(UINT type)
{
    switch (type)
    {
    case MilExpressionType::Scalar:
    case MilExpressionType::Vector2:
    case MilExpressionType::Vector3:
    case MilExpressionType::Vector4:
    case MilExpressionType::Matrix3x2:
    case MilExpressionType::Matrix4x4:
        return type >> 4;
    default:
        return 0;
    }
}

// 10240's CExpressionValue::Reset (0x1801216BC): a scalar's type, without a value.
void CMilExpressionValue::Reset()
{
    type = MilExpressionType::Scalar;
    fValid = false;
    fQuaternion = false;
    memset(rgf, 0, sizeof(rgf));
}

// 10240's CExpressionValue::SetDataType (0x180121750) and the value written after it, as its callers do.
HRESULT CMilExpressionValue::Set(UINT valueType, const float *pValue)
{
    UINT c = GetExpressionTypeChannelCount(valueType);
    if (!c)
        return TraceHR(E_INVALIDARG, 44001);
    type = valueType;
    fQuaternion = false;
    memcpy(rgf, pValue, c * sizeof(float));
    memset(rgf + c, 0, (ARRAYSIZE(rgf) - c) * sizeof(float));
    fValid = true;
    return S_OK;
}

// 10240's CExpressionValue::operator== (0x180121238): the same type and validity, and for a valid value the same floats:
// a scalar compared as a float, the others bit by bit.
bool CMilExpressionValue::operator==(const CMilExpressionValue &other) const
{
    if (type != other.type || fValid != other.fValid)
        return false;
    if (!fValid)
        return true;
    if (type == MilExpressionType::Scalar)
        return rgf[0] == other.rgf[0];
    return memcmp(rgf, other.rgf, GetChannelCount() * sizeof(float)) == 0;
}
