// docs/CBaseMatrixStack.md

#include "CBaseMatrixStack.h"
#include "Matrix3D.h"
#include "MilMath.h"

typedef CWatermarkStack<CBaseMatrix, 8, 2, 8> CMatrixWatermarkStack;

// 0x7FF4E0B66F4 CBaseMatrixStack::Pop
void CBaseMatrixStack::Pop()
{
    CMatrixWatermarkStack::Pop();
}

// 0x7FF4E0B6FC0 CBaseMatrixStack::Push
// With fMultiply, pushes *pMatrix * top (the new transform applies first).
HRESULT CBaseMatrixStack::Push(const CMILMatrix *pMatrix, bool fMultiply)
{
    HRESULT hr;
    if (IsEmpty() || !fMultiply)
    {
        hr = CMatrixWatermarkStack::Push(*pMatrix);
        if (FAILED(hr))
            DoStackCapture(hr, 54);
        return hr;
    }

    CBaseMatrix top;
    hr = CMatrixWatermarkStack::Top(&top);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 61);
        return hr;
    }

    CBaseMatrix product;
    D2DMatrixMultiply(&product, pMatrix, &top);
    hr = CMatrixWatermarkStack::Push(product);
    if (FAILED(hr))
        DoStackCapture(hr, 68);
    return hr;
}

// 0x7FF4E0B8770 CBaseMatrixStack::PushOffset
// Pushes the top translated by (dx, dy) in its own space (the offset goes through the top's 2-D part).
HRESULT CBaseMatrixStack::PushOffset(float dx, float dy)
{
    HRESULT hr;
    CBaseMatrix m;
    if (IsEmpty())
    {
        D2DMatrixIdentity(&m);
        m.m[12] = dx;
        m.m[13] = dy;
        hr = CMatrixWatermarkStack::Push(m);
        if (FAILED(hr))
            DoStackCapture(hr, 101);
        return hr;
    }

    hr = CMatrixWatermarkStack::Top(&m);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 109);
        return hr;
    }

    // OpenDWM (docs/dcomp-plan.md D4): under a projective top the offset moves w too, as a product with it does. A
    // Windows 7 top never is one.
    if (Matrix3D::IsProjective(m))
    {
        CBaseMatrix translation;
        Matrix3D::SetToTranslation(&translation, dx, dy, 0.0f);
        m.PreMultiply(translation);
    }
    else
    {
        m.m[12] = m.m[12] + ((m.m[0] * dx) + (m.m[4] * dy));
        m.m[13] = m.m[13] + ((m.m[1] * dx) + (m.m[5] * dy));
    }
    hr = CMatrixWatermarkStack::Push(m);
    if (FAILED(hr))
        DoStackCapture(hr, 122);
    return hr;
}

// 0x7FF4E154328 CBaseMatrixStack::PushPostOffset
// Pushes the top followed by a translation (dx, dy) in the output space.
HRESULT CBaseMatrixStack::PushPostOffset(float dx, float dy)
{
    HRESULT hr;
    CBaseMatrix m;
    if (IsEmpty())
    {
        m.SetToIdentity();
        m.SetTranslation(dx, dy);
        hr = CMatrixWatermarkStack::Push(m);
        if (FAILED(hr))
            DoStackCapture(hr, 162);
        return hr;
    }

    hr = CMatrixWatermarkStack::Top(&m);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 169);
        return hr;
    }

    // OpenDWM (docs/dcomp-plan.md D4): a top whose w is not 1 everywhere (a 3D transform's) gets the translation
    // through w, as a product with it would; a Windows 7 top never has one.
    if (m.m[3] != 0.0f || m.m[7] != 0.0f || m.m[11] != 0.0f || m.m[15] != 1.0f)
    {
        CBaseMatrix translation;
        Matrix3D::SetToTranslation(&translation, dx, dy, 0.0f);
        m.Multiply(translation);
    }
    else
    {
        m.Translate(dx, dy);
    }
    hr = CMatrixWatermarkStack::Push(m);
    if (FAILED(hr))
        DoStackCapture(hr, 173);
    return hr;
}

// OpenDWM: CBaseMatrixStack.h.
HRESULT CBaseMatrixStack::PushProjective(const CMILMatrix *pMatrix)
{
    CBaseMatrix top;
    Top(&top);
    CBaseMatrix product;
    D2DMatrixMultiply(&product, pMatrix, &top);
    Matrix3D::NormalizeW(&product);
    HRESULT hr = CMatrixWatermarkStack::Push(product);
    if (FAILED(hr))
        TraceHR(hr, 41001);
    return hr;
}

// 0x7FF4E0B9330 CBaseMatrixStack::Top
void CBaseMatrixStack::Top(CBaseMatrix *pMatrix)
{
    if (IsEmpty())
        memcpy(pMatrix, &IdentityMatrix, sizeof(*pMatrix));
    else
        CMatrixWatermarkStack::Top(pMatrix);
}

// 0x7FF4E0E88DC CBaseMatrixStack::GetTopByReference
const CBaseMatrix *CBaseMatrixStack::GetTopByReference() const
{
    return CMatrixWatermarkStack::GetTopByReference();
}
