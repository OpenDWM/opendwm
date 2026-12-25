#pragma once

// docs/CMilPrimitiveGroupDuce.md: OpenDWM's primitive group (type 0x4F05, commands 0x4F09-0x4F0B), 10240's
// CPrimitiveGroup: a visual's content as D2D's compositor primitives (rectangles under a 3x2 matrix, filled with a
// colour or a surface), which XAML writes into a shared section. Not in the original.

#include "CMilSlaveResource.h"
#include "TMilRect.h"

struct MilBitmapSampling;

class CDrawingContext;
class CMilCompositionSurfaceBitmapDuce;
class CMilPrimitiveColorDuce;
struct IMILBitmapSource;
struct IMILEffectList;
struct PrimitiveMesh;

// The buffer an ADDPRIMITIVES names: OpenDWM's is 10240's D2D compositor buffer, as 10240's dwmcore reads it
// (CPrimitiveGroup::ResolveSharedMemoryBuffer 0x180056CCC, CPrimitiveGroupDrawListGenerator::UpdateHWDrawListCache
// 0x180015EBC, CDrawListPrimitiveBuilder::AppendRect 0x180016A30). A header, then cbStates bytes of drawing states,
// cbPrimitives bytes of primitives and cbHitTest bytes of hit-test shapes.
namespace PrimitiveBuffer
{
#pragma pack(push, 4)
struct Header
{
    UINT cSurfaces;         // +0x00 the first surfaces of ADDSURFACERESOURCES (D2e)
    UINT cMaskSurfaces;     // +0x04 the surfaces after them
    UINT cColors;           // +0x08 colour resources (ADDCOLORRESOURCES; none in the D0 tapes) (not read: the
                            //       states' iFirstColor and cColors index the group's)
    UINT cbPrimitives;      // +0x0C
    UINT cbStates;          // +0x10
    UINT cbHitTest;         // +0x14
    UINT cHitTestExtra;     // +0x18 (guess: name) checked for overflow with cbPrimitives / 148
    UINT ibHitTestClip;     // +0x1C a primitive's offset, or 0xFFFFFFFF
    UINT unknown20[3];      // +0x20
    float rcOpaque[4];      // +0x2C the largest opaque rectangle: left, top, right, bottom (not used: occlusion)
};
static_assert(sizeof(Header) == 60, "PrimitiveBuffer::Header");

// D2D1_COMPOSITOR_DRAWING_STATE: a run of primitives with what they share.
struct DrawingState
{
    UINT cLayers;           // +0x00 layer states per primitive: a primitive is 48 + 100 * cLayers bytes
    UINT flags;             // +0x04 c_stateClip; 0x01, 0x02, 0x20: how 10240 meshes the primitives (not kept)
    UINT iFirstColor;       // +0x08 the state's colour resources: the group's from this one (Layer::iColor)
    UINT cColors;           // +0x0C
    UINT ibPrimitives;      // +0x10 in the primitives
    UINT cPrimitives;       // +0x14
    UINT unknown18[4];      // +0x18
    UINT iSurface;          // +0x28 a surface (cSurfaces), or none
    UINT surfaceSampler[3]; // +0x2C D2D1_INTERPOLATION_MODE, then D2D1_EXTEND_MODE along x and along y (10240's
                            //       GetSamplerModeType 0x1800168CC)
    UINT iMask;             // +0x38 a mask surface (cMaskSurfaces), or none
    UINT maskSampler[3];    // +0x3C the same for the mask
    UINT unknown48[18];     // +0x48
};
static_assert(sizeof(DrawingState) == 144, "PrimitiveBuffer::DrawingState");

const UINT c_stateClip = 0x40;      // the state's first primitive is the clip of the states after it

struct Primitive
{
    float left, top, right, bottom;     // +0x00
    float m11, m12, m21, m22, dx, dy;   // +0x10 to the group's space (row vectors, as D2D's)
    UINT unknown28;                     // +0x28
    UINT edgeFlags;                     // +0x2C D2D1_EDGE_FLAGS: a byte per edge (top, right, bottom, left), 3 for
                                        //       antialiased (PrimitiveMesh::Build)
};
static_assert(sizeof(Primitive) == 48, "PrimitiveBuffer::Primitive");

// After the primitive, when its state has a layer.
struct Layer
{
    float color[4];         // +0x00 r, g, b, a: sRGB, not premultiplied
    float surface[10];      // +0x10 the surface's 3x2 matrix from the primitive's space to 0..1, then a clamp rectangle
    float mask[10];         // +0x38 the same for the mask
    UINT iColor;            // +0x60 a colour resource: the group's colour iFirstColor + min(iColor, 7) of the state,
                            //       when min(iColor, 7) is below the state's cColors; it multiplies the colour
};
static_assert(sizeof(Layer) == 100, "PrimitiveBuffer::Layer");
#pragma pack(pop)

// PORT10: a group's hit-test shapes in its space (CMilPrimitiveGroupDuce::GetHitShapes): parallelograms, read-only once
// built and shared with the input thread's drag regions (platform/DragRegions.h). AddRef and Release on any thread.
struct HitShapes
{
    volatile LONG cRef;
    UINT cQuads;
    float rgQuads[1][8];    // cQuads of them: their corners (x, y) in order

    void AddRef() { InterlockedIncrement(&cRef); }
    void Release();
    // In one of them.
    bool Contains(float x, float y) const;
};
}

class CMilPrimitiveGroupDuce : public CMilSlaveResource
{
public:
    explicit CMilPrimitiveGroupDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }
    ~CMilPrimitiveGroupDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override;

    HRESULT ProcessAddPrimitives(CMilSlaveHandleTable *pTable, const MILCMD_PRIMITIVEGROUP_ADDPRIMITIVES *pCmd);
    HRESULT ProcessSetDirtyRect(CMilSlaveHandleTable *pTable, const MILCMD_PRIMITIVEGROUP_SETDIRTYRECT *pCmd,
                                const void *pvData, UINT cbData);
    HRESULT ProcessSetBoundsRect(CMilSlaveHandleTable *pTable, const MILCMD_PRIMITIVEGROUP_SETBOUNDSRECT *pCmd);
    HRESULT ProcessAddSurfaceResources(CMilSlaveHandleTable *pTable, const MILCMD_PRIMITIVEGROUP_ADDSURFACERESOURCES *pCmd,
                                       const void *pvData, UINT cbData);
    HRESULT ProcessClearSurfaceResources(CMilSlaveHandleTable *pTable,
                                         const MILCMD_PRIMITIVEGROUP_CLEARSURFACERESOURCES *pCmd);
    HRESULT ProcessAddColorResources(CMilSlaveHandleTable *pTable, const MILCMD_PRIMITIVEGROUP_ADDCOLORRESOURCES *pCmd,
                                     const void *pvData, UINT cbData);
    HRESULT ProcessClearColorResources(CMilSlaveHandleTable *pTable,
                                       const MILCMD_PRIMITIVEGROUP_CLEARCOLORRESOURCES *pCmd);

    // The content's bounds, as the last SETBOUNDSRECT gave them (10240's CPrimitiveGroup::GetBounds 0x1800562A0).
    const CMilRectF &GetBounds() const { return m_rcBounds; }
    // PORT10: where in its bounds a hit test hits the group (the .cpp's comment): a reference for the caller to release,
    // or nullptr when nothing does. On the composition thread.
    PrimitiveBuffer::HitShapes *GetHitShapes();
    HRESULT Draw(CDrawingContext *pContext);

    // A primitive's mesh as the context draws it (BuildMesh), and the mesh filled from a surface (fMask false) or a mask
    // through its layer, sampled as given, at rOpacity (the .cpp's comments). Also the Windows.UI.Composition
    // primitive's (CMilPrimitiveDuce).
    static bool BuildMesh(CDrawingContext *pContext, const PrimitiveBuffer::Primitive &primitive, PrimitiveMesh *pMesh);
    static HRESULT DrawLayerPrimitive(CDrawingContext *pContext, PrimitiveMesh &mesh, const PrimitiveBuffer::Layer &layer,
                                      IMILBitmapSource *pBitmap, bool fOpaque, bool fMask, float rOpacity,
                                      const MilBitmapSampling &sampling);
    static HRESULT DrawMaskedPrimitive(CDrawingContext *pContext, PrimitiveMesh &mesh, const PrimitiveBuffer::Layer &layer,
                                       IMILBitmapSource *pSurface, bool fOpaque,
                                       const MilBitmapSampling &surfaceSampling, IMILBitmapSource *pMask,
                                       const MilBitmapSampling &maskSampling, float rOpacity);

private:
    void FreeContent();
    PrimitiveBuffer::HitShapes *BuildHitShapes() const;
    // A state's primitives, when they lie in the buffer: the first and the stride.
    bool GetPrimitives(const PrimitiveBuffer::DrawingState &state, const BYTE **ppbFirst, UINT *pcbStride) const;
    void ReleaseSurfaces();
    void ReleaseColors();
    // A resource array with room for cMore more after its cUsed (*pcSlots its room), grown when it has not.
    static HRESULT EnsureSlots(void **ppv, UINT cUsed, UINT cMore, UINT *pcSlots);
    // The layer's colour times its colour resource's, when the state gives it one (10240: the premultiplied colours'
    // product, CHWDrawListCache::EnsureColorAnimationsProcessed 0x1800DEAC8).
    void ApplyColorResource(const PrimitiveBuffer::DrawingState &state, PrimitiveBuffer::Layer *pLayer) const;
    // ADDSURFACERESOURCES' surface i, when it shows a buffer; nullptr otherwise.
    CMilCompositionSurfaceBitmapDuce *GetShownSurface(UINT64 i) const;
    static HRESULT GetLayerFill(const PrimitiveBuffer::Layer &layer, IMILBitmapSource *pBitmap, bool fOpaque,
                                bool fMask, float rOpacity, UINT *pWidth, UINT *pHeight, IMILEffectList **ppEffects,
                                bool *pfDraw);

public:
    PrimitiveBuffer::DrawingState *m_pStates;   // copied from the section; nullptr: no content
    UINT m_cStates;
    BYTE *m_pbPrimitives;                       // copied from the section
    UINT m_cbPrimitives;
    UINT m_cSurfaces;                           // the header's
    UINT m_cMaskSurfaces;
    BYTE *m_pbHitTest;                          // the hit-test records, copied from the section
    UINT m_cbHitTest;
    UINT m_ibHitTestClip;                       // the header's
    PrimitiveBuffer::HitShapes *m_pHitShapes;   // GetHitShapes', once m_fHitShapes
    bool m_fHitShapes;
    CMilRectF m_rcBounds;
    CMilCompositionSurfaceBitmapDuce **m_rgpSurfaces;  // ADDSURFACERESOURCES' surfaces, registered (the group depends on
    UINT m_cSurfaceResources;                           // them); the header's counts split them into surfaces and masks
    UINT m_cSurfaceSlots;
    CMilPrimitiveColorDuce **m_rgpColors;       // ADDCOLORRESOURCES' colours, registered
    UINT m_cColorResources;
    UINT m_cColorSlots;
};
