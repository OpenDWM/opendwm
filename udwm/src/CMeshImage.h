#pragma once

#include "CBaseObject.h"
#include "DynArrayImpl.h"
#include "milcore.h"

class CBitmapSource;
class CMesh2DVisual;
class CResource;
struct Mesh2D;

namespace MeshHiddenMargins
{
    enum FlagsEnum : UINT
    {
        None = 0,
        Left = 1,
        Right = 2,
        Top = 4,
        Bottom = 8,
    };
}

// docs/CMeshImage.md: one textured element of a CMesh2DVisual. Its source bitmap is drawn as a nine-grid, or as
// a list of rectangles (SetGeometry), into a dwmcore mesh resource (TYPE_MESHGEOMETRY2D).
class CMeshImage : public CBaseObject
{
public:
    static HRESULT Create(MIL_CHANNEL__ *const pChannel, CMeshImage **ppImage);

    void DisconnectFromParent();
    HRESULT Validate();
    void SetMarginClip(const RECT *prc);
    void SetOffset(const POINT &pt);
    void SetSize(const SIZE &size);
    void SetOpacity(float opacity);
    void SetBitmapSource(CBitmapSource *pSource);
    void SetHiddenMargins(UINT flags);
    void SetViewPort(const MilPointAndSizeL *pViewport);
    void SetInsetFromParent(const MARGINS &inset);
    HRESULT SetGeometry(HRGN const hrgn);
    void SetClip(const RECT &rc);
    void ReleaseCompositionResources();

    CResource *GetMeshResource() const { return m_pMeshRes; }
    CBitmapSource *GetBitmapSource() const { return m_pSource; }

protected:
    CMeshImage();
    ~CMeshImage() override;

    virtual HRESULT Initialize(MIL_CHANNEL__ *pChannel);                            // 1
    virtual HRESULT AppendMesh(Mesh2D &mesh);                                       // 2
    virtual HRESULT AppendMeshNineGrid(Mesh2D &mesh, CBitmapSource *pSource);       // 3
    virtual void AddApproximateMeshSize(UINT *pcVertices, UINT *pcIndices);         // 4
    virtual void AddNineGridMeshSize(const MARGINS &nineGrid, UINT *pcVertices, UINT *pcIndices);  // 5

    HRESULT EnsureMeshResource();
    void SetDirtyFlags(DWORD flags, DWORD ownerFlags);
    HRESULT AppendMeshRect(Mesh2D &mesh, const RECT *prcSource, MilPointAndSizeD uv, MilPointAndSizeF dst, bool fMirror);

    template <typename T, typename... Args> friend T *HeapNew(Args... args);
    friend class CMesh2DVisual;

public:
    POINT m_offset;                     // +0x10
    SIZE m_size;                        // +0x18
    MARGINS m_insetFromParent;          // +0x20 0x7FFFFFFF = unset
    RECT m_clipBounds;                  // +0x30 {INT_MIN, INT_MIN, INT_MAX, INT_MAX} = none
    UINT m_hiddenMargins;               // +0x40 MeshHiddenMargins
    DWORD m_color;                      // +0x44 0x01010101 * alpha
    CBitmapSource *m_pSource;           // +0x48
    DynArray<RECT> *m_pRects;           // +0x50 SetGeometry's rectangles, or NULL for a nine-grid
    MilPointAndSizeL m_viewport;        // +0x58 a zero size means m_size
    CMesh2DVisual *m_pOwner;            // +0x68 not referenced
    CResource *m_pMeshRes;              // +0x70 TYPE_MESHGEOMETRY2D
    DWORD m_dirtyFlags;                 // +0x78 1 geometry, 2 colour
    MIL_CHANNEL__ *m_pChannel;          // +0x80
    RECT m_marginClip;                  // +0x88 valid when m_fHasMarginClip
    bool m_fHasMarginClip;              // +0x98
    bool m_fMirror;                     // +0x99
};
static_assert(offsetof(CMeshImage, m_pSource) == 0x48, "CMeshImage layout");
static_assert(offsetof(CMeshImage, m_pOwner) == 0x68, "CMeshImage layout");
static_assert(offsetof(CMeshImage, m_marginClip) == 0x88, "CMeshImage layout");
static_assert(offsetof(CMeshImage, m_fMirror) == 0x99, "CMeshImage layout");
static_assert(sizeof(CMeshImage) == 0xA0, "CMeshImage layout");
