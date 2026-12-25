#pragma once

// docs/CMilExpressionValueStack.md: OpenDWM's value stack of expressions, 10240's CExpressionValueStack: the typed
// values (CMilExpressionValue) a program of nodes works on, and its operators. Each operator takes its operands from
// the top, the last one on top, and leaves its result in the place of the first; E_FAIL for too few operands or a type
// it does not take. One stack serves a frame's expressions (CMilExpressionManager). Not in the original.

#include "CMilExpressionValue.h"
#include "DynArray.h"

class CMilExpressionValueStack
{
public:
    UINT GetDepth() const { return m_values.GetCount(); }
    // Back to an earlier depth (a failed expression's values dropped).
    void SetDepth(UINT depth);
    HRESULT Push(const CMilExpressionValue &value);
    HRESULT PushValue(UINT type, const float *pValue);
    void Pop();
    CMilExpressionValue &Top() const { return m_values.Last(); }

    HRESULT Absolute();
    HRESULT Negate();
    HRESULT Add();
    HRESULT Subtract();
    HRESULT Multiply();
    HRESULT Divide();
    HRESULT Modulus();
    HRESULT Min();
    HRESULT Max();
    HRESULT Clamp();
    HRESULT Scale();
    HRESULT Transform();
    HRESULT MakeVector(UINT c);
    HRESULT MakeMatrix3x2();
    HRESULT MakeMatrix4x4();
    HRESULT TranslateMatrix();
    HRESULT ScaleMatrix();
    HRESULT AxisAngleRotateMatrix(bool fRadians = false);
    HRESULT Swizzle(const BYTE *pbSwizzle);

    // 19041 CExpressionValueStack operators.
    HRESULT Multiply19041();
    HRESULT Divide19041();
    HRESULT Modulus19041();
    HRESULT MakeMatrix4x4_19041();
    HRESULT Inverse();
    HRESULT Lerp();
    HRESULT ColorLerpHsl();
    HRESULT Slerp(bool fNormalizedLerp);
    HRESULT Length(bool fSquared);
    HRESULT Distance(bool fSquared);
    HRESULT Normalize();
    HRESULT Concatenate();
    HRESULT UnaryMath(UINT op19041);
    HRESULT Pow();
    HRESULT Compare(UINT op19041);
    HRESULT BoolBinary(UINT op19041);
    HRESULT BoolNot();
    HRESULT ColorRgb();
    HRESULT ColorHsl();
    HRESULT Matrix3x2FromRotation(UINT cArgs);
    HRESULT Matrix3x2FromScale(UINT cArgs);
    HRESULT Matrix3x2FromSkew(UINT cArgs);
    HRESULT Matrix3x2FromTranslation(UINT cArgs);
    HRESULT Matrix4x4FromScale(UINT cArgs);
    HRESULT Matrix4x4FromTranslation(UINT cArgs);
    HRESULT Matrix4x4FromRotationAxis19041(UINT axis, UINT cArgs);
    HRESULT Matrix4x4FromQuaternion();
    HRESULT Matrix4x4FromPerspective();
    HRESULT Matrix4x4FromPerspectiveFieldOfView();
    HRESULT Matrix4x4FromPerspectiveOffCenter();
    HRESULT FromYawPitchRoll(bool fMatrix);
    HRESULT QuaternionFromAxisAngle();
    HRESULT QuaternionFromRotationMatrix();
    HRESULT VectorDot(UINT c);
    HRESULT Vector3Cross();
    HRESULT VectorTransform(UINT c, bool fNormal);
    HRESULT PopCondition(bool *pfTrue);

    // A swizzle's or a mask's i-th index (MilExpressionSwizzle at pbSwizzle; c indices): kind 1, two bits each in its
    // byte; kind 2, four bits each in 64. E_FAIL for another kind.
    static HRESULT GetSwizzleIndex(const BYTE *pbSwizzle, UINT i, UINT *pIndex);

private:
    // The value iFromTop places below the top.
    CMilExpressionValue *Operand(UINT iFromTop) const { return &m_values[m_values.GetCount() - 1 - iFromTop]; }
    HRESULT Componentwise(UINT op);
    HRESULT Make(UINT c, UINT type);
    HRESULT PopScalars(UINT c, float *pValues, CMilExpressionValue **ppResult);

    DynArray<CMilExpressionValue, 0> m_values;      // the last is the top; 10240 reserves its maximum, ours grows
};
