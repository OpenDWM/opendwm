#pragma once

// docs/CMilGeometry2DDuce.md: the abstract 2D mesh geometry (type 0x0B) the DrawMesh2D instruction draws: vertices and
// indices, cached in the drawing code's format (GetMeshData) until the geometry changes.

#include "CMilSlaveResource.h"
#include "TMilRect.h"

class CMilGeometry2DDuce : public CMilSlaveResource
{
public:
    ~CMilGeometry2DDuce() override;

    // Vtable 0x7FF4E176D20.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                                       // +0x30

protected:
    BOOL OnChanged(NotificationEventArgs::Flags flags) override;                                // +0x40

public:
    virtual UINT GetVertexCount() = 0;                                                          // +0x48
    virtual UINT GetIndexCount() = 0;                                                           // +0x50
    virtual void GetGeometryBounds(CRectF<CoordinateSpace::LocalRenderingHPC> *prcBounds) = 0;  // +0x58
    virtual void GetTextureBounds(CRectF<CoordinateSpace::BaseSampling> *prcBounds) = 0;        // +0x60

    virtual HRESULT GetIndicesCore(UINT baseVertex, UINT *pIndices, UINT cIndices) = 0;         // +0x68
    virtual HRESULT GetVerticesCore(MilVertexXYZDUV2 *pVertices, UINT cVertices) = 0;           // +0x70

public:
    HRESULT GetMeshData(const MilVertexXYZDUV2 **ppVertices, UINT *pcVertices, const UINT **ppIndices,
                        UINT *pcIndices);

protected:
    explicit CMilGeometry2DDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }

private:
    void FreeCaches();

public:
    MilVertexXYZDUV2 *m_pVertexCache;   // +0x20
    UINT *m_pIndexCache;                // +0x28
};
static_assert(offsetof(CMilGeometry2DDuce, m_pVertexCache) == 0x20, "CMilGeometry2DDuce layout");
static_assert(sizeof(CMilGeometry2DDuce) == 0x30, "CMilGeometry2DDuce layout");
