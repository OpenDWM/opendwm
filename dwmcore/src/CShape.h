#pragma once

// docs/CShape.md: the editable shape: a list of CFigureData (the first one embedded), a fill mode and cached bounds.

#include "CShapeBase.h"
#include "CFigureData.h"

class CShape : public CShapeBase
{
public:
    CShape();
    ~CShape() override;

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
    virtual HRESULT AddNewFigure(IFigureBuilder *&pFigure);             // +0x68
    virtual HRESULT AddRect(const MilRectF &rc, const CMILMatrix *pMatrix);     // +0x70

    HRESULT AddFigure(CFigureData *&pFigure);
    HRESULT AddRectangle(float x, float y, float width, float height);
    HRESULT AddShapeData(const CShapeBase &shape, const CBaseMatrix *pMatrix);
    void InvalidateCache();
    CFigureData &GetModifyFigure(UINT index);
    void Transform(const CBaseMatrix *pMatrix);
    void Reset(bool fShrink);

    // The shared empty shape (CMilPathGeometryDuce without data, CWindowNode without a clip).
    static const CShape s_emptyShape;

private:
    void Abort();

public:
    DynArray<CFigureData *, 0> m_figures;   // +0x08
    CFigureData *m_rgInlineFigures[2];      // +0x28
    MilFillMode::Enum m_fillMode;           // +0x38
    bool m_fNewFiguresFillable;             // +0x3C
    CFigureData m_firstFigure;              // +0x40
    mutable CMilRectF m_rcCachedBounds;     // +0x110
    mutable WORD m_wCacheFlags;             // +0x120 bit 0: m_rcCachedBounds is valid
};
static_assert(offsetof(CShape, m_fillMode) == 0x38, "CShape layout");
static_assert(offsetof(CShape, m_firstFigure) == 0x40, "CShape layout");
static_assert(offsetof(CShape, m_rcCachedBounds) == 0x110, "CShape layout");
static_assert(sizeof(CShape) == 0x128, "CShape layout");
