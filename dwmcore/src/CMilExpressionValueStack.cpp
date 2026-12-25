// docs/CMilExpressionValueStack.md (OpenDWM; 10240's CExpressionValueStack)

#include "CMilExpressionValueStack.h"

#include "D2DMatrix.h"
#include "Instrumentation.h"
#include "KeyframeInterpolation.h"
#include "MilMath.h"

#include <math.h>
#include <string.h>

namespace
{
namespace E = MilExpressionType;

const float c_degreesToRadians = 0.017453292f;      // 10240's AxisAngleRotateMatrix
const float c_floatEpsilon = 1.1920929e-7f;

enum ComponentOp : UINT
{
    OpAbsolute,
    OpNegate,
    OpAdd,
    OpSubtract,
    OpMultiply,
    OpDivide,
};

// A scalar or a vector: the types the componentwise operators take.
bool IsScalarOrVector(UINT type)
{
    return type == E::Scalar || type == E::Vector2 || type == E::Vector3 || type == E::Vector4;
}
}

void CMilExpressionValueStack::SetDepth(UINT depth)
{
    if (depth < m_values.GetCount())
        m_values.SetCount(depth);
}

// 10240's PushConstant overloads (0x180101F58 .. 0x180102254), after its CheckAvailableStackSpace (0x1801010F8).
HRESULT CMilExpressionValueStack::Push(const CMilExpressionValue &value)
{
    return TraceHR(m_values.Add(value), 44201);
}

HRESULT CMilExpressionValueStack::PushValue(UINT type, const float *pValue)
{
    CMilExpressionValue value;
    HRESULT hr = value.Set(type, pValue);
    if (FAILED(hr))
        return TraceHR(hr, 44202);
    return Push(value);
}

void CMilExpressionValueStack::Pop()
{
    m_values.SetCount(m_values.GetCount() - 1);
}

// 10240's Absolute (0x180100C88), Negate (0x180101C08): a scalar or a vector, each float. Add (0x180100E4C), Subtract
// (0x180102B00): two of the same type (19041's take matrices too). Multiply (0x1801019D0): two of the same type, each float, or two 4x4 matrices
// (the lower one times the top one). Divide (0x180101280): each float of the lower one by the top one's; any 0 there
// fails.
HRESULT CMilExpressionValueStack::Componentwise(UINT op)
{
    bool fUnary = op == OpAbsolute || op == OpNegate;
    if (m_values.GetCount() < (fUnary ? 1u : 2u))
        return TraceHR(E_FAIL, 44203);
    CMilExpressionValue *pLower = Operand(fUnary ? 0 : 1);
    const CMilExpressionValue *pTop = Operand(0);
    if (!fUnary && pLower->type != pTop->type)
        return TraceHR(E_FAIL, 44204);
    if (op == OpMultiply && pLower->type == E::Matrix4x4)
    {
        D2DMatrix lower, top, product;
        memcpy(lower.m, pLower->rgf, sizeof(lower.m));
        memcpy(top.m, pTop->rgf, sizeof(top.m));
        D2DMatrixMultiply(&product, &lower, &top);
        pLower->Set(E::Matrix4x4, product.m);
        Pop();
        return S_OK;
    }
    if (!IsScalarOrVector(pLower->type) && op != OpNegate && op != OpAdd && op != OpSubtract)
        return TraceHR(E_FAIL, 44205);
    UINT c = pLower->GetChannelCount();
    float rgf[16];
    for (UINT i = 0; i < c; ++i)
    {
        float a = pLower->rgf[i];
        switch (op)
        {
        case OpAbsolute: rgf[i] = fabsf(a); break;
        case OpNegate: rgf[i] = -a; break;
        case OpAdd: rgf[i] = a + pTop->rgf[i]; break;
        case OpSubtract: rgf[i] = a - pTop->rgf[i]; break;
        case OpMultiply: rgf[i] = pTop->rgf[i] * a; break;
        case OpDivide:
            if (pTop->rgf[i] == 0.0f)
                return TraceHR(E_FAIL, 44206);
            rgf[i] = a / pTop->rgf[i];
            break;
        }
    }
    pLower->Set(pLower->type, rgf);
    if (!fUnary)
        Pop();
    return S_OK;
}

HRESULT CMilExpressionValueStack::Absolute()
{
    return Componentwise(OpAbsolute);
}

HRESULT CMilExpressionValueStack::Negate()
{
    return Componentwise(OpNegate);
}

HRESULT CMilExpressionValueStack::Add()
{
    return Componentwise(OpAdd);
}

HRESULT CMilExpressionValueStack::Subtract()
{
    return Componentwise(OpSubtract);
}

HRESULT CMilExpressionValueStack::Multiply()
{
    return Componentwise(OpMultiply);
}

HRESULT CMilExpressionValueStack::Divide()
{
    return Componentwise(OpDivide);
}

// 10240's Modulus (0x1801018D8): two scalars, the divisor above 0 (a NaN passes, as 10240's comiss does); a negative
// remainder moves up by the divisor.
HRESULT CMilExpressionValueStack::Modulus()
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44207);
    CMilExpressionValue *pLower = Operand(1);
    const CMilExpressionValue *pTop = Operand(0);
    if (pLower->type != pTop->type || pLower->type != E::Scalar)
        return TraceHR(E_FAIL, 44208);
    float divisor = pTop->rgf[0];
    if (divisor <= 0.0f)
        return TraceHR(E_FAIL, 44209);
    float r = fmodf(pLower->rgf[0], divisor);
    if (r < 0.0f)
        r += divisor;
    pLower->SetScalar(r);
    Pop();
    return S_OK;
}

// 10240's Min (0x180101814), Max (0x180101750): two scalars; a NaN on top wins (comiss, ja). 19041's (0x1800DCEE4,
// 0x1800DCCA8) take vectors too, each float.
HRESULT CMilExpressionValueStack::Min()
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44210);
    CMilExpressionValue *pLower = Operand(1);
    const CMilExpressionValue *pTop = Operand(0);
    if (!IsScalarOrVector(pLower->type) || pTop->type != pLower->type)
        return TraceHR(E_FAIL, 44211);
    for (UINT i = 0; i < pLower->GetChannelCount(); ++i)
    {
        if (!(pTop->rgf[i] > pLower->rgf[i]))
            pLower->rgf[i] = pTop->rgf[i];
    }
    Pop();
    return S_OK;
}

HRESULT CMilExpressionValueStack::Max()
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44212);
    CMilExpressionValue *pLower = Operand(1);
    const CMilExpressionValue *pTop = Operand(0);
    if (!IsScalarOrVector(pLower->type) || pTop->type != pLower->type)
        return TraceHR(E_FAIL, 44213);
    for (UINT i = 0; i < pLower->GetChannelCount(); ++i)
    {
        if (!(pLower->rgf[i] > pTop->rgf[i]))
            pLower->rgf[i] = pTop->rgf[i];
    }
    Pop();
    return S_OK;
}

// 10240's Clamp (0x180101150): three scalars, the value, the minimum, the maximum; 19041's (0x18001B678) takes vectors
// too.
HRESULT CMilExpressionValueStack::Clamp()
{
    if (m_values.GetCount() < 3)
        return TraceHR(E_FAIL, 44214);
    CMilExpressionValue *pValue = Operand(2);
    const CMilExpressionValue *pLow = Operand(1), *pHigh = Operand(0);
    if (!IsScalarOrVector(pValue->type) || pLow->type != pValue->type || pHigh->type != pValue->type)
        return TraceHR(E_FAIL, 44215);
    for (UINT i = 0; i < pValue->GetChannelCount(); ++i)
    {
        float v = pValue->rgf[i];
        if (!(v > pLow->rgf[i]))
            v = pLow->rgf[i];
        if (!(pHigh->rgf[i] > v))
            v = pHigh->rgf[i];
        pValue->rgf[i] = v;
    }
    Pop();
    Pop();
    return S_OK;
}

// 10240's Scale (0x180102774): every float of the lower value (a scalar, a vector, a matrix) times the scalar on top.
HRESULT CMilExpressionValueStack::Scale()
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44216);
    CMilExpressionValue *pLower = Operand(1);
    const CMilExpressionValue *pTop = Operand(0);
    if (pTop->type != E::Scalar)
        return TraceHR(E_FAIL, 44217);
    UINT c = pLower->GetChannelCount();
    if (!c)
        return TraceHR(E_FAIL, 44218);
    float rgf[16];
    for (UINT i = 0; i < c; ++i)
        rgf[i] = pTop->rgf[0] * pLower->rgf[i];
    pLower->Set(pLower->type, rgf);
    Pop();
    return S_OK;
}

// 10240's Transform (0x180102F90): a vector2 by the 3x2 matrix on top, a vector4 by the 4x4 matrix on top (row vectors);
// either with another matrix fails. Any other lower value stays as it is, and the top goes.
HRESULT CMilExpressionValueStack::Transform()
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44219);
    CMilExpressionValue *pLower = Operand(1);
    const float *m = Operand(0)->rgf;
    if (pLower->type == E::Vector2)
    {
        if (Operand(0)->type != E::Matrix3x2)
            return TraceHR(E_FAIL, 44220);
        float x = pLower->rgf[0];
        float y = pLower->rgf[1];
        float rgf[2] = {x * m[0] + y * m[2] + m[4], x * m[1] + y * m[3] + m[5]};
        pLower->Set(E::Vector2, rgf);
    }
    else if (pLower->type == E::Vector4)
    {
        if (Operand(0)->type != E::Matrix4x4)
            return TraceHR(E_FAIL, 44221);
        const float *v = pLower->rgf;
        float rgf[4];
        for (UINT j = 0; j < 4; ++j)
            rgf[j] = v[0] * m[j] + v[1] * m[4 + j] + v[2] * m[8 + j] + v[3] * m[12 + j];
        pLower->Set(E::Vector4, rgf);
    }
    Pop();
    return S_OK;
}

// c scalars into one value of type: the first one lowest.
HRESULT CMilExpressionValueStack::Make(UINT c, UINT type)
{
    if (m_values.GetCount() < c)
        return TraceHR(E_FAIL, 44222);
    float rgf[16];
    for (UINT i = 0; i < c; ++i)
    {
        const CMilExpressionValue *pValue = Operand(c - 1 - i);
        if (pValue->type != E::Scalar)
            return TraceHR(E_FAIL, 44223);
        rgf[i] = pValue->rgf[0];
    }
    Operand(c - 1)->Set(type, rgf);
    m_values.SetCount(m_values.GetCount() - (c - 1));
    return S_OK;
}

// 10240's Vector2 (0x18010333C), Vector3 (0x1801033FC), Vector4 (0x1801034E0).
HRESULT CMilExpressionValueStack::MakeVector(UINT c)
{
    static const UINT c_rgType[] = {0, E::Scalar, E::Vector2, E::Vector3, E::Vector4};
    return Make(c, c_rgType[c]);
}

// 10240's Matrix3x2 (0x180101584): {m11, m12, m21, m22, dx, dy}.
HRESULT CMilExpressionValueStack::MakeMatrix3x2()
{
    return Make(6, E::Matrix3x2);
}

// 10240's Matrix4x4 (0x180101668): row by row.
HRESULT CMilExpressionValueStack::MakeMatrix4x4()
{
    return Make(16, E::Matrix4x4);
}

// 10240's TranslateMatrix (0x180103148): a vector3's translation, ScaleMatrix (0x1801029FC): its scale.
HRESULT CMilExpressionValueStack::TranslateMatrix()
{
    if (m_values.GetCount() < 1)
        return TraceHR(E_FAIL, 44224);
    CMilExpressionValue *pTop = Operand(0);
    if (pTop->type != E::Vector3)
        return TraceHR(E_FAIL, 44225);
    D2DMatrix matrix;
    D2DMatrixTranslation(&matrix, pTop->rgf[0], pTop->rgf[1], pTop->rgf[2]);
    pTop->Set(E::Matrix4x4, matrix.m);
    return S_OK;
}

HRESULT CMilExpressionValueStack::ScaleMatrix()
{
    if (m_values.GetCount() < 1)
        return TraceHR(E_FAIL, 44226);
    CMilExpressionValue *pTop = Operand(0);
    if (pTop->type != E::Vector3)
        return TraceHR(E_FAIL, 44227);
    D2DMatrix matrix;
    D2DMatrixScaling(&matrix, pTop->rgf[0], pTop->rgf[1], pTop->rgf[2]);
    pTop->Set(E::Matrix4x4, matrix.m);
    return S_OK;
}

// 10240's AxisAngleRotateMatrix (0x180101028): a vector3's axis, the scalar on top's angle in degrees. PORT10: 19041's
// Matrix4x4FromAxisAngle (0x1801FDCF4) is in radians.
HRESULT CMilExpressionValueStack::AxisAngleRotateMatrix(bool fRadians)
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44228);
    CMilExpressionValue *pAxis = Operand(1);
    const CMilExpressionValue *pAngle = Operand(0);
    if (pAxis->type != E::Vector3 || pAngle->type != E::Scalar)
        return TraceHR(E_FAIL, 44229);
    D2DMatrix matrix;
    D2DMatrixRotationAxis(&matrix, pAxis->rgf[0], pAxis->rgf[1], pAxis->rgf[2],
                          fRadians ? pAngle->rgf[0] : pAngle->rgf[0] * c_degreesToRadians);
    pAxis->Set(E::Matrix4x4, matrix.m);
    Pop();
    return S_OK;
}

// The index part of 10240's Swizzle (0x180102CD8) and of CBaseExpression::SetOutputValue's mask (0x18010EAA8).
HRESULT CMilExpressionValueStack::GetSwizzleIndex(const BYTE *pbSwizzle, UINT i, UINT *pIndex)
{
    UINT c = pbSwizzle[0];
    UINT kind;
    memcpy(&kind, pbSwizzle + 4, sizeof(kind));
    if (kind == MilExpressionMaskKind::Vector)
    {
        *pIndex = (static_cast<UINT>(pbSwizzle[8]) >> (2 * (c - i - 1))) & 3;
    }
    else if (kind == MilExpressionMaskKind::Matrix)
    {
        UINT64 data;
        memcpy(&data, pbSwizzle + 8, sizeof(data));
        *pIndex = static_cast<UINT>(data >> (4 * (c - i) - 4)) & 0xF;
    }
    else
    {
        return TraceHR(E_FAIL, 44230);
    }
    return S_OK;
}

// 10240's Swizzle (0x180102CD8): the top value's floats by the swizzle's indices, as a scalar, vector or matrix of their
// count (1, 2, 3, 4, 6 or 16). 10240 fails on the 17th index; ours on a count above 16, before reading it (the same
// failure, without the shift past 32 bits).
HRESULT CMilExpressionValueStack::Swizzle(const BYTE *pbSwizzle)
{
    if (m_values.GetCount() < 1)
        return TraceHR(E_FAIL, 44231);
    CMilExpressionValue *pTop = Operand(0);
    UINT c = pbSwizzle[0];
    UINT cSource = pTop->GetChannelCount();
    if (c > 16)
        return TraceHR(E_FAIL, 44232);
    float rgf[16] = {};
    for (UINT i = 0; i < c; ++i)
    {
        UINT index;
        HRESULT hr = GetSwizzleIndex(pbSwizzle, i, &index);
        if (FAILED(hr))
            return hr;
        if (index >= cSource)
            return TraceHR(E_FAIL, 44233);
        rgf[i] = pTop->rgf[index];
    }
    UINT type;
    switch (c)
    {
    case 1: type = E::Scalar; break;
    case 2: type = E::Vector2; break;
    case 3: type = E::Vector3; break;
    case 4: type = E::Vector4; break;
    case 6: type = E::Matrix3x2; break;
    case 16: type = E::Matrix4x4; break;
    default: return TraceHR(E_FAIL, 44234);
    }
    pTop->Set(type, rgf);
    return S_OK;
}

// ---------------------------------------------------------------------------------------------------------------------
// 19041 CExpressionValueStack operators.

namespace
{
// 19041's D3DXQuaternionMultiply (0x18021D768): the rotation q1, then q2.
void MultiplyQuaternions(const float *q1, const float *q2, float *pOut)
{
    const float x = q2[3] * q1[0] + q2[0] * q1[3] + q2[1] * q1[2] - q2[2] * q1[1];
    const float y = q2[3] * q1[1] - q2[0] * q1[2] + q2[1] * q1[3] + q2[2] * q1[0];
    const float z = q2[3] * q1[2] + q2[0] * q1[1] - q2[1] * q1[0] + q2[2] * q1[3];
    const float w = q2[3] * q1[3] - q2[0] * q1[0] - q2[1] * q1[1] - q2[2] * q1[2];
    pOut[0] = x;
    pOut[1] = y;
    pOut[2] = z;
    pOut[3] = w;
}

float DotQuaternions(const float *a, const float *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
}

float Clamp01(float v)
{
    return v > 0.0f ? (v < 1.0f ? v : 1.0f) : 0.0f;
}
}

// 19041 CExpressionValueStack::Multiply (0x18005C7D8): adds Matrix3x2 * Matrix3x2 and Scalar * T / T * Scalar; two
// quaternions: the top one's rotation, then the lower one's.
HRESULT CMilExpressionValueStack::Multiply19041()
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44295);
    CMilExpressionValue *pLower = Operand(1);
    const CMilExpressionValue *pTop = Operand(0);
    if (pLower->fQuaternion != pTop->fQuaternion)       // 19041 scales no quaternion
        return TraceHR(E_FAIL, 45025);
    if (pLower->fQuaternion)
    {
        float rgf[4];
        MultiplyQuaternions(pTop->rgf, pLower->rgf, rgf);
        pLower->SetQuaternion(rgf);
        Pop();
        return S_OK;
    }
    if (pLower->type == E::Matrix3x2 && pTop->type == E::Matrix3x2)
    {
        const float *a = pLower->rgf, *b = pTop->rgf;
        float r[6] = {
            a[0] * b[0] + a[1] * b[2],
            a[0] * b[1] + a[1] * b[3],
            a[2] * b[0] + a[3] * b[2],
            a[2] * b[1] + a[3] * b[3],
            a[4] * b[0] + a[5] * b[2] + b[4],
            a[4] * b[1] + a[5] * b[3] + b[5],
        };
        pLower->Set(E::Matrix3x2, r);
        Pop();
        return S_OK;
    }
    if (pLower->type != pTop->type)
    {
        if (pTop->type == E::Scalar)
            return Scale();
        if (pLower->type == E::Scalar)
        {
            float s = pLower->rgf[0];
            UINT c = pTop->GetChannelCount();
            if (!c)
                return TraceHR(E_FAIL, 44296);
            float rgf[16];
            for (UINT i = 0; i < c; ++i)
                rgf[i] = s * pTop->rgf[i];
            pLower->Set(pTop->type, rgf);
            Pop();
            return S_OK;
        }
        return TraceHR(E_FAIL, 44297);
    }
    return Multiply();
}

// 19041 CExpressionValueStack::Divide (0x18005CB94): allows Vec/Mat / Scalar in addition to T / T; a quaternion by one:
// times its inverse (a 0 in it fails, as in a vector).
HRESULT CMilExpressionValueStack::Divide19041()
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44298);
    CMilExpressionValue *pLower = Operand(1);
    const CMilExpressionValue *pTop = Operand(0);
    if (pLower->type != pTop->type && pTop->type == E::Scalar)
    {
        float d = pTop->rgf[0];
        if (d == 0.0f)
            return TraceHR(E_FAIL, 44299);
        UINT c = pLower->GetChannelCount();
        if (!c)
            return TraceHR(E_FAIL, 44300);
        for (UINT i = 0; i < c; ++i)
            pLower->rgf[i] /= d;
        Pop();
        return S_OK;
    }
    if (pLower->fQuaternion && pTop->fQuaternion)
    {
        const float *q = pTop->rgf;
        if (q[0] == 0.0f || q[1] == 0.0f || q[2] == 0.0f || q[3] == 0.0f)
            return TraceHR(E_FAIL, 45005);
        const float scale = 1.0f / DotQuaternions(q, q);
        const float inverse[4] = {-q[0] * scale, -q[1] * scale, -q[2] * scale, q[3] * scale};
        float rgf[4];
        MultiplyQuaternions(inverse, pLower->rgf, rgf);
        pLower->SetQuaternion(rgf);
        Pop();
        return S_OK;
    }
    return Divide();
}

// 19041's Modulus (0x1801FF450): the remainder has the lower one's sign.
HRESULT CMilExpressionValueStack::Modulus19041()
{
    if (m_values.GetCount() < 2 || Operand(1)->type != E::Scalar || Operand(0)->type != E::Scalar ||
        !(Operand(0)->rgf[0] > 0.0f))
        return TraceHR(E_FAIL, 45023);
    Operand(1)->SetScalar(fmodf(Operand(1)->rgf[0], Operand(0)->rgf[0]));
    Pop();
    return S_OK;
}

// 19041 CExpressionValueStack::Matrix4x4 (0x18005D294): 16 scalars, or promotes a single Matrix3x2 to Matrix4x4.
HRESULT CMilExpressionValueStack::MakeMatrix4x4_19041()
{
    if (m_values.GetCount() >= 1 && Operand(0)->type == E::Matrix3x2)
    {
        CMilExpressionValue *pTop = Operand(0);
        const float *v = pTop->rgf;
        float m[16] = {
            v[0], v[1], 0.0f, 0.0f,
            v[2], v[3], 0.0f, 0.0f,
            0.0f, 0.0f, 1.0f, 0.0f,
            v[4], v[5], 0.0f, 1.0f,
        };
        pTop->Set(E::Matrix4x4, m);
        return S_OK;
    }
    return MakeMatrix4x4();
}

HRESULT CMilExpressionValueStack::Inverse()
{
    if (m_values.GetCount() < 1)
        return TraceHR(E_FAIL, 44235);
    CMilExpressionValue *pTop = Operand(0);
    if (pTop->type == E::Matrix3x2)
    {
        const float *m = pTop->rgf;
        float det = m[0] * m[3] - m[1] * m[2];
        if (det == 0.0f)
            return TraceHR(E_FAIL, 44236);
        float inv = 1.0f / det;
        float r[6] = {
            m[3] * inv, -m[1] * inv,
            -m[2] * inv, m[0] * inv,
            (m[2] * m[5] - m[3] * m[4]) * inv,
            (m[1] * m[4] - m[0] * m[5]) * inv,
        };
        pTop->Set(E::Matrix3x2, r);
        return S_OK;
    }
    if (pTop->type == E::Matrix4x4)
    {
        D2DMatrix src, dst;
        memcpy(src.m, pTop->rgf, sizeof(src.m));
        float det = 0.0f;
        if (!D2DMatrixInverse(&dst, &det, &src))
            return TraceHR(E_FAIL, 44237);
        pTop->Set(E::Matrix4x4, dst.m);
        return S_OK;
    }
    return TraceHR(E_FAIL, 44238);
}

// 19041's Lerp (0x1801FCCCC) and ColorLerpRgb (0x1801FB948): two values of the same type, the progress on top within 0
// and 1.
HRESULT CMilExpressionValueStack::Lerp()
{
    if (m_values.GetCount() < 3)
        return TraceHR(E_FAIL, 44239);
    CMilExpressionValue *pA = Operand(2);
    const CMilExpressionValue *pB = Operand(1);
    const CMilExpressionValue *pT = Operand(0);
    if (pA->type != pB->type || pT->type != E::Scalar)
        return TraceHR(E_FAIL, 44240);
    float t = Clamp01(pT->rgf[0]);
    UINT c = pA->GetChannelCount();
    for (UINT i = 0; i < c; ++i)
        pA->rgf[i] = pA->rgf[i] + (pB->rgf[i] - pA->rgf[i]) * t;
    Pop();
    Pop();
    return S_OK;
}

// 19041's ColorLerpHsl (0x180004450): the hue the way of the numbers, not the short one. ColorLerp is this one too.
HRESULT CMilExpressionValueStack::ColorLerpHsl()
{
    if (m_values.GetCount() < 3)
        return TraceHR(E_FAIL, 45006);
    CMilExpressionValue *pA = Operand(2);
    const CMilExpressionValue *pB = Operand(1);
    const CMilExpressionValue *pT = Operand(0);
    if (pA->type != E::Vector4 || pB->type != E::Vector4 || pT->type != E::Scalar)
        return TraceHR(E_FAIL, 45007);
    const double t = Clamp01(pT->rgf[0]);
    double rgA[3], rgB[3], hslA[3], hslB[3], rgb[3];
    for (UINT i = 0; i < 3; ++i)
    {
        rgA[i] = pA->rgf[i];
        rgB[i] = pB->rgf[i];
    }
    KeyframeInterpolation::ToHsl(rgA, hslA);
    KeyframeInterpolation::ToHsl(rgB, hslB);
    for (UINT i = 0; i < 3; ++i)
        hslA[i] += (hslB[i] - hslA[i]) * t;
    KeyframeInterpolation::FromHsl(hslA[0], hslA[1], hslA[2], rgb);
    const float rgf[4] = {static_cast<float>(rgb[0]), static_cast<float>(rgb[1]), static_cast<float>(rgb[2]),
                          static_cast<float>(pA->rgf[3] + (pB->rgf[3] - pA->rgf[3]) * t)};
    pA->Set(E::Vector4, rgf);
    Pop();
    Pop();
    return S_OK;
}

// 19041's Slerp (0x180200DA8; D3DXQuaternionSlerp 0x18021DA64), and QuaternionFromLerp (0x18020038C;
// D3DXQuaternionLerp 0x18021D67C), whose result is normalized: two quaternions, the short way round.
HRESULT CMilExpressionValueStack::Slerp(bool fNormalizedLerp)
{
    if (m_values.GetCount() < 3)
        return TraceHR(E_FAIL, 45008);
    CMilExpressionValue *pA = Operand(2);
    const CMilExpressionValue *pB = Operand(1);
    if (pA->type != E::Vector4 || pB->type != E::Vector4 || Operand(0)->type != E::Scalar)
        return TraceHR(E_FAIL, 45009);
    float b = Operand(0)->rgf[0];
    float a = 1.0f - b;
    float dot = DotQuaternions(pA->rgf, pB->rgf);
    const float sign = dot < 0.0f ? -1.0f : 1.0f;
    dot *= sign;
    if (!fNormalizedLerp && 1.0f - dot > c_floatEpsilon)
    {
        const float sine = sqrtf(1.0f - dot * dot);
        const float angle = atan2f(sine, dot);
        a = sinf(angle * a) / sine;
        b = sinf(angle * b) / sine;
    }
    float rgf[4];
    for (UINT i = 0; i < 4; ++i)
        rgf[i] = pA->rgf[i] * a + pB->rgf[i] * b * sign;
    if (fNormalizedLerp)
    {
        const float length = sqrtf(DotQuaternions(rgf, rgf));
        if (length == 0.0f)
            return TraceHR(E_FAIL, 45010);
        for (float &f : rgf)
            f /= length;
    }
    pA->SetQuaternion(rgf);
    Pop();
    Pop();
    return S_OK;
}

HRESULT CMilExpressionValueStack::Length(bool fSquared)
{
    if (m_values.GetCount() < 1)
        return TraceHR(E_FAIL, 44241);
    CMilExpressionValue *pTop = Operand(0);
    if (!IsScalarOrVector(pTop->type))
        return TraceHR(E_FAIL, 44242);
    UINT c = pTop->GetChannelCount();
    float sum = 0.0f;
    for (UINT i = 0; i < c; ++i)
        sum += pTop->rgf[i] * pTop->rgf[i];
    pTop->SetScalar(fSquared ? sum : sqrtf(sum));
    return S_OK;
}

HRESULT CMilExpressionValueStack::Distance(bool fSquared)
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44243);
    CMilExpressionValue *pA = Operand(1);
    const CMilExpressionValue *pB = Operand(0);
    if (!IsScalarOrVector(pA->type) || pA->type != pB->type)
        return TraceHR(E_FAIL, 44244);
    UINT c = pA->GetChannelCount();
    float sum = 0.0f;
    for (UINT i = 0; i < c; ++i)
    {
        float d = pA->rgf[i] - pB->rgf[i];
        sum += d * d;
    }
    pA->SetScalar(fSquared ? sum : sqrtf(sum));
    Pop();
    return S_OK;
}

HRESULT CMilExpressionValueStack::Normalize()
{
    if (m_values.GetCount() < 1)
        return TraceHR(E_FAIL, 44245);
    CMilExpressionValue *pTop = Operand(0);
    if (!IsScalarOrVector(pTop->type))
        return TraceHR(E_FAIL, 44246);
    UINT c = pTop->GetChannelCount();
    float sum = 0.0f;
    for (UINT i = 0; i < c; ++i)
        sum += pTop->rgf[i] * pTop->rgf[i];
    float len = sqrtf(sum);
    if (len > 0.0f)
    {
        float inv = 1.0f / len;
        for (UINT i = 0; i < c; ++i)
            pTop->rgf[i] *= inv;
    }
    return S_OK;
}

// 19041's Concatenate (0x1801FBB54): two quaternions, the lower one's rotation, then the top one's.
HRESULT CMilExpressionValueStack::Concatenate()
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44247);
    if (Operand(1)->type != E::Vector4 || Operand(0)->type != E::Vector4)
        return TraceHR(E_FAIL, 44248);
    float rgf[4];
    MultiplyQuaternions(Operand(1)->rgf, Operand(0)->rgf, rgf);
    Operand(1)->SetQuaternion(rgf);
    Pop();
    return S_OK;
}

HRESULT CMilExpressionValueStack::UnaryMath(UINT op19041)
{
    if (m_values.GetCount() < 1)
        return TraceHR(E_FAIL, 44249);
    CMilExpressionValue *pTop = Operand(0);
    if (pTop->type != E::Scalar)
        return TraceHR(E_FAIL, 44250);
    float x = pTop->rgf[0];
    switch (op19041)
    {
    case 35: x = sinf(x); break;
    case 36: x = asinf(x); break;
    case 37: x = cosf(x); break;
    case 38: x = acosf(x); break;
    case 39: x = tanf(x); break;
    case 40: x = atanf(x); break;
    case 41: x = ceilf(x); break;
    case 42: x = floorf(x); break;
    case 43:                                        // 0x180200970: a half to the even one
        x = fabsf(x - floorf(x)) == 0.5f ? 2.0f * floorf(x * 0.5f + 0.5f) : floorf(x + 0.5f);
        break;
    case 44: x = sqrtf(x); break;
    case 46: x = x * x; break;
    case 47: x = log10f(x); break;
    case 48: x = logf(x); break;
    case 49: x = x * (1.0f / c_degreesToRadians); break;
    case 50: x = x * c_degreesToRadians; break;
    default: return TraceHR(E_FAIL, 44251);
    }
    pTop->SetScalar(x);
    return S_OK;
}

HRESULT CMilExpressionValueStack::Pow()
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44252);
    CMilExpressionValue *pBase = Operand(1);
    const CMilExpressionValue *pExp = Operand(0);
    if (pBase->type != E::Scalar || pExp->type != E::Scalar)
        return TraceHR(E_FAIL, 44253);
    pBase->SetScalar(powf(pBase->rgf[0], pExp->rgf[0]));
    Pop();
    return S_OK;
}

HRESULT CMilExpressionValueStack::Compare(UINT op19041)
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44254);
    CMilExpressionValue *pA = Operand(1);
    const CMilExpressionValue *pB = Operand(0);
    if (pA->type != pB->type)
        return TraceHR(E_FAIL, 44255);
    bool fRes = false;
    if (op19041 == 53 || op19041 == 54)
    {
        UINT c = pA->GetChannelCount();
        bool fEq = true;
        for (UINT i = 0; i < c; ++i)
        {
            if (pA->rgf[i] != pB->rgf[i])
            {
                fEq = false;
                break;
            }
        }
        fRes = (op19041 == 53) ? fEq : !fEq;
    }
    else
    {
        if (pA->type != E::Scalar)
            return TraceHR(E_FAIL, 44256);
        float a = pA->rgf[0], b = pB->rgf[0];
        if (op19041 == 55) fRes = a < b;
        else if (op19041 == 56) fRes = a <= b;
        else if (op19041 == 57) fRes = a > b;
        else if (op19041 == 58) fRes = a >= b;
        else return TraceHR(E_FAIL, 44257);
    }
    pA->SetScalar(fRes ? 1.0f : 0.0f);
    Pop();
    return S_OK;
}

HRESULT CMilExpressionValueStack::BoolBinary(UINT op19041)
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44258);
    CMilExpressionValue *pA = Operand(1);
    const CMilExpressionValue *pB = Operand(0);
    if (pA->type != E::Scalar || pB->type != E::Scalar)
        return TraceHR(E_FAIL, 44259);
    bool a = pA->rgf[0] != 0.0f;
    bool b = pB->rgf[0] != 0.0f;
    pA->SetScalar((op19041 == 59 ? (a && b) : (a || b)) ? 1.0f : 0.0f);
    Pop();
    return S_OK;
}

HRESULT CMilExpressionValueStack::BoolNot()
{
    if (m_values.GetCount() < 1)
        return TraceHR(E_FAIL, 44260);
    CMilExpressionValue *pTop = Operand(0);
    if (pTop->type != E::Scalar)
        return TraceHR(E_FAIL, 44261);
    pTop->SetScalar(pTop->rgf[0] == 0.0f ? 1.0f : 0.0f);
    return S_OK;
}

// 19041 CExpressionValueStack::ColorRgb (0x18001C098): takes (a, r, g, b) in [0..255], outputs RGBA [0..1].
HRESULT CMilExpressionValueStack::ColorRgb()
{
    if (m_values.GetCount() < 4)
        return TraceHR(E_FAIL, 44262);
    float a = Operand(3)->rgf[0], r = Operand(2)->rgf[0], g = Operand(1)->rgf[0], b = Operand(0)->rgf[0];
    if (Operand(3)->type != E::Scalar || Operand(2)->type != E::Scalar ||
        Operand(1)->type != E::Scalar || Operand(0)->type != E::Scalar)
        return TraceHR(E_FAIL, 44263);
    auto clamp255 = [](float v) { return (v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v)) / 255.0f; };
    float rgf[4] = {clamp255(r), clamp255(g), clamp255(b), clamp255(a)};
    Operand(3)->Set(E::Vector4, rgf);
    m_values.SetCount(m_values.GetCount() - 3);
    return S_OK;
}

// 19041's ColorHsl (0x1801FB744): the hue in radians, the saturation and the lightness within 0 and 1.
HRESULT CMilExpressionValueStack::ColorHsl()
{
    float rgf[4];
    CMilExpressionValue *pResult;
    HRESULT hr = PopScalars(3, rgf, &pResult);
    if (FAILED(hr))
        return TraceHR(hr, 45011);
    double rgb[3];
    KeyframeInterpolation::FromHsl(fmodf(rgf[0], 6.2831855f), Clamp01(rgf[1]), Clamp01(rgf[2]), rgb);
    for (UINT i = 0; i < 3; ++i)
        rgf[i] = static_cast<float>(rgb[i]);
    rgf[3] = 1.0f;
    return pResult->Set(E::Vector4, rgf);
}

// The c scalars on top, the first the lowest; its place is the result's.
HRESULT CMilExpressionValueStack::PopScalars(UINT c, float *pValues, CMilExpressionValue **ppResult)
{
    if (m_values.GetCount() < c)
        return E_FAIL;
    for (UINT i = 0; i < c; ++i)
    {
        const CMilExpressionValue *p = Operand(c - 1 - i);
        if (p->type != E::Scalar)
            return E_FAIL;
        pValues[i] = p->rgf[0];
    }
    m_values.SetCount(m_values.GetCount() - (c - 1));
    *ppResult = Operand(0);
    return S_OK;
}

HRESULT CMilExpressionValueStack::Matrix3x2FromRotation(UINT cArgs)
{
    if (m_values.GetCount() < cArgs || (cArgs != 1 && cArgs != 2))
        return TraceHR(E_FAIL, 44264);
    const CMilExpressionValue *pAngle = Operand(cArgs - 1);
    if (pAngle->type != E::Scalar)
        return TraceHR(E_FAIL, 44265);
    float cx = 0.0f, cy = 0.0f;
    if (cArgs == 2)
    {
        if (Operand(0)->type != E::Vector2)
            return TraceHR(E_FAIL, 44266);
        cx = Operand(0)->rgf[0];
        cy = Operand(0)->rgf[1];
    }
    float c = cosf(pAngle->rgf[0]), s = sinf(pAngle->rgf[0]);
    float m[6] = {c, s, -s, c, cx - c * cx + s * cy, cy - s * cx - c * cy};
    Operand(cArgs - 1)->Set(E::Matrix3x2, m);
    m_values.SetCount(m_values.GetCount() - (cArgs - 1));
    return S_OK;
}

HRESULT CMilExpressionValueStack::Matrix3x2FromScale(UINT cArgs)
{
    if (m_values.GetCount() < cArgs || cArgs < 1 || cArgs > 3)
        return TraceHR(E_FAIL, 44267);
    float sx = 1.0f, sy = 1.0f, cx = 0.0f, cy = 0.0f;
    if (cArgs == 1)
    {
        if (Operand(0)->type == E::Vector2) { sx = Operand(0)->rgf[0]; sy = Operand(0)->rgf[1]; }
        else if (Operand(0)->type == E::Scalar) { sx = sy = Operand(0)->rgf[0]; }
        else return TraceHR(E_FAIL, 44268);
    }
    else if (cArgs == 2)
    {
        if (Operand(1)->type == E::Scalar && Operand(0)->type == E::Scalar)
        { sx = Operand(1)->rgf[0]; sy = Operand(0)->rgf[0]; }
        else if (Operand(1)->type == E::Vector2 && Operand(0)->type == E::Vector2)
        { sx = Operand(1)->rgf[0]; sy = Operand(1)->rgf[1]; cx = Operand(0)->rgf[0]; cy = Operand(0)->rgf[1]; }
        else if (Operand(1)->type == E::Scalar && Operand(0)->type == E::Vector2)
        { sx = sy = Operand(1)->rgf[0]; cx = Operand(0)->rgf[0]; cy = Operand(0)->rgf[1]; }
        else return TraceHR(E_FAIL, 44269);
    }
    else
    {
        if (Operand(2)->type != E::Scalar || Operand(1)->type != E::Scalar || Operand(0)->type != E::Vector2)
            return TraceHR(E_FAIL, 44270);
        sx = Operand(2)->rgf[0]; sy = Operand(1)->rgf[0]; cx = Operand(0)->rgf[0]; cy = Operand(0)->rgf[1];
    }
    float m[6] = {sx, 0.0f, 0.0f, sy, cx * (1.0f - sx), cy * (1.0f - sy)};
    Operand(cArgs - 1)->Set(E::Matrix3x2, m);
    m_values.SetCount(m_values.GetCount() - (cArgs - 1));
    return S_OK;
}

HRESULT CMilExpressionValueStack::Matrix3x2FromSkew(UINT cArgs)
{
    if (m_values.GetCount() < cArgs || (cArgs != 2 && cArgs != 3))
        return TraceHR(E_FAIL, 44271);
    if (Operand(cArgs - 1)->type != E::Scalar || Operand(cArgs - 2)->type != E::Scalar)
        return TraceHR(E_FAIL, 44272);
    float tx = tanf(Operand(cArgs - 1)->rgf[0]), ty = tanf(Operand(cArgs - 2)->rgf[0]);
    float cx = 0.0f, cy = 0.0f;
    if (cArgs == 3)
    {
        if (Operand(0)->type != E::Vector2)
            return TraceHR(E_FAIL, 44273);
        cx = Operand(0)->rgf[0]; cy = Operand(0)->rgf[1];
    }
    float m[6] = {1.0f, ty, tx, 1.0f, -cy * tx, -cx * ty};
    Operand(cArgs - 1)->Set(E::Matrix3x2, m);
    m_values.SetCount(m_values.GetCount() - (cArgs - 1));
    return S_OK;
}

HRESULT CMilExpressionValueStack::Matrix3x2FromTranslation(UINT cArgs)
{
    if (m_values.GetCount() < cArgs || (cArgs != 1 && cArgs != 2))
        return TraceHR(E_FAIL, 44274);
    float dx = 0.0f, dy = 0.0f;
    if (cArgs == 1)
    {
        if (Operand(0)->type != E::Vector2)
            return TraceHR(E_FAIL, 44275);
        dx = Operand(0)->rgf[0]; dy = Operand(0)->rgf[1];
    }
    else
    {
        if (Operand(1)->type != E::Scalar || Operand(0)->type != E::Scalar)
            return TraceHR(E_FAIL, 44276);
        dx = Operand(1)->rgf[0]; dy = Operand(0)->rgf[0];
    }
    float m[6] = {1.0f, 0.0f, 0.0f, 1.0f, dx, dy};
    Operand(cArgs - 1)->Set(E::Matrix3x2, m);
    m_values.SetCount(m_values.GetCount() - (cArgs - 1));
    return S_OK;
}

HRESULT CMilExpressionValueStack::Matrix4x4FromScale(UINT cArgs)
{
    if (m_values.GetCount() < cArgs || cArgs < 1 || cArgs > 4)
        return TraceHR(E_FAIL, 44277);
    float sx = 1.0f, sy = 1.0f, sz = 1.0f, cx = 0.0f, cy = 0.0f, cz = 0.0f;
    if (cArgs == 1)
    {
        if (Operand(0)->type == E::Vector3) { sx = Operand(0)->rgf[0]; sy = Operand(0)->rgf[1]; sz = Operand(0)->rgf[2]; }
        else if (Operand(0)->type == E::Scalar) { sx = sy = sz = Operand(0)->rgf[0]; }
        else return TraceHR(E_FAIL, 44278);
    }
    else if (cArgs == 2)
    {
        if (Operand(1)->type == E::Vector3 && Operand(0)->type == E::Vector3)
        {
            sx = Operand(1)->rgf[0]; sy = Operand(1)->rgf[1]; sz = Operand(1)->rgf[2];
            cx = Operand(0)->rgf[0]; cy = Operand(0)->rgf[1]; cz = Operand(0)->rgf[2];
        }
        else if (Operand(1)->type == E::Scalar && Operand(0)->type == E::Vector3)
        {
            sx = sy = sz = Operand(1)->rgf[0];
            cx = Operand(0)->rgf[0]; cy = Operand(0)->rgf[1]; cz = Operand(0)->rgf[2];
        }
        else return TraceHR(E_FAIL, 44279);
    }
    else if (cArgs == 3)
    {
        if (Operand(2)->type != E::Scalar || Operand(1)->type != E::Scalar || Operand(0)->type != E::Scalar)
            return TraceHR(E_FAIL, 44280);
        sx = Operand(2)->rgf[0]; sy = Operand(1)->rgf[0]; sz = Operand(0)->rgf[0];
    }
    else
    {
        if (Operand(3)->type != E::Scalar || Operand(2)->type != E::Scalar || Operand(1)->type != E::Scalar ||
            Operand(0)->type != E::Vector3)
            return TraceHR(E_FAIL, 44281);
        sx = Operand(3)->rgf[0]; sy = Operand(2)->rgf[0]; sz = Operand(1)->rgf[0];
        cx = Operand(0)->rgf[0]; cy = Operand(0)->rgf[1]; cz = Operand(0)->rgf[2];
    }
    D2DMatrix m;
    D2DMatrixScaling(&m, sx, sy, sz);
    m.m[12] = cx * (1.0f - sx);
    m.m[13] = cy * (1.0f - sy);
    m.m[14] = cz * (1.0f - sz);
    Operand(cArgs - 1)->Set(E::Matrix4x4, m.m);
    m_values.SetCount(m_values.GetCount() - (cArgs - 1));
    return S_OK;
}

HRESULT CMilExpressionValueStack::Matrix4x4FromTranslation(UINT cArgs)
{
    if (m_values.GetCount() < cArgs || (cArgs != 1 && cArgs != 3))
        return TraceHR(E_FAIL, 44282);
    float dx = 0.0f, dy = 0.0f, dz = 0.0f;
    if (cArgs == 1)
    {
        if (Operand(0)->type != E::Vector3)
            return TraceHR(E_FAIL, 44283);
        dx = Operand(0)->rgf[0]; dy = Operand(0)->rgf[1]; dz = Operand(0)->rgf[2];
    }
    else
    {
        if (Operand(2)->type != E::Scalar || Operand(1)->type != E::Scalar || Operand(0)->type != E::Scalar)
            return TraceHR(E_FAIL, 44284);
        dx = Operand(2)->rgf[0]; dy = Operand(1)->rgf[0]; dz = Operand(0)->rgf[0];
    }
    D2DMatrix m;
    D2DMatrixTranslation(&m, dx, dy, dz);
    Operand(cArgs - 1)->Set(E::Matrix4x4, m.m);
    m_values.SetCount(m_values.GetCount() - (cArgs - 1));
    return S_OK;
}

HRESULT CMilExpressionValueStack::Matrix4x4FromRotationAxis19041(UINT axis, UINT cArgs)
{
    if (m_values.GetCount() < cArgs || (cArgs != 1 && cArgs != 2))
        return TraceHR(E_FAIL, 44285);
    if (Operand(cArgs - 1)->type != E::Scalar)
        return TraceHR(E_FAIL, 44286);
    float angle = Operand(cArgs - 1)->rgf[0];
    float cx = 0.0f, cy = 0.0f, cz = 0.0f;
    if (cArgs == 2)
    {
        if (Operand(0)->type != E::Vector3)
            return TraceHR(E_FAIL, 44287);
        cx = Operand(0)->rgf[0]; cy = Operand(0)->rgf[1]; cz = Operand(0)->rgf[2];
    }
    D2DMatrix rot;
    D2DMatrixRotationAxis(&rot, axis == 0 ? 1.0f : 0.0f, axis == 1 ? 1.0f : 0.0f, axis == 2 ? 1.0f : 0.0f, angle);
    if (cArgs == 2 && (cx != 0.0f || cy != 0.0f || cz != 0.0f))
    {
        D2DMatrix t1, t2, tmp;
        D2DMatrixTranslation(&t1, -cx, -cy, -cz);
        D2DMatrixTranslation(&t2, cx, cy, cz);
        D2DMatrixMultiply(&tmp, &t1, &rot);
        D2DMatrixMultiply(&rot, &tmp, &t2);
    }
    Operand(cArgs - 1)->Set(E::Matrix4x4, rot.m);
    m_values.SetCount(m_values.GetCount() - (cArgs - 1));
    return S_OK;
}

HRESULT CMilExpressionValueStack::Matrix4x4FromQuaternion()
{
    if (m_values.GetCount() < 1 || Operand(0)->type != E::Vector4)
        return TraceHR(E_FAIL, 44288);
    const float *q = Operand(0)->rgf;
    D2DMatrix m;
    D2DMatrixRotationQuaternion(&m, q[0], q[1], q[2], q[3]);
    Operand(0)->Set(E::Matrix4x4, m.m);
    return S_OK;
}

// 19041's Matrix4x4FromPerspective (0x1801FDE54; D2DMatrixPerspectiveRH 0x18021CC70): the near plane's width and height,
// the near and the far plane.
HRESULT CMilExpressionValueStack::Matrix4x4FromPerspective()
{
    float rgf[4];
    CMilExpressionValue *pResult;
    HRESULT hr = PopScalars(4, rgf, &pResult);
    if (FAILED(hr))
        return TraceHR(hr, 45012);
    const float zn = rgf[2], zf = rgf[3];
    if (rgf[0] == 0.0f || rgf[1] == 0.0f || zn == zf)
        return TraceHR(E_FAIL, 45013);
    const float depth = zf / (zn - zf);
    const float m[16] = {2.0f * zn / rgf[0], 0, 0, 0, 0, 2.0f * zn / rgf[1], 0, 0, 0, 0, depth, -1.0f, 0, 0, depth * zn, 0};
    return pResult->Set(E::Matrix4x4, m);
}

// 19041's Matrix4x4FromPerspectiveFieldOfView (0x1801FE08C; D2DMatrixPerspectiveFieldOfView 0x18021CA84): the vertical
// angle in radians, the width by the height, the near and the far plane.
HRESULT CMilExpressionValueStack::Matrix4x4FromPerspectiveFieldOfView()
{
    float rgf[4];
    CMilExpressionValue *pResult;
    HRESULT hr = PopScalars(4, rgf, &pResult);
    if (FAILED(hr))
        return TraceHR(hr, 45014);
    const float zn = rgf[2], zf = rgf[3];
    if (!(rgf[0] > 0.0f) || rgf[0] >= 3.1415927f || rgf[1] == 0.0f || !(zn > 0.0f) || !(zf > zn))
        return TraceHR(E_FAIL, 45015);
    const float scale = 1.0f / tanf(rgf[0] * 0.5f), depth = zf / (zn - zf);
    const float m[16] = {scale / rgf[1], 0, 0, 0, 0, scale, 0, 0, 0, 0, depth, -1.0f, 0, 0, depth * zn, 0};
    return pResult->Set(E::Matrix4x4, m);
}

// 19041's Matrix4x4FromPerspectiveOffCenter (0x1801FE2C4; D2DMatrixPerspectiveOffCenter 0x18021CB68): the near plane's
// left, right, bottom and top, the near and the far plane.
HRESULT CMilExpressionValueStack::Matrix4x4FromPerspectiveOffCenter()
{
    float rgf[6];
    CMilExpressionValue *pResult;
    HRESULT hr = PopScalars(6, rgf, &pResult);
    if (FAILED(hr))
        return TraceHR(hr, 45016);
    const float width = rgf[1] - rgf[0], height = rgf[3] - rgf[2], zn = rgf[4], zf = rgf[5];
    if (width == 0.0f || height == 0.0f || !(zn > 0.0f) || !(zf > zn))
        return TraceHR(E_FAIL, 45017);
    const float depth = zf / (zn - zf);
    const float m[16] = {2.0f * zn / width, 0, 0, 0, 0, 2.0f * zn / height, 0, 0,
                         (rgf[0] + rgf[1]) / width, (rgf[2] + rgf[3]) / height, depth, -1.0f, 0, 0, depth * zn, 0};
    return pResult->Set(E::Matrix4x4, m);
}

// 19041's QuaternionFromYawPitchRoll (0x180200658; D3DXQuaternionRotationYawPitchRoll): the angles about y, x and z, the
// roll first; Matrix4x4FromYawPitchRoll (0x1801FF284): its matrix.
HRESULT CMilExpressionValueStack::FromYawPitchRoll(bool fMatrix)
{
    float rgf[3];
    CMilExpressionValue *pResult;
    HRESULT hr = PopScalars(3, rgf, &pResult);
    if (FAILED(hr))
        return TraceHR(hr, 45018);
    const float sy = sinf(rgf[0] * 0.5f), cy = cosf(rgf[0] * 0.5f);
    const float sp = sinf(rgf[1] * 0.5f), cp = cosf(rgf[1] * 0.5f);
    const float sr = sinf(rgf[2] * 0.5f), cr = cosf(rgf[2] * 0.5f);
    const float q[4] = {cy * sp * cr + sy * cp * sr, sy * cp * cr - cy * sp * sr, cy * cp * sr - sy * sp * cr,
                        cy * cp * cr + sy * sp * sr};
    pResult->SetQuaternion(q);
    return fMatrix ? Matrix4x4FromQuaternion() : S_OK;
}

// 19041's QuaternionFromAxisAngle (0x180200248; D3DXQuaternionRotationAxis 0x18021D89C): a vector3's axis, the scalar on
// top's angle in radians.
HRESULT CMilExpressionValueStack::QuaternionFromAxisAngle()
{
    if (m_values.GetCount() < 2 || Operand(1)->type != E::Vector3 || Operand(0)->type != E::Scalar)
        return TraceHR(E_FAIL, 45019);
    const float *v = Operand(1)->rgf;
    const float length = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    const float half = Operand(0)->rgf[0] * 0.5f;
    const float scale = length > 0.0f ? sinf(half) / length : 0.0f;
    const float q[4] = {v[0] * scale, v[1] * scale, v[2] * scale, cosf(half)};
    Operand(1)->SetQuaternion(q);
    Pop();
    return S_OK;
}

// 19041's QuaternionFromRotationMatrix (0x180200548; D3DXQuaternionRotationMatrix 0x180021BF8).
HRESULT CMilExpressionValueStack::QuaternionFromRotationMatrix()
{
    if (m_values.GetCount() < 1 || Operand(0)->type != E::Matrix4x4)
        return TraceHR(E_FAIL, 45020);
    const float *m = Operand(0)->rgf;
    const float trace = m[0] + m[5] + m[10];
    float q[4];
    if (trace > 0.0f)
    {
        q[3] = sqrtf(trace + 1.0f) * 0.5f;
        const float scale = 0.25f / q[3];
        q[0] = (m[6] - m[9]) * scale;
        q[1] = (m[8] - m[2]) * scale;
        q[2] = (m[1] - m[4]) * scale;
    }
    else
    {
        // From the largest of the three components.
        const float squares[3] = {m[0] - m[5] - m[10], m[5] - m[0] - m[10], m[10] - m[0] - m[5]};
        UINT i = squares[0] < squares[1] ? 1 : 0;
        if (squares[i] < squares[2])
            i = 2;
        const UINT j = (i + 1) % 3, k = (j + 1) % 3;
        q[i] = sqrtf(squares[i] + 1.0f) * 0.5f;
        const float scale = 0.25f / q[i];
        q[j] = (m[4 * i + j] + m[4 * j + i]) * scale;
        q[k] = (m[4 * i + k] + m[4 * k + i]) * scale;
        q[3] = (m[4 * j + k] - m[4 * k + j]) * scale;
    }
    Operand(0)->SetQuaternion(q);
    return S_OK;
}

HRESULT CMilExpressionValueStack::VectorDot(UINT c)
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44289);
    CMilExpressionValue *pA = Operand(1);
    const CMilExpressionValue *pB = Operand(0);
    if (pA->GetChannelCount() != c || pB->GetChannelCount() != c)
        return TraceHR(E_FAIL, 44290);
    float sum = 0.0f;
    for (UINT i = 0; i < c; ++i)
        sum += pA->rgf[i] * pB->rgf[i];
    pA->SetScalar(sum);
    Pop();
    return S_OK;
}

HRESULT CMilExpressionValueStack::Vector3Cross()
{
    if (m_values.GetCount() < 2 || Operand(1)->type != E::Vector3 || Operand(0)->type != E::Vector3)
        return TraceHR(E_FAIL, 44291);
    const float *a = Operand(1)->rgf, *b = Operand(0)->rgf;
    float r[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    Operand(1)->Set(E::Vector3, r);
    Pop();
    return S_OK;
}

// 19041's Vector2Transform (0x180201A00), Vector2TransformNormal (0x180201C0C), Vector3Transform (0x1802020B0),
// Vector3TransformNormal (0x18020225C) and Vector4Transform (0x180202734): a vector by the matrix or the quaternion on
// top; the Vector4 one takes the shorter vectors as points.
HRESULT CMilExpressionValueStack::VectorTransform(UINT c, bool fNormal)
{
    if (m_values.GetCount() < 2)
        return TraceHR(E_FAIL, 44292);
    if (Operand(0)->type == E::Vector4)
    {
        HRESULT hr = Matrix4x4FromQuaternion();
        if (FAILED(hr))
            return TraceHR(hr, 45021);
    }
    CMilExpressionValue *pV = Operand(1);
    const float *m = Operand(0)->rgf;
    const UINT cIn = pV->GetChannelCount();
    if (!IsScalarOrVector(pV->type) || (c == 4 ? cIn < 2 : cIn != c))
        return TraceHR(E_FAIL, 44293);
    float v[4] = {0.0f, 0.0f, 0.0f, fNormal ? 0.0f : 1.0f}, r[4];
    memcpy(v, pV->rgf, cIn * sizeof(float));
    if (c == 2 && Operand(0)->type == E::Matrix3x2)
    {
        for (UINT i = 0; i < 2; ++i)
            r[i] = v[0] * m[i] + v[1] * m[2 + i] + v[3] * m[4 + i];
    }
    else if (Operand(0)->type == E::Matrix4x4)
    {
        for (UINT i = 0; i < 4; ++i)
            r[i] = v[0] * m[i] + v[1] * m[4 + i] + v[2] * m[8 + i] + v[3] * m[12 + i];
    }
    else
    {
        return TraceHR(E_FAIL, 45022);
    }
    pV->Set(c == 2 ? E::Vector2 : c == 3 ? E::Vector3 : E::Vector4, r);
    Pop();
    return S_OK;
}

HRESULT CMilExpressionValueStack::PopCondition(bool *pfTrue)
{
    if (m_values.GetCount() < 1 || Operand(0)->type != E::Scalar)
        return TraceHR(E_FAIL, 44294);
    *pfTrue = Operand(0)->rgf[0] != 0.0f;
    Pop();
    return S_OK;
}
