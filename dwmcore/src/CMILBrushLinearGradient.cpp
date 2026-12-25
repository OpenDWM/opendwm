// docs/CMILBrushLinearGradient.md

#include "CMILBrushLinearGradient.h"
#include "Instrumentation.h"

// 0x7FF4E171880 CMILBrushLinearGradient::CMILBrushLinearGradient
// The binary passes NULL to CMILObject (every caller does).
CMILBrushLinearGradient::CMILBrushLinearGradient(CMILFactory *pFactory) : CMILBrushGradient(pFactory)
{
}

// 0x7FF4E171918 CMILBrushLinearGradient::~CMILBrushLinearGradient
// 0x7FF4E1718D8 LocalMILObject<CMILBrushLinearGradient>::`scalar deleting destructor' (folded with this class's)
CMILBrushLinearGradient::~CMILBrushLinearGradient()
{
}

// 0x7FF4E1719A8 CMILBrushLinearGradient::HrFindInterface
// IMILBrush gives the IMILBrushGradient sub-object.
HRESULT CMILBrushLinearGradient::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
    {
        DoStackCapture(E_INVALIDARG, 925);
        return E_INVALIDARG;
    }
    if (riid == IID_IMILBrush)
    {
        *ppv = static_cast<IMILBrushGradient *>(static_cast<CMILBrushGradient *>(this));
        return S_OK;
    }
    if (riid == IID_IMILBrushLinearGradient)
    {
        *ppv = static_cast<IMILBrushLinearGradient *>(this);
        return S_OK;
    }
    return CMILObject::HrFindInterface(riid, ppv);
}

// 0x7FF4E14AC34 CMILBrushLinearGradient::GetClass
CMILBrush *CMILBrushLinearGradient::GetClass()
{
    return CMILBrushGradient::GetClass();
}

// 0x7FF4E14AC50 CMILBrushLinearGradient::SetEndPoints
void CMILBrushLinearGradient::SetEndPoints(const MilPoint2F *pStart, const MilPoint2F *pEnd,
                                           const MilPoint2F *pDirection)
{
    CMILBrushGradient::SetEndPoints(pStart, pEnd, pDirection);
}

// 0x7FF4E115864 CMILBrushLinearGradient::GetColorInterpolationMode
MilColorInterpolationMode::Enum CMILBrushLinearGradient::GetColorInterpolationMode() const
{
    return m_interpolationMode;
}

// 0x7FF4E14AC78 CMILBrushLinearGradient::SetColorInterpolationMode
HRESULT CMILBrushLinearGradient::SetColorInterpolationMode(MilColorInterpolationMode::Enum mode)
{
    return CMILBrushGradient::SetColorInterpolationMode(mode);
}

// 0x7FF4E14AC90 CMILBrushLinearGradient::SetWrapMode
HRESULT CMILBrushLinearGradient::SetWrapMode(MilGradientWrapMode::Enum mode)
{
    return CMILBrushGradient::SetWrapMode(mode);
}

// 0x7FF4E14ACB0 CMILBrushLinearGradient::SetColors
HRESULT CMILBrushLinearGradient::SetColors(D3DCOLORVALUE *pColors, UINT cColors)
{
    return CMILBrushGradient::SetColors(static_cast<const D3DCOLORVALUE *>(pColors), cColors);
}

// 0x7FF4E14ACD0 CMILBrushLinearGradient::AddColorWithPosition
HRESULT CMILBrushLinearGradient::AddColorWithPosition(const D3DCOLORVALUE *pColor, float position)
{
    return CMILBrushGradient::AddColorWithPosition(pColor, position);
}

// 0x7FF4E17195C CMILBrushLinearGradient::SetLinePoints
// The direction point is the start point plus the line's vector turned by 90 degrees.
void CMILBrushLinearGradient::SetLinePoints(const MilPoint2F *pStart, const MilPoint2F *pEnd)
{
    MilPoint2F direction;
    direction.X = pStart->X - (pEnd->Y - pStart->Y);
    direction.Y = (pEnd->X - pStart->X) + pStart->Y;
    CMILBrushGradient::SetEndPoints(pStart, pEnd, &direction);
}
