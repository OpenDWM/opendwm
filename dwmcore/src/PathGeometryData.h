#pragma once

// docs/PathGeometryData.md: a read-only shape view of a MilPathGeometry in a command buffer; GetFigure points the
// embedded PathFigureData at the requested figure.

#include "CShapeBase.h"
#include "PathFigureData.h"

class PathGeometryData : public CShapeBase
{
public:
    PathGeometryData();

    void SetPathData(MilPathGeometry *pGeometry, UINT cbData, MilFillMode::Enum fillMode, const CMILMatrix *pMatrix,
                     DynArray<CMilSlaveResource *, 1> *pResources);

    bool HasGaps() const override;                                      // +0x08
    bool HasHollows() const override;                                   // +0x10
    bool IsEmpty() const override;                                      // +0x18
    UINT GetFigureCount() const override;                               // +0x20
    const IFigureData &GetFigure(UINT index) const override;            // +0x28
    MilFillMode::Enum GetFillMode() const override;                     // +0x30
    bool IsAxisAlignedRectangle() const override;                       // +0x38
protected:
    bool GetCachedBoundsCore(MilRectF &rc) const override;              // +0x40
    void SetCachedBounds(const MilRectF &rc) const override;            // +0x48
public:
    bool IsARegion() const override;                                    // +0x50

    bool NextFigure() const;
    bool PrevFigure() const;

    MilPathGeometry *m_pGeometry;                   // +0x08
    UINT m_cbData;                                  // +0x10
    MilFillMode::Enum m_fillMode;                   // +0x14
    const CMILMatrix *m_pMatrix;                    // +0x18 always NULL (SetPathData ignores its matrix)
    DynArray<CMilSlaveResource *, 1> *m_pResources; // +0x20
    mutable UINT m_uFigureIndex;                    // +0x28
    mutable MilPathFigure *m_pCurrentFigure;        // +0x30
    mutable PathFigureData m_figure;                // +0x38
};
static_assert(offsetof(PathGeometryData, m_figure) == 0x38, "PathGeometryData layout");
static_assert(sizeof(PathGeometryData) == 0xF0, "PathGeometryData layout");
