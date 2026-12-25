#pragma once

// docs/CMilMeshGeometry2DDuce.md: a 2D mesh: copies of the command's positions, texture coordinates, colours and
// indices. The vertex count is the smallest of the three vertex arrays.

#include "CMilGeometry2DDuce.h"

class CMilMeshGeometry2DDuce : public CMilGeometry2DDuce
{
public:
    explicit CMilMeshGeometry2DDuce(CComposition *pComposition);
    ~CMilMeshGeometry2DDuce() override;

    // Vtable 0x7FF4E177BE0.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                                       // +0x30
    void UnRegisterNotifiers() override;                                                        // +0x38

protected:
    BOOL OnChanged(NotificationEventArgs::Flags flags) override;                                // +0x40

public:
    UINT GetVertexCount() override;                                                             // +0x48
    UINT GetIndexCount() override;                                                              // +0x50
    void GetGeometryBounds(CRectF<CoordinateSpace::LocalRenderingHPC> *prcBounds) override;     // +0x58
    void GetTextureBounds(CRectF<CoordinateSpace::BaseSampling> *prcBounds) override;           // +0x60

    HRESULT GetIndicesCore(UINT baseVertex, UINT *pIndices, UINT cIndices) override;            // +0x68
    HRESULT GetVerticesCore(MilVertexXYZDUV2 *pVertices, UINT cVertices) override;              // +0x70

public:
    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MESHGEOMETRY2D *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT ProcessSetConstantOpacity(CMilSlaveHandleTable *pTable, const MILCMD_MESHGEOMETRY2D_SETCONSTANTOPACITY *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);

    // m_dirtyFlags
    enum
    {
        DirtyGeometryBounds = 1,
        DirtyTextureBounds = 2,
        DirtyVertexCount = 4,
    };

    DWORD m_dirtyFlags;                         // +0x30
    UINT m_cVertices;                           // +0x34
    CMilRectF m_rcGeometryBounds;               // +0x38
    CMilRectF m_rcTextureBounds;                // +0x48
    UINT m_cbPositions;                         // +0x58
    float *m_pPositions;                        // +0x60 {x, y, z}
    UINT m_cbTextureCoordinates;                // +0x68
    MilPoint2D *m_pTextureCoordinates;          // +0x70
    UINT m_cbColors;                            // +0x78
    UINT *m_pColors;                            // +0x80
    UINT m_cbIndices;                           // +0x88
    UINT *m_pIndices;                           // +0x90
};
static_assert(offsetof(CMilMeshGeometry2DDuce, m_dirtyFlags) == 0x30, "CMilMeshGeometry2DDuce layout");
static_assert(offsetof(CMilMeshGeometry2DDuce, m_cbPositions) == 0x58, "CMilMeshGeometry2DDuce layout");
static_assert(offsetof(CMilMeshGeometry2DDuce, m_pIndices) == 0x90, "CMilMeshGeometry2DDuce layout");
static_assert(sizeof(CMilMeshGeometry2DDuce) == 0x98, "CMilMeshGeometry2DDuce layout");
