#pragma once

#include "CCanvas.h"

class CMeshImage;

// CMesh2DVisual dirty bits (on top of CVisual's).
enum : DWORD
{
    CMESH2DVISUAL_DIRTY_MESHLAYOUT = 0x1000,   // lay out the mesh images (UpdateMeshLayout)
    CMESH2DVISUAL_DIRTY_MESH       = 0x2000,   // rebuild the mesh instruction (UpdateMesh)
};

// docs/CMesh2DVisual.md: a canvas that draws its CMeshImage list as one mesh (a mesh-list resource and a
// CDrawMesh2DInstruction), rebuilt after its children are validated.
class CMesh2DVisual : public CCanvas
{
public:
    static HRESULT Create(MIL_CHANNEL__ *const pChannel, CMesh2DVisual **ppVisual);   // PORT10

    HRESULT ValidateVisualPostSubgraph() override;
    HRESULT UpdateLayout() override;
    HRESULT CloneVisualTree(CVisual **ppClone) override;
    virtual HRESULT UpdateMesh();                                       // 19

    HRESULT InsertMeshImageAtIndex(CMeshImage *pImage, UINT index);
    HRESULT InsertAfterMeshImage(CMeshImage *pImage, CMeshImage *pAfter);
    HRESULT AddMeshImage(CMeshImage *pImage);
    void RemoveMeshImage(CMeshImage *pImage);
    void RemoveAllMeshImages();
    HRESULT SetClipMargins(const MARGINS *pMargins);
    void UpdateMeshLayout();
    HRESULT AddDrawMesh2DInstruction(CResource *pTexture, CResource *pMeshList);

    UINT GetMeshImageCount() const { return m_meshImages.GetCount(); }
    CMeshImage *GetMeshImage(UINT i) const { return m_meshImages[i]; }

protected:
    CMesh2DVisual();
    ~CMesh2DVisual() override;

    HRESULT Initialize(MIL_CHANNEL__ *const pChannel) override;

    // The clip rectangle from the clip margins, or NULL.
    const RECT *GetMeshClip(RECT *prc) const;

    template <typename T, typename... Args> friend T *HeapNew(Args... args);

public:
    DynArray<CMeshImage *> m_meshImages;    // +0xE0 referenced
    MARGINS *m_pClipMargins;                // +0x100 heap block, or NULL
};
static_assert(offsetof(CMesh2DVisual, m_meshImages) == 0xE0, "CMesh2DVisual layout");
static_assert(sizeof(CMesh2DVisual) == 0x108, "CMesh2DVisual layout");
