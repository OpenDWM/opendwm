#pragma once

// docs/CMilGeometry2DGroupDuce.md: a list of 2D geometries drawn as one mesh (their vertices and indices one after the
// other). It can be part of a reference cycle, so it is in its handle table's cyclic list (+0x30).

#include "CMilGeometry2DDuce.h"
#include "CMilCyclicResourceListEntry.h"

class CMilGeometry2DGroupDuce : public CMilGeometry2DDuce, public CMilCyclicResourceListEntry
{
public:
    CMilGeometry2DGroupDuce(CComposition *pComposition, CMilSlaveHandleTable *pTable)
        : CMilGeometry2DDuce(pComposition), CMilCyclicResourceListEntry(pTable)
    {
    }
    ~CMilGeometry2DGroupDuce() override;

    // Vtable {for CMilGeometry2DDuce} 0x7FF4E1774E0.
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
    // Vtable {for CMilCyclicResourceListEntry}.
    CMilSlaveResource *GetResource() override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRY2DGROUP *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);

    // m_dirtyFlags
    enum
    {
        DirtyTextureBounds = 1,
        DirtyGeometryBounds = 2,
        DirtyIndexCount = 4,
        DirtyVertexCount = 8,
    };

    UINT m_cChildren;                           // +0x48
    CMilGeometry2DDuce **m_rgpChildren;         // +0x50 heap array (NULL entries allowed)
    UINT m_cIndices;                            // +0x58
    UINT m_cVertices;                           // +0x5C
    CMilRectF m_rcGeometryBounds;               // +0x60
    CMilRectF m_rcTextureBounds;                // +0x70
    DWORD m_dirtyFlags;                         // +0x80
};
static_assert(offsetof(CMilGeometry2DGroupDuce, m_cChildren) == 0x48, "CMilGeometry2DGroupDuce layout");
static_assert(offsetof(CMilGeometry2DGroupDuce, m_rcGeometryBounds) == 0x60, "CMilGeometry2DGroupDuce layout");
static_assert(offsetof(CMilGeometry2DGroupDuce, m_dirtyFlags) == 0x80, "CMilGeometry2DGroupDuce layout");
static_assert(sizeof(CMilGeometry2DGroupDuce) == 0x88, "CMilGeometry2DGroupDuce layout");
