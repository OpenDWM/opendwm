// docs/CMILBrushBitmap.md

#include "CMILBrushBitmap.h"
#include "Instrumentation.h"

// 0x7FF4E0E5490 CMILBrushBitmap::Create
// The bitmap argument is not stored (the brush starts without a bitmap; SetBitmap or the setter wrapper sets it).
HRESULT CMILBrushBitmap::Create(CMILFactory *pFactory, IMILBitmapSource *pBitmap, CMILBrushBitmap **ppBrush)
{
    UNREFERENCED_PARAMETER(pFactory);
    UNREFERENCED_PARAMETER(pBitmap);

    CMILBrushBitmap *pBrush = HeapNew<CMILBrushBitmap>((CMILFactory *)nullptr);
    if (!pBrush)
    {
        DoStackCapture(E_OUTOFMEMORY, 342);
        return E_OUTOFMEMORY;
    }
    pBrush->AddRef();
    pBrush->m_pBitmap = nullptr;
    *ppBrush = pBrush;
    return S_OK;
}

// 0x7FF4E0E4850 CMILBrushBitmap::CMILBrushBitmap
// The binary passes NULL to CMILObject (every caller does).
CMILBrushBitmap::CMILBrushBitmap(CMILFactory *pFactory)
    : CMILObject(pFactory),
      m_uniqueness(1),
      m_xSpace(XSpaceIsWorldSpace),
      m_pBitmap(nullptr),
      m_wrapMode(MilBitmapWrapMode::Extend),
      m_sourceModifications(0),
      m_opacity(1.0f)
{
    m_bitmapToXSpace.SetToIdentity();
    memset(&m_borderColor, 0, sizeof(m_borderColor));
}

// 0x7FF4E0E48FC CMILBrushBitmap::~CMILBrushBitmap
// 0x7FF4E10BAD0 LocalMILObject<CMILBrushBitmap>::`vector deleting destructor' (folded with this class's)
CMILBrushBitmap::~CMILBrushBitmap()
{
    if (m_pBitmap)
        m_pBitmap->Release();
}

// 0x7FF4E14B340 CMILBitmapSourceFromWic::GetCBitmapNoRef (folded with this one)
// The brush has no client interface.
HRESULT CMILBrushBitmap::HrFindInterface(REFIID riid, void **ppv)
{
    UNREFERENCED_PARAMETER(riid);
    UNREFERENCED_PARAMETER(ppv);
    return E_NOINTERFACE;
}

// 0x7FF4E0BAD9C CMILBrushBitmap::GetType
BrushTypes CMILBrushBitmap::GetType() const
{
    return BrushBitmap;
}

// 0x7FF4E0CBE10 CMILBrushBitmap::ObviouslyHasZeroAlpha
BOOL CMILBrushBitmap::ObviouslyHasZeroAlpha() const
{
    return m_opacity == 0.0f;
}

// 0x7FF4E0EE5C8 CMILBrushBitmap::SetBitmap
HRESULT CMILBrushBitmap::SetBitmap(IMILBitmapSource *pBitmap)
{
    if (m_pBitmap)
        m_pBitmap->Release();
    m_pBitmap = pBitmap;
    if (pBitmap)
        pBitmap->AddRef();
    UpdateUniqueness();
    return S_OK;
}

// 0x7FF4E0EE620 CMILBrushBitmap::SetBitmapToXSpaceTransform
void CMILBrushBitmap::SetBitmapToXSpaceTransform(const CBaseMatrix *pMatrix, XSpaceDefinition xSpace)
{
    m_xSpace = xSpace;
    m_bitmapToXSpace = *pMatrix;
    UpdateUniqueness();
}

// 0x7FF4E0EE674 CMILBrushBitmap::SetWrapMode
// Only Extend is supported. The border colour is not read in the binary (every caller passes NULL; the border is
// transparent black); it is honoured here when given.
HRESULT CMILBrushBitmap::SetWrapMode(MilBitmapWrapMode::Enum mode, D3DCOLORVALUE *pBorderColor)
{
    HRESULT hr = S_OK;
    if (mode != MilBitmapWrapMode::Extend)
    {
        hr = E_INVALIDARG;
        DoStackCapture(hr, 611);
    }
    else
    {
        m_wrapMode = MilBitmapWrapMode::Extend;
    }
    D3DCOLORVALUE border = { 0.0f, 0.0f, 0.0f, 0.0f };
    if (pBorderColor)
        border = *pBorderColor;
    m_borderColor = border;
    UpdateUniqueness();
    if (FAILED(hr))
        DoStackCapture(hr, 626);
    return hr;
}

// 0x7FF4E0EF2C0 CMILBrushBitmap::SetSourceModifications
// The colour-key flag is dropped when either end is missing or the key is empty over [0, 1] (the key keeps the
// given values).
HRESULT CMILBrushBitmap::SetSourceModifications(TMILFlagsEnum<MilSourceModification::FlagsEnum> flags,
                                                const D3DCOLORVALUE *pKeyMin, const D3DCOLORVALUE *pKeyMax)
{
    m_sourceModifications = flags;
    bool fKey = false;
    if (pKeyMin && pKeyMax)
    {
        m_colorKey.m_min = *pKeyMin;
        m_colorKey.m_max = *pKeyMax;
        fKey = m_colorKey.IsNonEmptyOverNormalizedRange();
    }
    if (!fKey)
        m_sourceModifications.m_flags &= ~(UINT)MilSourceModification::ColorKey;
    UpdateUniqueness();
    return S_OK;
}

// 0x7FF4E0BFBAC CMILBrushBitmap::GetBitmapToSampleSpaceTransform
void CMILBrushBitmap::GetBitmapToSampleSpaceTransform(
    const CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> &worldToDevice,
    CMatrix<CoordinateSpace::RealizationSampling, CoordinateSpace::DeviceHPC> &bitmapToSample)
{
    if (m_xSpace != XSpaceIsSampleSpace)
        bitmapToSample.SetToMultiplyResult(m_bitmapToXSpace, worldToDevice);
    else
        memcpy(&bitmapToSample, &m_bitmapToXSpace, sizeof(CBaseMatrix));
}

// 0x7FF4E0D40E0 CMILBrushBitmap::GetBitmapToWorldSpaceTransform
void CMILBrushBitmap::GetBitmapToWorldSpaceTransform(
    CMatrix<CoordinateSpace::RealizationSampling, CoordinateSpace::BaseSampling> &bitmapToWorld)
{
    memcpy(&bitmapToWorld, &m_bitmapToXSpace, sizeof(CBaseMatrix));
}

// 0x7FF4E0BBE60 CMILBrushBitmapLocalSetterWrapper::Initialize
void CMILBrushBitmapLocalSetterWrapper::Initialize(CMILBrushBitmap *pBrush, IMILBitmapSource *pBitmap,
                                                   TMILFlagsEnum<MilSourceModification::FlagsEnum> flags,
                                                   const CColorKey *pColorKey, MilBitmapWrapMode::Enum wrapMode,
                                                   const CBaseMatrix *pMatrix, XSpaceDefinition xSpace)
{
    m_pBrush = pBrush;
    pBrush->UpdateUniqueness();
    m_pBrush->m_pBitmap = pBitmap;
    m_pBrush->m_wrapMode = wrapMode;
    m_pBrush->m_bitmapToXSpace = *pMatrix;
    m_pBrush->m_xSpace = xSpace;
    CColorKey defaultKey;
    m_pBrush->m_colorKey = pColorKey ? *pColorKey : defaultKey;
    m_pBrush->m_sourceModifications = flags;
}

// 0x7FF4E0BE620 CMILBrushBitmapLocalSetterWrapper::~CMILBrushBitmapLocalSetterWrapper
CMILBrushBitmapLocalSetterWrapper::~CMILBrushBitmapLocalSetterWrapper()
{
    m_pBrush->UpdateUniqueness();
    m_pBrush->m_pBitmap = nullptr;
}
