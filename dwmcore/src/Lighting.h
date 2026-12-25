#pragma once

// docs/Lighting.md: OpenDWM's composition lights (19041's CCompositionLight classes, CLightStack and lighting shaders):
// what a visual draws, or a scene-lighting effect of its brush, in the light of the lights that target the visual or one
// above it. The lights are nodes (MilNodeSchemas.cpp). Not in the original.

#include "CFilterEffectRenderer.h"

class CContentImage;
class CDrawingContext;
class CMilNode;
class CMilSlaveResource;
class CMilVisual;

namespace Lighting
{
struct Lights
{
    float ambient[3];                       // the ambient lights' sum
    const CMilNode *rgpLights[2];           // the others: 19041 takes two
    UINT cLights;
};
// The amounts of a scene-lighting effect (EffectGraph.cpp).
struct SceneAmounts
{
    float ambient, diffuse, shine, specular;
    UINT fPhysical;                         // the physically based Blinn-Phong model
};

// False when no light is for the visual: it is drawn as it is. Black lights leave it black.
bool GetLights(const CMilVisual &visual, Lights *pLights);
// pLight's own changed: what it shines on is drawn again; for a spot light, only what it reaches or reached.
void NotifyVisuals(CMilSlaveResource *pLight);

// Into output, which is drawn over: image's colours in the light, or with pScene the light on image as a normal map
// (nullptr: a plane). rgToVisual takes a pixel (x, y, 1) to the visual's plane, times w (column vectors).
HRESULT Draw(const CMilVisual &visual, const Lights &lights, const float (&rgToVisual)[3][3], const SceneAmounts *pScene,
             const FilterEffectImage *pImage, const FilterEffectOutput &output);
// The pixels of the context's target to the visual's plane, under the context's transform. False: it cannot be inverted.
bool GetToVisual(CDrawingContext *pContext, float (*prgToVisual)[3][3]);
}
