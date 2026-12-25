#pragma once

// docs/CMilVisualSurfaceDuce.md: OpenDWM's visual surface (type 0x4F41), 19041's CVisualSurface: part of a visual's tree
// as an image, for a surface brush. The image is a cached visual image's (CMilCachedVisualImageDuce). Not in the original.

#include "CMilNode.h"

class CMilCachedVisualImageDuce;
struct IMILBitmapSource;

class CMilVisualSurfaceDuce : public CMilNodeDuce
{
public:
    explicit CMilVisualSurfaceDuce(CComposition *pComposition);
    ~CMilVisualSurfaceDuce() override;

    // The part's size in the visual's units, what a brush lays out.
    const float *GetSize() const { return m_node.Floats(MilNodeSlots::VisualSurface::SourceSize); }
    // The part over a whole bitmap: of the realization size, else of rScaleX by rScaleY pixels a unit. nullptr: nothing to
    // show, or it is being drawn into itself.
    HRESULT GetBitmap(float rScaleX, float rScaleY, IMILBitmapSource **ppBitmap);

private:
    CComposition *m_pComposition;           // no reference
    CMilCachedVisualImageDuce *m_pImage;    // made at the first draw
    bool m_fRendering;
};
