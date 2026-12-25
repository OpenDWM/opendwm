// docs/CMilNode.md (OpenDWM): the schemas. Property ids, value types and defaults from 19041's dwmcore: each class's
// AnimatedProperty table and constructor.

#include "CMilNode.h"
#include "CMilPrimitiveDuce.h"

#include <float.h>

namespace
{
using namespace MilExpressionType;

const MilNodeSchema c_rgSchemas[] = {
    // CColorGradientStop (21).
    {TYPE_GRADIENTSTOP, TYPE_NULL,
     {{0, Scalar, MilNodeSlots::GradientStop::Offset}, {1, Vector4, MilNodeSlots::GradientStop::Color}}},

    // CLinearGradientBrush (97).
    {TYPE_COMPOSITIONLINEARGRADIENT, TYPE_COMPOSITIONGRADIENT,
     {{5, Vector2, MilNodeSlots::Gradient::Start}, {6, Vector2, MilNodeSlots::Gradient::End}},
     {0.0f, 0.0f, 1.0f, 0.0f},
     {0, 2, 1},
     {TYPE_TRANSFORM},
     {TYPE_GRADIENTSTOP}},

    // CRadialGradientBrush (136).
    {TYPE_COMPOSITIONRADIALGRADIENT, TYPE_COMPOSITIONGRADIENT,
     {{5, Vector2, MilNodeSlots::Gradient::Center},
      {6, Vector2, MilNodeSlots::Gradient::Radius},
      {7, Vector2, MilNodeSlots::Gradient::OriginOffset}},
     {0.5f, 0.5f, 0.5f, 0.5f, 0.0f, 0.0f},
     {0, 2, 1},
     {TYPE_TRANSFORM},
     {TYPE_GRADIENTSTOP}},

    // CEllipseGeometry (57), CLineGeometry (100), CPathGeometry (124); the trims are CGeometry's.
    {TYPE_ELLIPSEGEOMETRY, TYPE_GEOMETRY,
     {{1, Scalar, MilNodeSlots::Geometry::TrimStart},
      {2, Scalar, MilNodeSlots::Geometry::TrimEnd},
      {3, Scalar, MilNodeSlots::Geometry::TrimOffset},
      {4, Vector2, MilNodeSlots::Geometry::Center},
      {5, Vector2, MilNodeSlots::Geometry::Radius}},
     {0.0f, 1.0f, 0.0f}},
    {TYPE_LINEGEOMETRY, TYPE_GEOMETRY,
     {{1, Scalar, MilNodeSlots::Geometry::TrimStart},
      {2, Scalar, MilNodeSlots::Geometry::TrimEnd},
      {3, Scalar, MilNodeSlots::Geometry::TrimOffset},
      {4, Vector2, MilNodeSlots::Geometry::Start},
      {5, Vector2, MilNodeSlots::Geometry::End}},
     {0.0f, 1.0f, 0.0f}},
    {TYPE_COMPOSITIONPATHGEOMETRY, TYPE_GEOMETRY,
     {{1, Scalar, MilNodeSlots::Geometry::TrimStart},
      {2, Scalar, MilNodeSlots::Geometry::TrimEnd},
      {3, Scalar, MilNodeSlots::Geometry::TrimOffset}},
     {0.0f, 1.0f, 0.0f}},

    // CSpriteVectorShape (177), CContainerVectorShape (44).
    {TYPE_SPRITESHAPE, TYPE_VECTORSHAPE,
     {{10, Scalar, MilNodeSlots::Shape::DashOffset},
      {11, Scalar, MilNodeSlots::Shape::MiterLimit},
      {12, Scalar, MilNodeSlots::Shape::Thickness}},
     {0.0f, 1.0f, 1.0f},
     {},
     {TYPE_TRANSFORM, TYPE_GEOMETRY, TYPE_COMPOSITIONBRUSH, TYPE_COMPOSITIONBRUSH}},
    {TYPE_CONTAINERSHAPE, TYPE_VECTORSHAPE, {}, {}, {}, {TYPE_TRANSFORM}, {TYPE_VECTORSHAPE}},

    // CViewBox (193).
    {TYPE_VIEWBOX, TYPE_NULL,
     {{0, Vector2, MilNodeSlots::ViewBox::Offset},
      {1, Vector2, MilNodeSlots::ViewBox::Size},
      {3, Scalar, MilNodeSlots::ViewBox::HorizontalAlignment},
      {4, Scalar, MilNodeSlots::ViewBox::VerticalAlignment}},
     {0.0f, 0.0f, 0.0f, 0.0f, 0.5f, 0.5f},
     {MilCompositionStretch::Uniform}},

    // CVisualSurface (200).
    {TYPE_VISUALSURFACE, TYPE_NULL,
     {{1, Vector2, MilNodeSlots::VisualSurface::SourceOffset}, {2, Vector2, MilNodeSlots::VisualSurface::SourceSize},
      {MilNodeSlots::VisualSurface::RealizationSizeProperty, Vector2, MilNodeSlots::VisualSurface::RealizationSize}},
     {},
     {},
     {TYPE_VISUAL}},

    // CDropShadow (53).
    {TYPE_DROPSHADOW, TYPE_NULL,
     {{0, Scalar, MilNodeSlots::DropShadow::BlurRadius},
      {1, Vector4, MilNodeSlots::DropShadow::Color},
      {3, Vector3, MilNodeSlots::DropShadow::Offset},
      {4, Scalar, MilNodeSlots::DropShadow::Opacity}},
     {9.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f},
     {},
     {TYPE_COMPOSITIONBRUSH}},

    // CProjectedShadowCaster (130), CProjectedShadowReceiver (131), CProjectedShadowScene (132).
    {TYPE_SHADOWCASTER, TYPE_NULL, {}, {}, {}, {TYPE_VISUAL, TYPE_COMPOSITIONBRUSH, TYPE_VISUAL, TYPE_COMPOSITIONBRUSH}},
    {TYPE_SHADOWRECEIVER, TYPE_NULL, {}, {}, {}, {TYPE_COMPOSITIONBRUSH, TYPE_VISUAL}},
    {TYPE_SHADOWSCENE, TYPE_NULL,
     {{0, Scalar, MilNodeSlots::ShadowScene::BlurMultiplier},
      {3, Scalar, MilNodeSlots::ShadowScene::MaxBlur},
      {4, Scalar, MilNodeSlots::ShadowScene::MaxOpacity},
      {5, Scalar, MilNodeSlots::ShadowScene::MinBlur},
      {6, Scalar, MilNodeSlots::ShadowScene::MinOpacity},
      {7, Scalar, MilNodeSlots::ShadowScene::OpacityFalloff}},
     {FLT_MAX, 0.0f, 1.0f, 1.0f, 0.0f, -1.0f},
     {},
     {TYPE_COMPOSITIONLIGHT},
     {TYPE_SHADOWCASTER, TYPE_SHADOWRECEIVER}},

    // CCompositionAmbientLight (30), CCompositionDistantLight (32), CCompositionPointLight (36), CCompositionSpotLight
    // (39): the inner cone's colour and intensity are at the other lights' slots.
    {TYPE_COMPOSITIONAMBIENTLIGHT, TYPE_COMPOSITIONLIGHT,
     {{3, Vector4, MilNodeSlots::Light::Color}, {4, Scalar, MilNodeSlots::Light::Intensity}},
     {1.0f, 1.0f, 1.0f, 1.0f, 1.0f},
     {1},
     {TYPE_VISUAL},
     {TYPE_VISUAL, TYPE_VISUAL}},
    {TYPE_COMPOSITIONDISTANTLIGHT, TYPE_COMPOSITIONLIGHT,
     {{3, Vector4, MilNodeSlots::Light::Color},
      {5, Vector3, MilNodeSlots::Light::Direction},
      {6, Scalar, MilNodeSlots::Light::Intensity}},
     {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f},
     {1},
     {TYPE_VISUAL},
     {TYPE_VISUAL, TYPE_VISUAL}},
    {TYPE_COMPOSITIONPOINTLIGHT, TYPE_COMPOSITIONLIGHT,
     {{6, Vector4, MilNodeSlots::Light::Color},
      {8, Vector3, MilNodeSlots::Light::Offset},
      {3, Scalar, MilNodeSlots::Light::Attenuation},
      {4, Scalar, MilNodeSlots::Light::Attenuation + 1},
      {5, Scalar, MilNodeSlots::Light::Attenuation + 2},
      {9, Scalar, MilNodeSlots::Light::Intensity},
      {10, Scalar, MilNodeSlots::Light::Cutoff},
      {11, Scalar, MilNodeSlots::Light::Cutoff + 1}},
     {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 100.0f, 0.0f, 0.0f, 0.0f, 1.0f},
     {1},
     {TYPE_VISUAL},
     {TYPE_VISUAL, TYPE_VISUAL}},
    {TYPE_COMPOSITIONSPOTLIGHT, TYPE_COMPOSITIONLIGHT,
     {{10, Vector4, MilNodeSlots::Light::Color},
      {15, Vector4, MilNodeSlots::Light::OuterColor},
      {3, Scalar, MilNodeSlots::Light::Attenuation},
      {4, Scalar, MilNodeSlots::Light::Attenuation + 1},
      {5, Scalar, MilNodeSlots::Light::Attenuation + 2},
      {12, Vector3, MilNodeSlots::Light::Offset},
      {7, Vector3, MilNodeSlots::Light::Direction},
      {8, Scalar, MilNodeSlots::Light::InnerAngle},
      {13, Scalar, MilNodeSlots::Light::OuterAngle},
      {11, Scalar, MilNodeSlots::Light::Intensity},
      {16, Scalar, MilNodeSlots::Light::OuterIntensity},
      {17, Scalar, MilNodeSlots::Light::Cutoff},
      {18, Scalar, MilNodeSlots::Light::Cutoff + 1}},
     {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 100.0f, 0.0f, 0.0f, -1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
      1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 0.5235988f, 1.5707963f},
     {1},
     {TYPE_VISUAL},
     {TYPE_VISUAL, TYPE_VISUAL}},

    // What CSpriteVisual (178), CLayerVisual (91), CShapeVisual (168) and CRedirectVisual (141) add to CVisual.
    {TYPE_VISUAL, TYPE_NULL, {}, {}, {}, {TYPE_DROPSHADOW, TYPE_COMPOSITIONBRUSH, TYPE_VIEWBOX, TYPE_VISUAL},
     {TYPE_VECTORSHAPE, TYPE_COMPOSITIONLIGHT, TYPE_COMPOSITIONLIGHT}},

    // CProxyGeometry (135).
    {TYPE_PROXYGEOMETRY, TYPE_NULL, {}, {}, {}, {TYPE_VIEWBOX}},
};
}

const MilNodeSchema *MilNodeSchema::Find(MIL_RESOURCE_TYPE type)
{
    for (const MilNodeSchema &schema : c_rgSchemas)
    {
        if (schema.type == type)
            return &schema;
    }
    return nullptr;
}
