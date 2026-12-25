#pragma once

#include "CBufferDispenser.h"

// docs/CFillTessellator.md: the base of the fill tessellators (the geometry generators of the fill path). Each holds
// the matrix (+0x08) and what it tessellates (+0x10); CShapeBase::SetupFillTessellator places them in a
// CBufferDispenser (0x18 bytes each).

#include "IGeometrySink.h"
#include "WPF.h"

class CHwPipelineBuilder;
class CBaseMatrix;

// The interface the HW pipeline builder reads geometry from (CFillTessellator, CMesh2DGeometryGenerator,
// CHw3DGeometryRenderer).
class IGeometryGenerator
{
public:
    virtual void GetPerVertexDataType(ULONG &vertexType) const = 0;            // +0x00
    virtual HRESULT SendGeometry(IGeometrySink *pSink) = 0;                     // +0x08
    virtual HRESULT SendGeometryModifiers(CHwPipelineBuilder *pBuilder) = 0;    // +0x10
};

// Vtable 0x7FF4E17AB40: the interface, then the destructor.
class CFillTessellator : public IGeometryGenerator
{
public:
    CFillTessellator(const CBaseMatrix *pMatrix) : m_pMatrix(pMatrix) {}
    virtual ~CFillTessellator() {}                                              // +0x18

    void GetPerVertexDataType(ULONG &vertexType) const override;
    HRESULT SendGeometryModifiers(CHwPipelineBuilder *pBuilder) override;

    // Made in a CBufferDispenser (CShapeBase::SetupFillTessellator).
    static void operator delete(void *pv) { CBufferDispenser::FreeInternal(pv); }

    const CBaseMatrix *m_pMatrix;   // +0x08
};

// docs/CSpecialCaseFillTessellator.md: the base of the tessellators that send parallelograms directly.
class IFigureData;

class CSpecialCaseFillTessellator : public CFillTessellator
{
public:
    CSpecialCaseFillTessellator(const CBaseMatrix *pMatrix) : CFillTessellator(pMatrix) {}

protected:
    HRESULT TessellateFigure(const IFigureData &figure, IGeometrySink *pSink);
};

// docs/CRectFillTessellator.md: a shape whose only fillable figure is a parallelogram.
class CRectFillTessellator : public CSpecialCaseFillTessellator
{
public:
    CRectFillTessellator(const IFigureData &figure, const CBaseMatrix *pMatrix);

    HRESULT SendGeometry(IGeometrySink *pSink) override;

    const IFigureData *m_pFigure;   // +0x10
};
static_assert(sizeof(CRectFillTessellator) == 0x18, "CRectFillTessellator layout");

// docs/CRegionFillTessellator.md: a region shape (axis-aligned rectangles): every fillable figure is a parallelogram.
class CShapeBase;

class CRegionFillTessellator : public CSpecialCaseFillTessellator
{
public:
    CRegionFillTessellator(const CShapeBase &shape, const CBaseMatrix *pMatrix);

    HRESULT SendGeometry(IGeometrySink *pSink) override;

    const CShapeBase *m_pShape;     // +0x10
};
static_assert(sizeof(CRegionFillTessellator) == 0x18, "CRegionFillTessellator layout");

// docs/CGeneralFillTessellator.md: any other shape: the scan converter (CTessellator) makes the triangles.
class CGeneralFillTessellator : public CFillTessellator
{
public:
    // Built inline by CShapeBase::SetupFillTessellator.
    CGeneralFillTessellator(const CShapeBase &shape, const CBaseMatrix *pMatrix)
        : CFillTessellator(pMatrix), m_pShape(&shape)
    {
    }

    HRESULT SendGeometry(IGeometrySink *pSink) override;

    const CShapeBase *m_pShape;     // +0x10
};
static_assert(sizeof(CGeneralFillTessellator) == 0x18, "CGeneralFillTessellator layout");
