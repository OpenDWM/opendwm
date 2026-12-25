// docs/CFillTessellator.md, CSpecialCaseFillTessellator.md, CRectFillTessellator.md, CRegionFillTessellator.md,
// CGeneralFillTessellator.md: the fill tessellators (small classes, kept together).

#include "CFillTessellator.h"
#include "Instrumentation.h"
#include "CShapeBase.h"
#include "CTessellator.h"

// 0x7FF4E0BBE10 CFillTessellator::GetPerVertexDataType
void CFillTessellator::GetPerVertexDataType(ULONG &vertexType) const
{
    vertexType = 1;
}

// 0x7FF4E0B44A8 CFillTessellator::SendGeometryModifiers
HRESULT CFillTessellator::SendGeometryModifiers(CHwPipelineBuilder *pBuilder)
{
    UNREFERENCED_PARAMETER(pBuilder);
    return S_OK;
}

// 0x7FF4E0C1090 CSpecialCaseFillTessellator::TessellateFigure
// The figure's four corners (transformed) as one parallelogram.
HRESULT CSpecialCaseFillTessellator::TessellateFigure(const IFigureData &figure, IGeometrySink *pSink)
{
    MilPoint2F rgPoints[4];
    figure.GetParallelogramVertices(rgPoints, static_cast<const CMILMatrix *>(m_pMatrix));
    HRESULT hr = pSink->AddParallelogram(rgPoints);
    if (FAILED(hr))
        DoStackCapture(hr, 77);
    return hr;
}

// 0x7FF4E0D3BB0 CRectFillTessellator::CRectFillTessellator
CRectFillTessellator::CRectFillTessellator(const IFigureData &figure, const CBaseMatrix *pMatrix)
    : CSpecialCaseFillTessellator(pMatrix), m_pFigure(&figure)
{
}

// 0x7FF4E0D3BD0 CRectFillTessellator::SendGeometry
HRESULT CRectFillTessellator::SendGeometry(IGeometrySink *pSink)
{
    HRESULT hr = TessellateFigure(*m_pFigure, pSink);
    if (FAILED(hr))
        DoStackCapture(hr, 128);
    return hr;
}

// 0x7FF4E0C0C80 CRegionFillTessellator::CRegionFillTessellator
CRegionFillTessellator::CRegionFillTessellator(const CShapeBase &shape, const CBaseMatrix *pMatrix)
    : CSpecialCaseFillTessellator(pMatrix), m_pShape(&shape)
{
}

// 0x7FF4E0C0FF0 CRegionFillTessellator::SendGeometry
HRESULT CRegionFillTessellator::SendGeometry(IGeometrySink *pSink)
{
    HRESULT hr = S_OK;
    if (!m_pShape->GetFigureCount())
        return S_OK;
    UINT i = 0;
    do
    {
        const IFigureData &figure = m_pShape->GetFigure(i);
        if (figure.IsFillable())
        {
            hr = TessellateFigure(figure, pSink);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 182);
                return hr;
            }
        }
    } while (++i < m_pShape->GetFigureCount());
    return hr;
}

// 0x7FF4E0D13D0 CGeneralFillTessellator::SendGeometry
// Scans the shape into triangles; the tight bounds of its fillable figures set the workspace.
HRESULT CGeneralFillTessellator::SendGeometry(IGeometrySink *pSink)
{
    CTessellator tessellator(pSink, 0.25);
    CMilRectF rcBounds;
    bool fEmpty;
    UINT line;
    HRESULT hr = m_pShape->GetTightBounds(rcBounds, static_cast<const CMILMatrix *>(m_pMatrix), 0.0, false, true);
    if (FAILED(hr))
    {
        line = 217;
        goto Error;
    }
    hr = tessellator.SetWorkspaceTransform(rcBounds, fEmpty);
    if (FAILED(hr))
    {
        line = 218;
        goto Error;
    }
    if (!fEmpty)
    {
        hr = m_pShape->Populate(&tessellator, m_pMatrix);
        if (FAILED(hr))
        {
            line = 223;
            goto Error;
        }
        hr = tessellator.Scan();
        if (FAILED(hr))
        {
            line = 226;
            goto Error;
        }
    }
    return hr;

Error:
    DoStackCapture(hr, line);
    return hr;
}
