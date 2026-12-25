// docs/CMILBrushGradient.md

#include "CMILBrushGradient.h"
#include "Instrumentation.h"

// 0x7FF4E172010 CMILBrushGradient::CMILBrushGradient
// The binary passes NULL to CMILObject (every caller does).
CMILBrushGradient::CMILBrushGradient(CMILFactory *pFactory)
    : CMILObject(pFactory),
      m_uniqueness(1),
      m_ptStart(),
      m_ptEnd(),
      m_ptDirection(),
      m_wrapMode(MilGradientWrapMode::Extend),
      m_interpolationMode(MilColorInterpolationMode::SRgbLinearInterpolation)
{
}

// 0x7FF4E172120 CMILBrushGradient::~CMILBrushGradient
// 0x7FF4E1720E0 CMILBrushGradient::`scalar deleting destructor'
CMILBrushGradient::~CMILBrushGradient()
{
}

// 0x7FF4E1722F8 CMILBrushGradient::GetUniquenessToken
HRESULT CMILBrushGradient::GetUniquenessToken(UINT *pToken) const
{
    *pToken = m_uniqueness;
    return S_OK;
}

// 0x7FF4E17222C CMILBrushGradient::SetColors
// At least two colours, spread evenly.
HRESULT CMILBrushGradient::SetColors(const D3DCOLORVALUE *pColors, UINT cColors)
{
    if (!pColors || cColors < 2)
    {
        DoStackCapture(E_INVALIDARG, 443);
        return E_INVALIDARG;
    }
    HRESULT hr = m_colorData.SetColors(pColors, cColors);
    if (FAILED(hr))
        DoStackCapture(hr, 448);
    UpdateUniqueness();
    return hr;
}

// 0x7FF4E1721A4 CMILBrushGradient::GetClass
CMILBrush *CMILBrushGradient::GetClass()
{
    return static_cast<CMILBrush *>(this);
}

// 0x7FF4E1721F4 CMILBrushGradient::SetEndPoints
// The uniqueness token does not change.
void CMILBrushGradient::SetEndPoints(const MilPoint2F *pStart, const MilPoint2F *pEnd, const MilPoint2F *pDirection)
{
    m_ptStart = *pStart;
    m_ptEnd = *pEnd;
    m_ptDirection = *pDirection;
}

// 0x7FF4E115864 CMILBrushLinearGradient::GetColorInterpolationMode (folded with this one)
MilColorInterpolationMode::Enum CMILBrushGradient::GetColorInterpolationMode() const
{
    return m_interpolationMode;
}

// 0x7FF4E1721BC CMILBrushGradient::SetColorInterpolationMode
// Not validated.
HRESULT CMILBrushGradient::SetColorInterpolationMode(MilColorInterpolationMode::Enum mode)
{
    m_interpolationMode = mode;
    UpdateUniqueness();
    return S_OK;
}

// 0x7FF4E1721D8 CMILBrushGradient::SetWrapMode
// The uniqueness token does not change. E_INVALIDARG without a capture.
HRESULT CMILBrushGradient::SetWrapMode(MilGradientWrapMode::Enum mode)
{
    if ((UINT)mode > MilGradientWrapMode::Tile)
        return E_INVALIDARG;
    m_wrapMode = mode;
    return S_OK;
}

// 0x7FF4E172298 CMILBrushGradient::AddColorWithPosition
HRESULT CMILBrushGradient::AddColorWithPosition(const D3DCOLORVALUE *pColor, float position)
{
    if (!pColor)
    {
        DoStackCapture(E_INVALIDARG, 475);
        return E_INVALIDARG;
    }
    HRESULT hr = m_colorData.AddColorWithPosition(pColor, position);
    if (FAILED(hr))
        DoStackCapture(hr, 478);
    UpdateUniqueness();
    return hr;
}

// 0x7FF4E172210 CMILBrushGradient::GetEndPoints
void CMILBrushGradient::GetEndPoints(MilPoint2F *pStart, MilPoint2F *pEnd, MilPoint2F *pDirection) const
{
    *pStart = m_ptStart;
    *pEnd = m_ptEnd;
    *pDirection = m_ptDirection;
}
