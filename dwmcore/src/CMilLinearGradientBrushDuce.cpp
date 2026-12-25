// docs/CMilLinearGradientBrushDuce.md

#include "CMilLinearGradientBrushDuce.h"
#include "CTileBrushUtils.h"
#include "MilMath.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E152144 CMilLinearGradientBrushDuce::~CMilLinearGradientBrushDuce
CMilLinearGradientBrushDuce::~CMilLinearGradientBrushDuce()
{
    UnRegisterNotifiers();
}

// 0x7FF4E14AA4C CMilLinearGradientBrushDuce::IsOfType
bool CMilLinearGradientBrushDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_LINEARGRADIENTBRUSH || type == TYPE_GRADIENTBRUSH || type == TYPE_BRUSH;
}

// 0x7FF4E14F100 CMilLinearGradientBrushDuce::UnRegisterNotifiers
void CMilLinearGradientBrushDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pTransform);
    UnRegisterNotifier(m_pRelativeTransform);
    if (m_pGradientStops)
    {
        WPF::g_pProcessHeap->Free(m_pGradientStops);
        m_pGradientStops = nullptr;
    }
    m_cbGradientStops = 0;
    UnRegisterNotifier(m_pOpacityAnimations);
    UnRegisterNotifier(m_pStartPointAnimations);
    UnRegisterNotifier(m_pEndPointAnimations);
}

// 0x7FF4E14ABAC CMilLinearGradientBrushDuce::IsConstantOpaque
bool CMilLinearGradientBrushDuce::IsConstantOpaque()
{
    return IsConstantOpaqueInternal(this);
}

// 0x7FF4E14ABB8 CMilLinearGradientBrushDuce::NeedsBounds
bool CMilLinearGradientBrushDuce::NeedsBounds(const BrushContext *pContext) const
{
    UNREFERENCED_PARAMETER(pContext);
    return m_mappingMode == MilBrushMappingMode::RelativeToBoundingBox || m_pRelativeTransform;
}

// 0x7FF4E14ED6C CMilLinearGradientBrushDuce::ProcessUpdate
HRESULT CMilLinearGradientBrushDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_LINEARGRADIENTBRUSH *pCmd,
                                                   const void *pvData, UINT cbData)
{
    HRESULT hr = S_OK;
    MILCMD_LINEARGRADIENTBRUSH cmd = *pCmd;

    UnRegisterNotifiers();

    m_opacity = cmd.opacity;
    if (cmd.hOpacityAnimations)
    {
        m_pOpacityAnimations =
            static_cast<CMilSlaveDouble *>(pTable->GetResource(cmd.hOpacityAnimations, TYPE_DOUBLERESOURCE));
        if (!m_pOpacityAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2369);
    }
    else
    {
        m_pOpacityAnimations = nullptr;
    }

    if (cmd.hTransform)
    {
        m_pTransform = static_cast<CMilTransformDuce *>(pTable->GetResource(cmd.hTransform, TYPE_TRANSFORM));
        if (!m_pTransform)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2389);
    }
    else
    {
        m_pTransform = nullptr;
    }

    if (cmd.hRelativeTransform)
    {
        m_pRelativeTransform =
            static_cast<CMilTransformDuce *>(pTable->GetResource(cmd.hRelativeTransform, TYPE_TRANSFORM));
        if (!m_pRelativeTransform)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2409);
    }
    else
    {
        m_pRelativeTransform = nullptr;
    }

    m_colorInterpolationMode = static_cast<MilColorInterpolationMode::Enum>(cmd.colorInterpolationMode);
    m_startPoint = cmd.startPoint;
    m_mappingMode = static_cast<MilBrushMappingMode::Enum>(cmd.mappingMode);
    m_spreadMethod = static_cast<MilGradientWrapMode::Enum>(cmd.spreadMethod);
    if (cmd.hStartPointAnimations)
    {
        m_pStartPointAnimations =
            static_cast<CMilSlavePoint *>(pTable->GetResource(cmd.hStartPointAnimations, TYPE_POINTRESOURCE));
        if (!m_pStartPointAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2432);
    }
    else
    {
        m_pStartPointAnimations = nullptr;
    }

    m_endPoint = cmd.endPoint;
    if (cmd.hEndPointAnimations)
    {
        m_pEndPointAnimations =
            static_cast<CMilSlavePoint *>(pTable->GetResource(cmd.hEndPointAnimations, TYPE_POINTRESOURCE));
        if (!m_pEndPointAnimations)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2452);
    }
    else
    {
        m_pEndPointAnimations = nullptr;
    }

    m_cbGradientStops = cmd.cbGradientStops;
    if (m_cbGradientStops)
    {
        if (m_cbGradientStops > cbData || m_cbGradientStops % sizeof(MilGradientStop) != 0)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 2476);
        IFC(WPF::HrAlloc(0, m_cbGradientStops, &m_pGradientStops), 2484);
        memcpy(m_pGradientStops, pvData, m_cbGradientStops);
    }

    IFC(RegisterNotifiers(pTable), 2495);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E14EFCC CMilLinearGradientBrushDuce::RegisterNotifiers
// The resource list of the stops gets its NULL entry between the transforms and the animations.
HRESULT CMilLinearGradientBrushDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNotifier(m_pTransform), 2519);
    IFC(RegisterNotifier(m_pRelativeTransform), 2520);
    m_resources.SetCount(0);
    IFC(m_resources.Add(nullptr), 2522);
    IFC(RegisterNotifier(m_pOpacityAnimations), 2526);
    IFC(RegisterNotifier(m_pStartPointAnimations), 2527);
    IFC(RegisterNotifier(m_pEndPointAnimations), 2528);
Cleanup:
    return hr;
}

// 0x7FF4E14AA6C CMilLinearGradientBrushDuce::HasRealizationContextChanged
BOOL CMilLinearGradientBrushDuce::HasRealizationContextChanged(const BrushContext *pContext) const
{
    if ((int)m_mappingMode != 1
        || (pContext->rcBoundsD.X == m_rcLastRealizationBounds.X && pContext->rcBoundsD.Y == m_rcLastRealizationBounds.Y
            && pContext->rcBoundsD.Width == m_rcLastRealizationBounds.Width
            && pContext->rcBoundsD.Height == m_rcLastRealizationBounds.Height))
    {
        return FALSE;
    }
    return TRUE;
}

// 0x7FF4E152194 CMilLinearGradientBrushDuce::GetBrushRealizationInternal
// Two stops or more give the gradient, one a solid colour, none no brush.
HRESULT CMilLinearGradientBrushDuce::GetBrushRealizationInternal(const BrushContext *pContext, DXGI_FORMAT format,
                                                                 bool fFlag, ColorSpace colorSpace, CMILBrush **ppBrush)
{
    UNREFERENCED_PARAMETER(format);
    UNREFERENCED_PARAMETER(fFlag);
    UNREFERENCED_PARAMETER(colorSpace);
    HRESULT hr;
    CMILBrush *pPrevious = *ppBrush;
    CGradientColorData colorData;
    CMILBrush *pGradient = static_cast<CMILBrush *>(&m_realization);
    CMILBrush *pSolid = static_cast<CMILBrush *>(&m_solidRealization);

    hr = GetGradientColorData(this, &colorData);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 72);
    }
    else
    {
        UINT cStops = colorData.GetCount();
        if (cStops >= 2)
        {
            hr = GetLinearGradientRealization(&pContext->rcBoundsD, &colorData, &m_realization);
            if (FAILED(hr))
                DoStackCapture(hr, 79);
            else
                *ppBrush = pGradient;
        }
        else if (cStops == 1)
        {
            hr = GetSolidColorRealization(&colorData, &m_solidRealization);
            if (FAILED(hr))
                DoStackCapture(hr, 87);
            else
                *ppBrush = pSolid;
        }
        else
        {
            *ppBrush = nullptr;
        }

        if (SUCCEEDED(hr) && pPrevious == pGradient && (!*ppBrush || *ppBrush == pSolid))
        {
            // The gradient's texture is no longer needed.
            hr = static_cast<CMILResourceCache *>(&m_realization)->ReleaseResources();
            if (FAILED(hr))
            {
                DoStackCapture(hr, 115);
            }
            else
            {
                m_rcLastRealizationBounds = pContext->rcBoundsD;
                return hr;
            }
        }
    }

    if (FAILED(hr))
    {
        MilPointAndSizeD rcEmpty = {0.0, 0.0, -1.0, -1.0};
        m_rcLastRealizationBounds = rcEmpty;
    }
    else
    {
        m_rcLastRealizationBounds = pContext->rcBoundsD;
    }
    return hr;
}

// 0x7FF4E152344 CMilLinearGradientBrushDuce::GetLinearGradientRealization
HRESULT CMilLinearGradientBrushDuce::GetLinearGradientRealization(const MilPointAndSizeD *pBounds,
                                                                  CGradientColorData *pColorData,
                                                                  CMILBrushLinearGradient *pRealization)
{
    MilPoint2F ptStart, ptEnd, ptDirection;
    HRESULT hr = RealizeGradientPoints(pBounds, &ptStart, &ptEnd, &ptDirection);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 166);
        return hr;
    }

    hr = pRealization->m_colorData.CopyFrom(pColorData);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 173);
        return hr;
    }

    pRealization->SetEndPoints(&ptStart, &ptEnd, &ptDirection);
    hr = pRealization->SetWrapMode(m_spreadMethod);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 185);
        return hr;
    }
    hr = pRealization->SetColorInterpolationMode(m_colorInterpolationMode);
    if (FAILED(hr))
        DoStackCapture(hr, 188);
    return hr;
}

// 0x7FF4E152410 CMilLinearGradientBrushDuce::RealizeGradientPoints
HRESULT CMilLinearGradientBrushDuce::RealizeGradientPoints(const MilPointAndSizeD *pBounds, MilPoint2F *pStart,
                                                           MilPoint2F *pEnd, MilPoint2F *pDirection)
{
    MilPoint2D ptStart = m_pStartPointAnimations ? m_pStartPointAnimations->m_value : m_startPoint;
    MilPoint2D ptEnd = m_pEndPointAnimations ? m_pEndPointAnimations->m_value : m_endPoint;
    pStart->X = (float)ptStart.X;
    pStart->Y = (float)ptStart.Y;
    pEnd->X = (float)ptEnd.X;
    pEnd->Y = (float)ptEnd.Y;

    if ((int)m_mappingMode == 1)
    {
        AdjustRelativePoint(pBounds, pStart);
        AdjustRelativePoint(pBounds, pEnd);
    }

    pDirection->X = pStart->X - (pEnd->Y - pStart->Y);
    pDirection->Y = (pEnd->X - pStart->X) + pStart->Y;

    const CMILMatrix *pRelative = nullptr, *pTransform = nullptr;
    HRESULT hr = GetMatrixCurrentValue(m_pRelativeTransform, &pRelative);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 285);
        return hr;
    }
    hr = GetMatrixCurrentValue(m_pTransform, &pTransform);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 286);
        return hr;
    }

    CMILMatrix matrix;
    CBrushTypeUtils::GetBrushTransform(pRelative, pTransform, pBounds, &matrix);
    matrix.Transform(pStart, pStart, 1);
    matrix.Transform(pEnd, pEnd, 1);
    matrix.Transform(pDirection, pDirection, 1);
    return hr;
}
