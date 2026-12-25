// docs/PathGeometryData.md: the shape view over a MilPathGeometry.

#include "PathGeometryData.h"
#include "Instrumentation.h"

static MilPathFigure *FirstFigure(MilPathGeometry *pGeometry)
{
    return (MilPathFigure *)((BYTE *)pGeometry + sizeof(MilPathGeometry));
}

// 0x7FF4E0E0F2C PathGeometryData::PathGeometryData
PathGeometryData::PathGeometryData()
{
    SetPathData(nullptr, 0, (MilFillMode::Enum)0, nullptr, nullptr);
}

// 0x7FF4E0D7310 PathGeometryData::SetPathData
// The matrix is not kept: the binary stores NULL.
void PathGeometryData::SetPathData(MilPathGeometry *pGeometry, UINT cbData, MilFillMode::Enum fillMode,
                                   const CMILMatrix *pMatrix, DynArray<CMilSlaveResource *, 1> *pResources)
{
    UNREFERENCED_PARAMETER(pMatrix);
    m_pMatrix = nullptr;
    m_uFigureIndex = 0;
    m_pCurrentFigure = FirstFigure(pGeometry);
    m_pGeometry = pGeometry;
    m_cbData = cbData;
    m_fillMode = fillMode;
    m_figure.m_pResources = pResources;
    m_pResources = pResources;
}

// 0x7FF4E0C80EC (folded with PathFigureData::IsClosed: bit 2 of [this+8]+4) as PathGeometryData::HasGaps
bool PathGeometryData::HasGaps() const
{
    return (m_pGeometry->Flags & MilPathGeometryFlags::HasGaps) != 0;
}

// 0x7FF4E0B7970 PathGeometryData::HasHollows
bool PathGeometryData::HasHollows() const
{
    return (m_pGeometry->Flags & MilPathGeometryFlags::HasHollows) != 0;
}

// 0x7FF4E0C8034 PathGeometryData::IsEmpty
// Empty when it has no figures (PathFigureData::IsEmpty is always false).
bool PathGeometryData::IsEmpty() const
{
    UINT cFigures = m_pGeometry->FigureCount;
    MilPathFigure *pFigure = FirstFigure(m_pGeometry);
    while (cFigures)
    {
        cFigures--;
        PathFigureData figure(pFigure, pFigure->Size, m_pMatrix);
        if (!figure.IsEmpty())
            return false;
        pFigure = (MilPathFigure *)((BYTE *)pFigure + pFigure->Size);
    }
    return true;
}

// 0x7FF4E0B7A3C PathGeometryData::GetFigureCount
UINT PathGeometryData::GetFigureCount() const
{
    return m_pGeometry->FigureCount;
}

// 0x7FF4E0B7A4C PathGeometryData::GetFigure
// Walks to the figure from the current one (figures are linked by their sizes).
const IFigureData &PathGeometryData::GetFigure(UINT index) const
{
    if (index != m_uFigureIndex)
    {
        if (index)
        {
            if (m_uFigureIndex < index)
            {
                do
                {
                    if (!NextFigure())
                        return *(const IFigureData *)nullptr;
                } while (m_uFigureIndex < index);
            }
            while (m_uFigureIndex > index)
            {
                if (!PrevFigure())
                    return *(const IFigureData *)nullptr;
            }
        }
        else
        {
            m_uFigureIndex = 0;
            m_pCurrentFigure = FirstFigure(m_pGeometry);
        }
    }
    m_figure.SetFigureData(m_pCurrentFigure, m_pCurrentFigure->Size, m_pMatrix);
    return m_figure;
}

// 0x7FF4E115CE0 PathGeometryData::GetFillMode
MilFillMode::Enum PathGeometryData::GetFillMode() const
{
    return m_fillMode != 0 ? MilFillMode::Winding : MilFillMode::Alternate;
}

// 0x7FF4E0B441C (the folded `return false`) as PathGeometryData::IsAxisAlignedRectangle
bool PathGeometryData::IsAxisAlignedRectangle() const
{
    return false;
}

// 0x7FF4E0B7A90 PathGeometryData::GetCachedBoundsCore
bool PathGeometryData::GetCachedBoundsCore(MilRectF &rc) const
{
    bool fValid = (m_pGeometry->Flags & MilPathGeometryFlags::BoundsValid) != 0;
    if (fValid)
    {
        rc.left = (float)m_pGeometry->Bounds[0];
        rc.top = (float)m_pGeometry->Bounds[1];
        rc.right = (float)m_pGeometry->Bounds[2];
        rc.bottom = (float)m_pGeometry->Bounds[3];
    }
    return fValid;
}

// 0x7FF4E1520C0 PathGeometryData::SetCachedBounds
// Writes the bounds into the geometry (the command buffer).
void PathGeometryData::SetCachedBounds(const MilRectF &rc) const
{
    m_pGeometry->Bounds[0] = rc.left;
    m_pGeometry->Bounds[1] = rc.top;
    m_pGeometry->Bounds[2] = rc.right;
    m_pGeometry->Bounds[3] = rc.bottom;
    m_pGeometry->Flags |= MilPathGeometryFlags::BoundsValid;
}

// 0x7FF4E0B7AD0 PathGeometryData::IsARegion
bool PathGeometryData::IsARegion() const
{
    return (m_pGeometry->Flags & MilPathGeometryFlags::IsRegionData) != 0;
}

// 0x7FF4E0D3AB0 PathGeometryData::NextFigure
bool PathGeometryData::NextFigure() const
{
    if (m_uFigureIndex >= m_pGeometry->FigureCount)
        return false;
    m_pCurrentFigure = (MilPathFigure *)((BYTE *)m_pCurrentFigure + m_pCurrentFigure->Size);
    m_uFigureIndex++;
    return true;
}

// 0x7FF4E152094 PathGeometryData::PrevFigure
bool PathGeometryData::PrevFigure() const
{
    if (!m_uFigureIndex)
        return false;
    m_pCurrentFigure = (MilPathFigure *)((BYTE *)m_pCurrentFigure - m_pCurrentFigure->BackSize);
    m_uFigureIndex--;
    return true;
}
