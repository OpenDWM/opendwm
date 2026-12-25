// docs/CMILBrushSolid.md

#include "CMILBrushSolid.h"
#include "Instrumentation.h"

// 0x7FF4E0B5E1C CMILBrushSolid::CMILBrushSolid
// The binary passes NULL to CMILObject (every caller does).
CMILBrushSolid::CMILBrushSolid(CMILFactory *pFactory) : CMILObject(pFactory)
{
}

// 0x7FF4E0B5C84 CMILBrushSolid::~CMILBrushSolid
// 0x7FF4E148CDC CMILBrushSolid::`scalar deleting destructor'
CMILBrushSolid::~CMILBrushSolid()
{
}

// 0x7FF4E1717DC CMILBrushSolid::HrFindInterface
HRESULT CMILBrushSolid::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
    {
        DoStackCapture(E_INVALIDARG, 273);
        return E_INVALIDARG;
    }
    if (riid == IID_IMILBrush || riid == IID_IMILBrushSolid)
    {
        *ppv = static_cast<IMILBrushSolid *>(this);
        return S_OK;
    }
    return CMILObject::HrFindInterface(riid, ppv);
}

// 0x7FF4E0D50A0 CMILBrushSolid::ObviouslyHasZeroAlpha
BOOL CMILBrushSolid::ObviouslyHasZeroAlpha() const
{
    return HasZeroAlpha();
}

// 0x7FF4E0D5880 CMILBrushSolid::HasZeroAlpha
// The alpha is within FLT_EPSILON of 0 (NaN is not).
BOOL CMILBrushSolid::HasZeroAlpha() const
{
    float a = m_color.a;
    return 1.1920929e-7f > a && a > -1.1920929e-7f;
}

// 0x7FF4E171780 CMILBrushSolid::GetClass
CMILBrush *CMILBrushSolid::GetClass()
{
    return static_cast<CMILBrush *>(this);
}

// 0x7FF4E171798 CMILBrushSolid::GetColor
HRESULT CMILBrushSolid::GetColor(D3DCOLORVALUE *pColor)
{
    if (!pColor)
    {
        DoStackCapture(E_INVALIDARG, 223);
        DoStackCapture(E_INVALIDARG, 231);
        return E_INVALIDARG;
    }
    *pColor = m_color;
    return S_OK;
}

// 0x7FF4E0BBE50 CMILBrushSolid::SetColor
void CMILBrushSolid::SetColor(const D3DCOLORVALUE *pColor)
{
    m_color = *pColor;
}
