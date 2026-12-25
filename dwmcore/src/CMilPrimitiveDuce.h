#pragma once

// docs/CMilPrimitiveDuce.md: OpenDWM's primitive (type 0x4F15, commands 0x4F36-0x4F37), 10240's CPrimitive: the content
// Windows.UI.Composition gives a visual, which fills the visual's size with a colour (SolidColorVisual) or an image
// stretched into it (ImageVisual). Not in the original.

#include "CMilSlaveResource.h"
#include "TMilRect.h"

class CDrawingContext;
class CMilCompositionSurfaceBitmapDuce;

namespace MilPrimitiveMode
{
    enum Enum : UINT
    {
        None = 0,           // draws nothing
        Color = 1,          // PRIMITIVE_COLORSTATEUPDATE
        Surface = 2,        // PRIMITIVE_SURFACESTATEUPDATE
        Effect = 3,         // PRIMITIVE_EFFECTSTATEUPDATE (D7f: a compiled effect)
    };
}

// Windows.UI.Composition.CompositionStretch.
namespace MilCompositionStretch
{
    enum Enum : UINT
    {
        None = 0,           // the source's size, placed by the alignment ratios
        Fill = 1,           // the visual's size
        Uniform = 2,        // the largest of the source's shape inside the visual, placed by the ratios
        UniformToFill = 3,  // the smallest of the source's shape covering the visual, placed by the ratios, cut to it
    };
}

class CMilPrimitiveDuce : public CMilSlaveResource
{
public:
    explicit CMilPrimitiveDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }
    ~CMilPrimitiveDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;
    void UnRegisterNotifiers() override;

    HRESULT ProcessColorStateUpdate(CMilSlaveHandleTable *pTable, const MILCMD_PRIMITIVE_COLORSTATEUPDATE *pCmd);
    HRESULT ProcessSurfaceStateUpdate(CMilSlaveHandleTable *pTable, const MILCMD_PRIMITIVE_SURFACESTATEUPDATE *pCmd);

    // As the content of a visual of that size (its layout size; 10240's CVisual +148): (0, 0)-(width, height).
    static CMilRectF GetBounds(float width, float height);
    HRESULT Draw(CDrawingContext *pContext, float width, float height) const;

    // 10240's CPrimitive::CalculateDestinationRect (0x18011684C): where a source of size (sourceWidth, sourceHeight)
    // goes in a visual of size (width, height) for a stretch and alignment ratios, cut to the visual; and the transform
    // from the visual's space to the source's (a 3x2: m11, m12, m21, m22, dx, dy), *pfIdentity when it is the identity.
    static void CalculateDestinationRect(float sourceWidth, float sourceHeight, float width, float height, UINT stretch,
                                         float horizontalRatio, float verticalRatio, CMilRectF *prcDestination,
                                         float (&rgVisualToSource)[6], bool *pfIdentity);

private:
    void ReleaseResources();
    HRESULT DrawSurface(CDrawingContext *pContext, float width, float height, float rOpacity) const;

public:
    MilPrimitiveMode::Enum m_mode;
    D3DCOLORVALUE m_color;                          // Color: a D2D colour (sRGB, not premultiplied)
    CMilCompositionSurfaceBitmapDuce *m_pSurface;   // Surface: registered
    CMilRectF m_rcSource;                           // the part of the surface shown
    float m_rgSourceToSurface[6];                   // 3x2, from the source rectangle's space to the surface's 0..1
    UINT m_stretch;                                 // MilCompositionStretch
    float m_horizontalRatio;
    float m_verticalRatio;
};
