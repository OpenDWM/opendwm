#pragma once

// docs/CMilCompositionSurfaceBitmapDuce.md: OpenDWM's composition-surface bitmap (type 0x4F06, command 0x4F0C), 10240's
// CCompositionSurfaceBitmap: a DirectComposition surface or swap chain (DCompSurfaces.h) as a primitive group's surface
// or a visual's content. Not in the original.

#include "CMilSlaveResource.h"
#include "TMilRect.h"

class CDrawingContext;
class CMILMatrix;
class CShapeBase;
struct IMILBitmapSource;

namespace DCompSurfaces
{
struct Surface;
}

class CMilCompositionSurfaceBitmapDuce : public CMilSlaveResource
{
public:
    explicit CMilCompositionSurfaceBitmapDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }
    ~CMilCompositionSurfaceBitmapDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_COMPOSITIONSURFACEBITMAP *pCmd);

    // The buffer the surface shows, or nullptr.
    IMILBitmapSource *GetBitmapNoRef() const;
    // Whether its alpha means nothing: the client's (m_fIgnoreAlpha) or the buffer's (DCompSurfaces::IsOpaque).
    bool IsOpaque() const;
    // Whether it is a swap chain's (DCompSurfaces::IsSwapChain), and the part of its buffer shown with the transform to
    // the surface's space (DCompSurfaces::GetShownPart; empty without a surface).
    bool IsSwapChain() const;
    void GetShownPart(CMilRectF *prcSource, CMILMatrix *pBufferToSurface) const;
    // As a visual's content: the shown part of the buffer, through the surface's transform (DCompSurfaces::GetShownPart),
    // from the visual's origin. As a window's content (CWindowNode's FlipEx surface), the surface is stretched over
    // *prcDest, and drawn only where pClip is (in the same space).
    CMilRectF GetBounds() const;
    HRESULT Draw(CDrawingContext *pContext, const CMilRectF *prcDest = nullptr, CShapeBase *pClip = nullptr);

    // The surface shows something new (DCompSurfaces): prcDirty, the part of the shown buffer that changed in its pixels,
    // or nullptr for a new picture.
    void OnSurfaceUpdated(const CMilRectF *prcDirty);

private:
    void ReleaseSurface();

public:
    DCompSurfaces::Surface *m_pSurface;     // a reference, or nullptr
    bool m_fIgnoreAlpha;    // the command's flags != 0: the client's surface ignores alpha
};
