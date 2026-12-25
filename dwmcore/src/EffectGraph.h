#pragma once

// docs/EffectGraph.md: OpenDWM's effect graphs: what a 19041 effect brush draws. An application's effect description
// (Windows.UI.Composition's CreateEffectFactory) arrives flattened and serialized in a shared section (wuceffects.dll's
// FlattenedEffectGraph), and is drawn one FilterEffectPass or more a node, where 19041 compiles a pixel shader of it.
// Not in the original.

#include "CFilterEffectRenderer.h"
#include "Lighting.h"
#include "MilImaging.h"
#include "TMilRect.h"

class CDrawingContext;
struct CMilExpressionValue;

class CEffectGraph
{
public:
    // The node types, in the order of c_rgTypes (EffectGraph.cpp).
    enum Type
    {
        AlphaMask, AffineTransform2D, ArithmeticComposite, Blend, Border, ColorMatrix, Composite, Contrast, CrossFade,
        DistantDiffuse, DistantSpecular, Exposure, Flood, GammaTransfer, GaussianBlur, Grayscale, HueRotation, Invert,
        LinearTransfer, LuminanceToAlpha, Opacity, PointDiffuse, PointSpecular, Saturation, SceneLighting, Sepia,
        SpotDiffuse, SpotSpecular, TemperatureAndTint, Tint, WhiteNoise, TypeCount
    };
    // FlattenedEffectGraph's own limits (0x180002D3C); the sources' and the properties' are ours, above what fits it.
    static const UINT c_cMaxInputs = 4;
    static const UINT c_cMaxSubgraphs = 5;
    static const UINT c_cMaxNodes = 25;
    static const UINT c_cMaxAnimatable = 375;
    static const UINT c_cMaxSources = 128;
    static const UINT c_cbMaxProperties = c_cMaxNodes * 88;

    struct Source
    {
        enum Kind : UINT { None = 0, FromNode = 1, FromInput = 2, FromSubgraph = 3 };
        UINT kind;
        UINT index;
    };
    struct Node
    {
        Type type;
        UINT iFirstSource, cSources;
        UINT ibProperties;              // its type's property structure
    };
    // Property i of the brush's property set.
    struct Animatable
    {
        UINT node, property;
        UINT mapping;                   // Mapping
    };
    enum Mapping : UINT
    {
        Direct = 1, ComponentX = 2, ComponentY = 3, ComponentZ = 4, ComponentW = 5, RadiansToDegrees = 7,
        ColorToVector3 = 9, ColorToVector4 = 10
    };

    // What the graph is drawn over: a rectangle of the target's pixels.
    struct Space
    {
        float scaleX, scaleY;           // pixels to a unit of the brush
        float offsetX, offsetY;         // the pixel of the brush's origin
        CMilRectF rcBrush;              // the brush's rectangle, in pixels
    };
    // The brush's side of a drawing.
    struct Client
    {
        // Named input index over the pixels rc, transparent where it draws nothing, in a new bitmap.
        virtual HRESULT DrawInput(UINT index, const RECT &rc, FilterEffectImage *pImage) = 0;
        // The input as a bitmap to sample at any pixel, for a border effect, which repeats it. False: it is no surface.
        virtual bool GetInputTexture(UINT index, const Space &space, FilterEffectInput *pInput) = 0;
        virtual bool GetProperty(UINT property, CMilExpressionValue *pValue) = 0;
        // The light on a normal map, or on a plane (nullptr), into output (docs/Lighting.md).
        virtual HRESULT DrawLight(const Space &space, const Lighting::SceneAmounts &amounts,
                                  const FilterEffectImage *pNormals, const FilterEffectOutput &output) = 0;
        // Whether DrawLight's output is one colour on a plane: only ambient lights shine, or there are none.
        virtual bool GetEvenLight(const Lighting::SceneAmounts &amounts, float (*pColor)[4]) = 0;
    };

    // The description of cb bytes. E_INVALIDARG for one that is not whole or names an unknown effect.
    static HRESULT Create(const BYTE *pb, UINT cb, CEffectGraph **ppGraph);

    bool HasType(Type type) const;
    // Whether a pixel of the output takes more of an input than the same pixel.
    bool SpreadsPixels() const;
    // Whether the graph surely draws nothing, whatever its inputs show: XAML's reveal brushes away from the light.
    bool IsTransparent(CDrawingContext *pContext, Client *pClient, const Space &space) const;
    // The graph's output over the pixels rc.
    HRESULT Draw(CDrawingContext *pContext, Client *pClient, const Space &space, const RECT &rc,
                 FilterEffectImage *pOutput) const;

    // Plain data, filled by Create.
    Node m_rgNodes[c_cMaxNodes];
    Source m_rgSources[c_cMaxSources];
    Animatable m_rgAnimatable[c_cMaxAnimatable];
    UINT m_rgSubgraphOutputs[c_cMaxSubgraphs];      // each subgraph's last node
    BYTE m_rgbProperties[c_cbMaxProperties];
    UINT m_cInputs, m_cSubgraphs, m_cNodes, m_cAnimatable;
};
