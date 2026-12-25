#pragma once

// docs/CMilExpressionValue.md: OpenDWM's typed value, 10240's CExpressionValue: a MilExpressionType (a float, a vector,
// a matrix) and its floats, up to 16 of them inline (10240 keeps a matrix on the heap). What a property bag holds, and
// what a resource's typed property is set to or read as (MilProperties.h). Not in the original.

#include "milcore.h"

// 10240's GetExpressionTypeChannelCount (0x180101554): the type's float count (1, 2, 3, 4, 6 or 16); 0 for any other.
UINT GetExpressionTypeChannelCount(UINT type);

struct CMilExpressionValue
{
    UINT type;                  // MilExpressionType
    bool fValid;                // it holds a value
    bool fQuaternion;           // PORT10: a vector4 that is 19041's quaternion (71): its products are
    float rgf[16];              // the value's floats, GetExpressionTypeChannelCount(type) of them

    CMilExpressionValue() { Reset(); }

    void Reset();
    HRESULT Set(UINT valueType, const float *pValue);
    void SetQuaternion(const float *pValue) { Set(MilExpressionType::Vector4, pValue); fQuaternion = true; }
    void SetScalar(float value) { Set(MilExpressionType::Scalar, &value); }
    UINT GetChannelCount() const { return GetExpressionTypeChannelCount(type); }
    bool operator==(const CMilExpressionValue &other) const;
    bool operator!=(const CMilExpressionValue &other) const { return !(*this == other); }
};
