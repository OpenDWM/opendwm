#pragma once

// docs/CCompoundShapeNoRef.md: a shape that presents the figures of several shapes (not referenced) as one, with its
// properties computed once by SetShapeDatasNoRef.

#include "CShapeBase.h"
#include "DynArray.h"

class CCompoundShapeNoRef : public CShapeBase
{
public:
    // Built inline by its users (CDrawingContext).
    CCompoundShapeNoRef() : m_shapes(m_rgInlineShapes, 5), m_fBoundsValid(false), m_fillMode(MilFillMode::Winding)
    {
        m_rcBounds.left = m_rcBounds.top = m_rcBounds.right = m_rcBounds.bottom = 0;     // sc_rcEmpty
    }

    HRESULT SetShapeDatasNoRef(CShapeBase **rgpShapes, UINT cShapes);

    bool HasGaps() const override;                                      // +0x08
    bool HasHollows() const override;                                   // +0x10
    bool IsEmpty() const override;                                      // +0x18
    UINT GetFigureCount() const override;                               // +0x20
    const IFigureData &GetFigure(UINT index) const override;            // +0x28
    MilFillMode::Enum GetFillMode() const override;                     // +0x30
    bool IsAxisAlignedRectangle() const override;                       // +0x38
    bool GetCachedBoundsCore(MilRectF &rc) const override;              // +0x40
protected:
    void SetCachedBounds(const MilRectF &rc) const override;            // +0x48
public:
    bool IsARegion() const override;                                    // +0x50

private:
    HRESULT WalkShapesAndPrecomputeProperties();
    UINT GetFigureCountInternal() const;
    bool HasGapsInternal() const;
    bool HasHollowsInternal() const;
    bool IsEmptyInternal() const;
    bool IsAxisAlignedRectangleInternal() const;
    bool IsARegionInternal() const;
    HRESULT GetFillBoundsInternal(MilRectF *prc) const;

public:
    DynArray<CShapeBase *, 0> m_shapes;     // +0x08
    CShapeBase *m_rgInlineShapes[5];        // +0x28
    CMilRectF m_rcBounds;                   // +0x50
    UINT m_cFigures;                        // +0x60
    bool m_fHasGaps;                        // +0x64
    bool m_fHasHollows;                     // +0x65
    bool m_fIsEmpty;                        // +0x66
    bool m_fIsAxisAlignedRectangle;         // +0x67
    bool m_fIsARegion;                      // +0x68
    bool m_fBoundsValid;                    // +0x69
    MilFillMode::Enum m_fillMode;           // +0x6C
};
static_assert(offsetof(CCompoundShapeNoRef, m_rcBounds) == 0x50, "CCompoundShapeNoRef layout");
static_assert(offsetof(CCompoundShapeNoRef, m_fillMode) == 0x6C, "CCompoundShapeNoRef layout");
static_assert(sizeof(CCompoundShapeNoRef) == 0x70, "CCompoundShapeNoRef layout");
