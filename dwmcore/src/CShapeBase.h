#pragma once

// docs/CShapeBase.md: the abstract shape (a list of figures) and the algorithms on it: bounds, population of a
// scanner, the fill tessellator choice, boolean combination and clipping.

#include "IFigureData.h"
#include "IPopulationSink.h"
#include "CMILMatrix.h"

class CShape;
class CBounds;
class CBufferDispenser;
class CFillTessellator;

// A success code: the shape has nothing to fill (SetupFillTessellator).
const HRESULT S_NOTHING_TO_FILL = 0x08980002;

// Vtable CShapeBase::`vftable' (0x7FF4E1798B0).
class CShapeBase
{
public:
    virtual ~CShapeBase() {}
    virtual bool HasGaps() const = 0;                                           // +0x08
    virtual bool HasHollows() const = 0;                                        // +0x10
    virtual bool IsEmpty() const = 0;                                           // +0x18
    virtual UINT GetFigureCount() const = 0;                                    // +0x20
    virtual const IFigureData &GetFigure(UINT index) const = 0;                 // +0x28
    virtual MilFillMode::Enum GetFillMode() const = 0;                          // +0x30
    virtual bool IsAxisAlignedRectangle() const = 0;                            // +0x38
protected:
    virtual bool GetCachedBoundsCore(MilRectF &rc) const = 0;                   // +0x40
    virtual void SetCachedBounds(const MilRectF &rc) const = 0;                 // +0x48
public:
    virtual bool IsARegion() const;                                             // +0x50
    // MSVC gives overloaded virtuals their slots in reverse declaration order: declared this way round, the
    // five-argument overload lands at +0x58 as in the binary.
    virtual HRESULT GetTightBounds(CMilRectF &rc) const;                        // +0x60
    virtual HRESULT GetTightBounds(CMilRectF &rc, const CMILMatrix *pMatrix, double rTolerance, bool fRelative,
                                   bool fFillableOnly) const;                   // +0x58

    HRESULT GetCachedBounds(CMilRectF &rc) const;
    HRESULT GetLooseBounds(CMilRectF &rc, const CBaseMatrix *pMatrix) const;
    HRESULT GetTightBoundsNoBadNumber(CMilRectF &rc, const CMILMatrix *pMatrix, double rTolerance, bool fRelative,
                                      bool fFillableOnly) const;
    HRESULT UpdateBounds(CBounds &bounds, bool fFillableOnly, const CMILMatrix *pMatrix) const;
    HRESULT Populate(IPopulationSink *pSink, const CBaseMatrix *pMatrix) const;
    HRESULT SetupFillTessellator(const CBaseMatrix *pMatrix, CBufferDispenser *pDispenser,
                                 CFillTessellator **ppTessellator) const;

    static HRESULT Combine(const CShapeBase *pShapeA, const CShapeBase *pShapeB, MilCombineMode::Enum mode,
                           CShape *pResult, const CMILMatrix *pMatrixA, const CMILMatrix *pMatrixB, double rTolerance,
                           bool fRelative);
    static HRESULT ClipWithRect(const CShapeBase *pShape, const CRectF<CoordinateSpace::DeviceHPC> *prcClip,
                                CShape *pResult,
                                const CMatrix<CoordinateSpace::LocalRenderingHPC, CoordinateSpace::DeviceHPC> *pMatrix,
                                double rTolerance, bool fRelative);

private:
    HRESULT GetFillBounds(CMilRectF &rc, bool fFillableOnly, const CMILMatrix *pMatrix) const;
    HRESULT GetAbsoluteTolerance(double rTolerance, bool fRelative, const CBaseMatrix *pMatrix,
                                 double &rAbsolute) const;
    static HRESULT IntersectAxisAlignedRectangles(const CShapeBase &shapeA, const CShapeBase &shapeB, CShape *pResult,
                                                  const CMILMatrix *pMatrixA, const CMILMatrix *pMatrixB,
                                                  int *pfDone);

public:
    DECLARE_PROCESS_HEAP_DELETE
};

class CShape;

// True in *pfClipped when the shape's device bounds are beyond what the rasterizer can hold: pResult then has it clipped
// to the safe rectangle (or that rectangle, for no shape).
HRESULT ClipToSafeDeviceBounds(const CShapeBase *pShape, const CBaseMatrix *pMatrix, const MilRectF *prcBounds,
                               CShape *pResult, bool *pfClipped);
