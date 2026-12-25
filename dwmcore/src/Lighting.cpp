// docs/Lighting.md (OpenDWM)

#include "Lighting.h"
#include "CDrawingContext.h"
#include "CMilCompositionBrushDuce.h"
#include "CMilNode.h"
#include "CMilVisual.h"
#include "ContentImage.h"
#include "Instrumentation.h"
#include "Matrix3D.h"

#include <math.h>
#include <string.h>

namespace Slots = MilNodeSlots::Light;
namespace VisualSlots = MilNodeSlots::Visual;

namespace
{
const UINT c_cMaxDepth = 256;
const UINT c_compositePlus = 9;             // D2D1_COMPOSITE_MODE_PLUS
const float c_epsilon = 1.1920929e-6f;      // CCompositionLight's
const float c_halfPi = 1.5707964f;

// PSSceneLight's kinds (LightInfo's types).
enum { Ambient = 0, Distant = 1, Point = 2, Spot = 3 };

UINT GetKind(const CMilNode &light)
{
    switch (light.GetSchema().type)
    {
    case TYPE_COMPOSITIONDISTANTLIGHT:
        return Distant;
    case TYPE_COMPOSITIONPOINTLIGHT:
        return Point;
    case TYPE_COMPOSITIONSPOTLIGHT:
        return Spot;
    default:
        return Ambient;
    }
}

bool Holds(const CMilNode &node, UINT slot, const CMilSlaveResource *pResource)
{
    for (UINT i = 0; i < node.ArrayCount(slot); ++i)
    {
        if (node.ArrayResource(slot, i) == pResource)
            return true;
    }
    return false;
}

float Clamp(float value, float lo, float hi)
{
    return value > lo ? (value < hi ? value : hi) : lo;
}

void GetColor(const CMilNode &light, UINT color, UINT intensity, float (&rgb)[3])
{
    for (UINT i = 0; i < 3; ++i)
        rgb[i] = light.Float(color + i) * light.Float(intensity);
}

// 19041's CCompositionLight::IsBlackColor (0x1800C219C).
bool IsBlack(const float (&rgb)[3])
{
    return fabsf(rgb[0]) < c_epsilon && fabsf(rgb[1]) < c_epsilon && fabsf(rgb[2]) < c_epsilon;
}

bool Normalize(float *prg)
{
    const float length = sqrtf(prg[0] * prg[0] + prg[1] * prg[1] + prg[2] * prg[2]);
    if (length < c_epsilon)
        return false;
    for (UINT i = 0; i < 3; ++i)
        prg[i] /= length;
    return true;
}

// The visual's space to that of pAncestor, the visual itself or one above it. False: it is neither, or has no extent.
bool GetToAncestor(const CMilVisual &visual, const CMilVisual *pAncestor, CMILMatrix *pMatrix)
{
    pMatrix->SetToIdentity();
    for (const CMilVisual *p = &visual; p != pAncestor; p = p->m_pParent)
    {
        CMILMatrix local, offset;
        if (!p || FAILED(p->GetTransform3D(&local)))
            return false;
        p->GetOffset3D(&offset);
        local.Multiply(offset);
        pMatrix->Multiply(local);
    }
    CMILMatrix inverse = *pMatrix;
    return inverse.Invert();
}

const CMilVisual *GetSpace(const CMilNode &light)
{
    return static_cast<const CMilVisual *>(light.Reference(Slots::CoordinateSpace));
}

bool DrawsNothing(const CMilVisual &visual)
{
    return !visual.m_pContent && !visual.GetDropShadow() && visual.GetNodeKind() != MilNodeSlots::Visual::KindShape &&
           visual.GetNodeKind() != MilNodeSlots::Visual::KindRedirect;
}

// 19041's CCompositionSpotLight::AffectsVisual (0x180003C30): whether the cone of a light that shines straight down meets
// the visual. toLight: the visual's space to the light's. Any other light, and a visual that is no plain rectangle in the
// light's plane, count as met.
bool SpotReaches(const CMilNode &light, const CMilVisual &visual, const CMILMatrix &toLight)
{
    const float *pOffset = light.Floats(Slots::Offset), *pDirection = light.Floats(Slots::Direction);
    const float outer = light.Float(Slots::OuterAngle);
    const float (&m)[16] = toLight.m;
    if (pDirection[0] != 0.0f || pDirection[1] != 0.0f || !(pDirection[2] < 0.0f) ||
        !(light.Float(Slots::InnerAngle) <= outer) || !(outer <= c_halfPi - c_epsilon))
        return true;
    if (m[2] != 0.0f || m[6] != 0.0f || m[3] != 0.0f || m[7] != 0.0f || m[15] != 1.0f)
        return true;
    const bool fBrush = visual.m_pContent && visual.m_pContent->IsOfType(TYPE_COMPOSITIONBRUSH);
    const UINT nodeKind = visual.GetNodeKind();
    if (visual.GetDropShadow() || nodeKind == MilNodeSlots::Visual::KindRedirect ||
        (!fBrush && nodeKind != MilNodeSlots::Visual::KindShape))
        return true;

    const float height = pOffset[2] - m[14];
    if (!(height > 0.0f) || !(outer > 0.0f))
        return false;
    const float radius = height * tanf(outer);
    CMilRectF rc = CMilCompositionBrushDuce::GetBounds(visual.m_layout.layoutWidth, visual.m_layout.layoutHeight);
    toLight.Transform2DBounds(rc, rc);
    return rc.left < pOffset[0] + radius && rc.right > pOffset[0] - radius && rc.top < pOffset[1] + radius &&
           rc.bottom > pOffset[1] - radius;
}

// A light in effect for a visual, or not to be for one under it.
struct Entry
{
    const CMilSlaveResource *pLight;
    bool fExcluded;
};

const UINT c_cMaxEntries = 32;

void Add(Entry *prgEntries, UINT *pc, const CMilSlaveResource *pLight, bool fExcluded)
{
    if (*pc < c_cMaxEntries)
    {
        prgEntries[*pc].pLight = pLight;
        prgEntries[(*pc)++].fExcluded = fExcluded;
    }
}

// CVisual's lists: its own shared lights, and the lights that name it, which are its dependents.
void AddLights(const CMilVisual &visual, Entry *prgEntries, UINT *pc)
{
    const CMilNode &node = *visual.m_pNode;
    for (UINT i = 0; i < node.ArrayCount(VisualSlots::SharedLights); ++i)
        Add(prgEntries, pc, node.ArrayResource(VisualSlots::SharedLights, i), false);
    for (UINT i = 0; i < node.ArrayCount(VisualSlots::ExcludedSharedLights); ++i)
        Add(prgEntries, pc, node.ArrayResource(VisualSlots::ExcludedSharedLights, i), true);
    if (!node.UInt(VisualSlots::Lit))
        return;
    for (UINT i = 0; i < visual.m_dependents.GetCount(); ++i)
    {
        CMilSlaveResource *pLight = visual.m_dependents[i];
        if (!pLight->IsOfType(TYPE_COMPOSITIONLIGHT))
            continue;
        if (Holds(*pLight->GetMilNode(), Slots::Targets, &visual))
            Add(prgEntries, pc, pLight, false);
        if (Holds(*pLight->GetMilNode(), Slots::Exclusions, &visual))
            Add(prgEntries, pc, pLight, true);
    }
}
}

// 19041's CLightStack::GetDestLightsArray (0x18000FB84) and CHwLightCollectionBuffer::UpdateLightInfo (0x18000FDF4): the
// lights from the root down, each once, none a visual excludes; black ones shine on nothing. A disabled light
// (COcclusionContext's walk) and one whose space is no ancestor's are as none.
bool Lighting::GetLights(const CMilVisual &visual, Lights *pLights)
{
    const CMilVisual *rgpChain[c_cMaxDepth];
    UINT cChain = 0, cEntries = 0;
    for (const CMilVisual *p = &visual; p && cChain < c_cMaxDepth; p = p->m_pParent)
    {
        if (p->m_pNode)
            rgpChain[cChain++] = p;
    }
    Entry rgEntries[c_cMaxEntries];
    while (cChain)
        AddLights(*rgpChain[--cChain], rgEntries, &cEntries);

    memset(pLights, 0, sizeof(*pLights));
    bool fAny = false;
    for (UINT i = 0; i < cEntries; ++i)
    {
        const CMilNode &light = *const_cast<CMilSlaveResource *>(rgEntries[i].pLight)->GetMilNode();
        bool fSkip = rgEntries[i].fExcluded || !light.UInt(Slots::Enabled);
        for (UINT j = 0; j < cEntries && !fSkip; ++j)
            fSkip = rgEntries[j].pLight == rgEntries[i].pLight && (j < i || rgEntries[j].fExcluded);
        if (fSkip)
            continue;
        const UINT kind = GetKind(light);
        CMILMatrix toLight;
        if (kind != Ambient && !(GetSpace(light) && GetToAncestor(visual, GetSpace(light), &toLight)))
            continue;
        fAny = true;
        float color[3], outer[3] = {};
        GetColor(light, Slots::Color, Slots::Intensity, color);
        if (kind == Spot)
            GetColor(light, Slots::OuterColor, Slots::OuterIntensity, outer);
        if (IsBlack(color) && IsBlack(outer))
            continue;
        if (kind == Ambient)
        {
            for (UINT c = 0; c < 3; ++c)
                pLights->ambient[c] += color[c];
            continue;
        }
        if (kind == Spot)
        {
            if (!SpotReaches(light, visual, toLight))
                continue;
            visual.m_fSpotLit = true;
        }
        if (pLights->cLights < ARRAYSIZE(pLights->rgpLights))
            pLights->rgpLights[pLights->cLights++] = &light;
    }
    return fAny;
}

namespace
{
// The visuals of a subtree that a changed spot light reaches now, or that one was drawn in. pToLight: the space of
// pVisual's parent to the light's, or nullptr outside of the light's space.
void NotifyReached(const CMilNode &light, bool fShines, CMilVisual *pVisual, const CMILMatrix *pToLight)
{
    CMILMatrix toLight, offset;
    if (pVisual == GetSpace(light))
    {
        toLight.SetToIdentity();
        pToLight = &toLight;
    }
    else if (pToLight && SUCCEEDED(pVisual->GetTransform3D(&toLight)))
    {
        pVisual->GetOffset3D(&offset);
        toLight.Multiply(offset);
        toLight.Multiply(*pToLight);
        pToLight = &toLight;
    }
    else
    {
        pToLight = nullptr;
    }
    if (pVisual->m_fSpotLit || (fShines && pToLight && !DrawsNothing(*pVisual) && SpotReaches(light, *pVisual, toLight)))
    {
        pVisual->m_fSpotLit = false;        // set again when it is drawn
        pVisual->NotifyOnChanged(NotificationEventArgs::None);
    }
    for (UINT i = 0; i < pVisual->GetChildrenCount(); ++i)
        NotifyReached(light, fShines, static_cast<CMilVisual *>(pVisual->GetChildAt(i)), pToLight);
}

void NotifyReached(const CMilNode &light, CMilVisual *pTarget)
{
    float color[3], outer[3];
    GetColor(light, Slots::Color, Slots::Intensity, color);
    GetColor(light, Slots::OuterColor, Slots::OuterIntensity, outer);
    const bool fShines = light.UInt(Slots::Enabled) && !(IsBlack(color) && IsBlack(outer));
    CMILMatrix toLight;
    const CMilVisual *pSpace = GetSpace(light);
    const bool fInSpace = pSpace && pTarget != pSpace && pTarget->m_pParent &&
                          GetToAncestor(*pTarget->m_pParent, pSpace, &toLight);
    NotifyReached(light, fShines, pTarget, fInSpace ? &toLight : nullptr);
}
}

void Lighting::NotifyVisuals(CMilSlaveResource *pLight)
{
    const CMilNode &node = *pLight->GetMilNode();
    // As 19041's CPreComputeContext does (its walk's light check): XAML moves its reveal lights, which target all of a
    // window, with the mouse.
    if (GetKind(node) == Spot)
    {
        for (UINT i = 0; i < node.ArrayCount(Slots::Targets); ++i)
            NotifyReached(node, static_cast<CMilVisual *>(node.ArrayResource(Slots::Targets, i)));
        for (UINT i = 0; i < pLight->m_dependents.GetCount(); ++i)
        {
            CMilSlaveResource *pDependent = pLight->m_dependents[i];
            if (pDependent->IsOfType(TYPE_VISUAL))
                NotifyReached(node, static_cast<CMilVisual *>(pDependent));
            else
                pDependent->NotifyOnChanged(NotificationEventArgs::None);
        }
        return;
    }
    for (UINT slot = Slots::Targets; slot <= Slots::Exclusions; ++slot)
    {
        for (UINT i = 0; i < node.ArrayCount(slot); ++i)
            node.ArrayResource(slot, i)->NotifyOnChanged(NotificationEventArgs::None);
    }
    for (UINT i = 0; i < pLight->m_dependents.GetCount(); ++i)
        pLight->m_dependents[i]->NotifyOnChanged(NotificationEventArgs::None);
}

bool Lighting::GetToVisual(CDrawingContext *pContext, float (*prgToVisual)[3][3])
{
    CMILMatrix world;
    CContentImage::GetWorld(pContext, &world);
    // Columns x, y, w of the plane's rows, transposed: a visual's (u, v, 1) to a pixel times w.
    const float (&m)[16] = world.m;
    const float a[3][3] = {{m[0], m[4], m[12]}, {m[1], m[5], m[13]}, {m[3], m[7], m[15]}};
    const float determinant = a[0][0] * (a[1][1] * a[2][2] - a[1][2] * a[2][1]) -
                              a[0][1] * (a[1][0] * a[2][2] - a[1][2] * a[2][0]) +
                              a[0][2] * (a[1][0] * a[2][1] - a[1][1] * a[2][0]);
    if (fabsf(determinant) < 1e-12f)
        return false;
    for (UINT i = 0; i < 3; ++i)
    {
        for (UINT j = 0; j < 3; ++j)
        {
            const UINT r0 = (j + 1) % 3, r1 = (j + 2) % 3, c0 = (i + 1) % 3, c1 = (i + 2) % 3;
            (*prgToVisual)[i][j] = (a[r0][c0] * a[r1][c1] - a[r0][c1] * a[r1][c0]) / determinant;
        }
    }
    return true;
}

namespace
{
// PSSceneLight's parameters of a light (19041's LightInfo; GetLightInfo 0x180020340, 0x1801BAA80, 0x1801B95A0).
void SetLight(const CMilVisual &visual, const CMilNode &light, const float (&rgToVisual)[3][3], FilterEffectPass *pPass)
{
    float (&params)[c_cFilterEffectParameters][4] = pPass->params;
    const UINT kind = GetKind(light);
    params[0][0] = static_cast<float>(kind);
    GetColor(light, Slots::Color, Slots::Intensity, reinterpret_cast<float (&)[3]>(params[1]));
    if (kind != Distant)
    {
        for (UINT i = 0; i < 3; ++i)
            params[3][i] = light.Float(Slots::Offset + i);
        // TransformAttenuation (0x1800204B0).
        params[5][0] = Clamp(light.Float(Slots::Attenuation), 0.0f, 25500.0f);
        params[5][1] = Clamp(light.Float(Slots::Attenuation + 1) * 0.01f, 0.0f, 25500.0f);
        params[5][2] = Clamp(light.Float(Slots::Attenuation + 2) * 0.0001f, 0.0f, 25500.0f);
        const float nearest = light.Float(Slots::Cutoff), farthest = light.Float(Slots::Cutoff + 1);
        const float scale = nearest < farthest ? 1.0f / (farthest - nearest) : 0.0f;
        params[5][3] = -nearest * scale;
        params[7][0] = scale;
    }
    if (kind != Point)
    {
        for (UINT i = 0; i < 3; ++i)
            params[4][i] = light.Float(Slots::Direction + i);
        Normalize(params[4]);
    }
    if (kind == Spot)
    {
        GetColor(light, Slots::OuterColor, Slots::OuterIntensity, reinterpret_cast<float (&)[3]>(params[2]));
        params[3][3] = cosf(Clamp(light.Float(Slots::InnerAngle), 0.0f, c_halfPi));
        params[4][3] = cosf(Clamp(light.Float(Slots::OuterAngle), 0.0f, c_halfPi));
    }

    // Where the eye is in the light's space (CalcEyePointOrVector 0x18002054C): at a point if its visual is seen in
    // perspective, else in the direction of z.
    const CMilVisual *pSpace = GetSpace(light);
    CMILMatrix own;
    params[6][2] = 1.0f;
    if (SUCCEEDED(pSpace->GetTransform3D(&own)) && own.Invert())
    {
        const float w = own.m[11];
        const bool fPoint = fabsf(w) > c_epsilon;
        for (UINT i = 0; i < 3; ++i)
            params[6][i] = fPoint ? own.m[8 + i] / w : own.m[8 + i];
        params[6][3] = fPoint ? 1.0f : 0.0f;
        if (!fPoint)
            Normalize(params[6]);
    }

    // The pixel's position in the light's space, times w: x params[8] + y params[9] + params[10].
    CMILMatrix toLight;
    GetToAncestor(visual, pSpace, &toLight);
    const float *m = toLight.m;
    for (UINT i = 0; i < 3; ++i)
    {
        for (UINT c = 0; c < 4; ++c)
            params[8 + i][c] = rgToVisual[0][i] * m[c] + rgToVisual[1][i] * m[4 + c] + rgToVisual[2][i] * m[12 + c];
    }
    // The plane's axes in the light's space, and its normal, which stands on both. BUG FIX: 19041 takes the normal to the
    // device and back with the matrices' 3x3 parts only (CalculateTBNFrameFrom3Vertices 0x180021658, deviceToLight in its
    // vertex shaders); in perspective it then leans the more, the farther the window is from the screen's corner, and a
    // light darkens with the window's place.
    float *pX = params[11], *pY = params[12], *pNormal = params[13];
    for (UINT i = 0; i < 3; ++i)
    {
        pX[i] = m[i];
        pY[i] = m[4 + i];
    }
    Normalize(pX);
    Normalize(pY);
    pNormal[0] = pX[1] * pY[2] - pX[2] * pY[1];
    pNormal[1] = pX[2] * pY[0] - pX[0] * pY[2];
    pNormal[2] = pX[0] * pY[1] - pX[1] * pY[0];
    if (!Normalize(pNormal))
        pNormal[2] = 1.0f;
}
}

// A pass for each light, added up: the first, for the ambient light, has the alpha.
HRESULT Lighting::Draw(const CMilVisual &visual, const Lights &lights, const float (&rgToVisual)[3][3],
                       const SceneAmounts *pScene, const FilterEffectImage *pImage, const FilterEffectOutput &output)
{
    for (UINT i = 0; i <= lights.cLights; ++i)
    {
        FilterEffectPass pass = NewFilterEffectPass(FilterEffectShader::SceneLight, output.image);
        if (pImage)
            SetFilterEffectInput(&pass, 0, *pImage);
        if (i)
        {
            pass.compositeMode = c_compositePlus;
            SetLight(visual, *lights.rgpLights[i - 1], rgToVisual, &pass);
        }
        else
        {
            memcpy(pass.params[1], lights.ambient, sizeof(lights.ambient));
        }
        if (pScene)
        {
            pass.params[0][1] = pImage ? 1.0f : 2.0f;
            pass.params[0][2] = static_cast<float>(pScene->fPhysical);
            memcpy(pass.params[14], pScene, 4 * sizeof(float));
        }
        HRESULT hr = DrawFilterEffectPass(output.pTarget, pass);
        if (FAILED(hr))
            return TraceHR(hr, 44851);
    }
    return S_OK;
}
