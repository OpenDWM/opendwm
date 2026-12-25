// docs/ProjectedShadow.md (OpenDWM)

#include "ProjectedShadow.h"
#include "CComposition.h"
#include "CDrawingContext.h"
#include "CMilCompositionBrushDuce.h"
#include "CMilGeometryDuce.h"
#include "CMilVisual.h"
#include "ContentImage.h"
#include "DropShadow.h"
#include "Instrumentation.h"
#include "Matrix3D.h"

#include <math.h>
#include <string.h>

namespace Scene = MilNodeSlots::ShadowScene;
namespace Caster = MilNodeSlots::ShadowCaster;
namespace Receiver = MilNodeSlots::ShadowReceiver;

namespace
{
const UINT c_cMaxCasters = 5;               // CProjectedShadowScene::PrepareShadows'
const float c_epsilon = 1.1920929e-6f;
const float c_minExtent = 0.5f;             // UpdateCasterEntry's and UpdateReceiverEntry's

struct Shadow
{
    CMILMatrix toReceiver;                  // the caster's plane to its shadow on the receiver's
    CMilRectF rcCaster;                     // what its clips leave of the caster
    D3DCOLORVALUE color;
    float rBlur;
    const CMilVisual *pCaster;
    const CMilCompositionBrushDuce *pMask;
};

const CMilNode &GetNode(const CMilSlaveResource *pResource)
{
    return *const_cast<CMilSlaveResource *>(pResource)->GetMilNode();
}

const CMilVisual *GetRoot(const CMilVisual *pVisual)
{
    while (pVisual->m_pParent)
        pVisual = pVisual->m_pParent;
    return pVisual;
}

void GetToRoot(const CMilVisual &visual, CMILMatrix *pMatrix)
{
    pMatrix->SetToIdentity();
    for (const CMilVisual *p = &visual; p; p = p->m_pParent)
    {
        CMILMatrix local, offset;
        if (FAILED(p->GetTransform3D(&local)))
            local.SetToIdentity();
        p->GetOffset3D(&offset);
        local.Multiply(offset);
        pMatrix->Multiply(local);
    }
}

bool GetTransform(const CMilVisual &from, const CMilVisual &to, CMILMatrix *pMatrix)
{
    CMILMatrix inverse;
    GetToRoot(from, pMatrix);
    GetToRoot(to, &inverse);
    if (!inverse.Invert())
        return false;
    pMatrix->Multiply(inverse);
    return true;
}

// ComputeEffectiveAlpha (0x180011B44).
float GetEffectiveAlpha(const CMilVisual &visual)
{
    double rAlpha = 1.0;
    for (const CMilVisual *p = &visual; p; p = p->m_pParent)
        rAlpha *= p->GetRenderOpacity();
    return static_cast<float>(rAlpha);
}

bool ClipTo(const CMilVisual &visual, CMilRectF *prc)
{
    CMilRectF rcClip;
    visual.PrepareClipForLayout();
    return !visual.m_pClip || FAILED(visual.m_pClip->GetBoundsSafe(&rcClip)) || prc->Intersect(rcClip);
}

// CalculateCasterBounds (0x180010C50): the visual's rectangle within its clip's bounds and, when an ancestor clip visual is
// set, those of the visuals above it, as long as they are upright to it.
bool GetCasterRect(const CMilNode &caster, const CMilVisual &visual, CMilRectF *prc)
{
    *prc = CMilRectF(0.0f, 0.0f, visual.m_layout.layoutWidth, visual.m_layout.layoutHeight);
    if (!ClipTo(visual, prc))
        return false;
    for (const CMilVisual *p = visual.m_pParent; p && caster.Reference(Caster::AncestorClip); p = p->m_pParent)
    {
        CMILMatrix toAncestor;
        if (!GetTransform(visual, *p, &toAncestor) || Matrix3D::IsProjective(toAncestor) || toAncestor.m[1] != 0.0f ||
            toAncestor.m[4] != 0.0f || !(toAncestor.m[0] > 0.0f) || !(toAncestor.m[5] > 0.0f))
            break;
        const float x = toAncestor.m[12], y = toAncestor.m[13], sx = toAncestor.m[0], sy = toAncestor.m[5];
        CMilRectF rc(prc->left * sx + x, prc->top * sy + y, prc->right * sx + x, prc->bottom * sy + y);
        if (!ClipTo(*p, &rc))
            return false;
        *prc = CMilRectF((rc.left - x) / sx, (rc.top - y) / sy, (rc.right - x) / sx, (rc.bottom - y) / sy);
    }
    return prc->right - prc->left >= c_minExtent && prc->bottom - prc->top >= c_minExtent;
}

// ShadowHelpers::GetLightPosition (0x18000BAFC): the light in the receiver's space, a point (w 1) or for a distant light a
// direction to it (w 0). False: the light shines on nothing, or the receiver shows the side it does not light
// (IsShadowInFrontOfReceiver 0x18000A620).
bool GetLight(const CMilNode &light, const CMilVisual &receiver, const CMilVisual *pRoot, float (&rgLight)[4])
{
    namespace Light = MilNodeSlots::Light;
    if (light.GetSchema().type == TYPE_COMPOSITIONAMBIENTLIGHT)
        return false;
    const auto *pSpace = static_cast<const CMilVisual *>(light.Reference(Light::CoordinateSpace));
    CMILMatrix toReceiver;
    if (!pSpace || GetRoot(pSpace) != pRoot || !GetTransform(*pSpace, receiver, &toReceiver))
        return false;
    const float (&m)[16] = toReceiver.m;
    const bool fPoint = light.GetSchema().type != TYPE_COMPOSITIONDISTANTLIGHT;
    const float *p = light.Floats(fPoint ? Light::Offset : Light::Direction);
    const float sign = fPoint ? 1.0f : -1.0f;
    for (UINT i = 0; i < 3; ++i)
        rgLight[i] = sign * (p[0] * m[i] + p[1] * m[4 + i] + p[2] * m[8 + i]) + (fPoint ? m[12 + i] : 0.0f);
    rgLight[3] = fPoint ? 1.0f : 0.0f;
    if (fPoint)
    {
        const float w = p[0] * m[3] + p[1] * m[7] + p[2] * m[11] + m[15];
        if (fabsf(w) < c_epsilon)
            return false;
        for (UINT i = 0; i < 3; ++i)
            rgLight[i] /= w;
    }
    return fabsf(rgLight[2]) >= c_epsilon && rgLight[2] * m[10] > 0.0f;
}

// CalculateOpacity (0x18000C1F8) and CalculateBlurRadius (0x18000C4E4) for a caster z over the receiver.
float GetOpacity(const CMilNode &scene, float z)
{
    const float falloff = scene.Float(Scene::OpacityFalloff), most = scene.Float(Scene::MaxOpacity);
    if (!(falloff > 0.0f))
        return most;
    const float value = 1.0f - z / falloff, least = scene.Float(Scene::MinOpacity);
    const float opacity = value > least ? value : least;
    return opacity < most ? opacity : most;
}

float GetBlurRadius(const CMilNode &scene, float z)
{
    const float value = z * scene.Float(Scene::BlurMultiplier), least = scene.Float(Scene::MinBlur);
    const float radius = value > least ? value : least;
    return radius < scene.Float(Scene::MaxBlur) ? radius : scene.Float(Scene::MaxBlur);
}

// PrepareShadows (0x18000A740): the shadows on the receiver, in drawing order. A caster must be between the light and the
// receiver: decided by its middle (19041 compares the two planes where they overlap, seen from the light).
UINT GetShadows(const CMilNode &scene, const CMilVisual &receiver, Shadow (&rgShadows)[c_cMaxCasters])
{
    UINT cShadows = 0;
    float light[4];
    const CMilVisual *pRoot = GetRoot(&receiver);
    const CMilSlaveResource *pLight = scene.Reference(Scene::Light);
    if (!pLight || !(receiver.m_layout.layoutWidth >= c_minExtent) || !(receiver.m_layout.layoutHeight >= c_minExtent) ||
        !GetLight(GetNode(pLight), receiver, pRoot, light))
        return 0;
    for (UINT i = 0; i < scene.ArrayCount(Scene::Casters) && i < c_cMaxCasters; ++i)
    {
        Shadow &shadow = rgShadows[cShadows];
        const CMilNode &caster = GetNode(scene.ArrayResource(Scene::Casters, i));
        const auto *pVisual = static_cast<const CMilVisual *>(caster.Reference(Caster::Visual));
        CMILMatrix toReceiver;
        if (!pVisual || pVisual == &receiver || GetRoot(pVisual) != pRoot ||
            !GetCasterRect(caster, *pVisual, &shadow.rcCaster) || !GetTransform(*pVisual, receiver, &toReceiver))
            continue;
        shadow.pCaster = pVisual;
        shadow.pMask = static_cast<const CMilCompositionBrushDuce *>(caster.Reference(Caster::Mask));
        const auto *pBrush = static_cast<const CMilCompositionBrushDuce *>(caster.Reference(Caster::Brush));
        shadow.color = {0.0f, 0.0f, 0.0f, 1.0f};
        if (pBrush && !pBrush->TryGetSolidColor(&shadow.color))
            shadow.color = {0.0f, 0.0f, 0.0f, 1.0f};

        const float (&m)[16] = toReceiver.m;
        const float x = pVisual->m_layout.layoutWidth * 0.5f, y = pVisual->m_layout.layoutHeight * 0.5f;
        const float w = x * m[3] + y * m[7] + m[15];
        const float zMiddle = (x * m[2] + y * m[6] + m[14]) / w;
        if (!(w > 0.0f) || !(zMiddle * light[2] > 0.0f) || (light[3] != 0.0f && !(fabsf(zMiddle) < fabsf(light[2]))))
            continue;
        shadow.rBlur = GetBlurRadius(scene, m[14]);
        shadow.color.a *= GetOpacity(scene, m[14]) * GetEffectiveAlpha(*pVisual);
        if (!(shadow.color.a >= c_epsilon))
            continue;

        // GetProjectionMatrix (0x18000AF50) for the plane z = 0, times the light's z: from the light on through a point.
        // Its w is positive where the light is on the side of z.
        const float s = light[2] > 0.0f ? 1.0f : -1.0f;
        CMILMatrix projection;
        projection.SetToIdentity();
        projection.m[0] = projection.m[5] = projection.m[15] = s * light[2];
        projection.m[8] = -s * light[0];
        projection.m[9] = -s * light[1];
        projection.m[10] = 0.0f;
        projection.m[11] = -s * light[3];
        toReceiver.Multiply(projection);
        shadow.toReceiver = toReceiver;
        ++cShadows;
    }
    return cShadows;
}

// CProjectedShadowReceiver's drawing: the shadows within the receiver's size, and through its mask.
HRESULT DrawScene(CDrawingContext *pContext, const CMilNode &scene, const CMilNode &receiver, const CMilVisual &visual)
{
    HRESULT hr = S_OK;
    Shadow rgShadows[c_cMaxCasters];
    const float width = visual.m_layout.layoutWidth, height = visual.m_layout.layoutHeight;
    const auto *pMask = static_cast<const CMilCompositionBrushDuce *>(receiver.Reference(Receiver::Mask));
    const CMilRectF rcVisual(0.0f, 0.0f, width, height);
    CContentImage shadows(pContext), mask(pContext);
    RECT rc;
    const UINT cShadows = GetShadows(scene, visual, rgShadows);
    if (!cShadows || !CContentImage::GetShownRect(pContext, rcVisual, &rc))
        return S_OK;

    IFC(shadows.Create(rc), 44904);
    IFC(shadows.Begin(), 44905);
    for (UINT i = 0; i < cShadows && SUCCEEDED(hr); ++i)
    {
        const Shadow &shadow = rgShadows[i];
        hr = pContext->PushTransform3D(&shadow.toReceiver);
        if (FAILED(hr))
            break;
        hr = DropShadow::DrawShape(pContext, shadow.pCaster->m_layout.layoutWidth, shadow.pCaster->m_layout.layoutHeight,
                                   shadow.rcCaster, shadow.pCaster->m_pClip, shadow.pMask, shadow.rBlur, shadow.color, 1.0f);
        pContext->PopTransform();
    }
    shadows.End();
    IFC(hr, 44906);
    if (pMask)
    {
        IFC(mask.Create(rc), 44907);
        IFC(mask.Begin(), 44908);
        hr = pMask->Draw(pContext, width, height);
        mask.End();
        IFC(hr, 44909);
        IFC(shadows.MultiplyByAlpha(mask.Get()), 44910);
    }
    IFC(CContentImage::ShowWithin(pContext, shadows.Get(), rcVisual, pContext->GetContentOpacity()), 44911);
Cleanup:
    return hr;
}
}

bool ProjectedShadow::IsReceiver(const CMilVisual &visual)
{
    return visual.m_pNode && visual.m_pNode->UInt(MilNodeSlots::Visual::Receives);
}

// 19041's CVisual::RenderProjectedShadows (0x180009FA8): the last scene first.
HRESULT ProjectedShadow::Draw(CDrawingContext *pContext, const CMilVisual &visual, DrawOrder order)
{
    if (!IsReceiver(visual) || pContext->IsBounding())
        return S_OK;
    for (UINT i = 0; i < visual.m_dependents.GetCount(); ++i)
    {
        CMilSlaveResource *pReceiver = visual.m_dependents[i];
        if (!pReceiver->IsOfType(TYPE_SHADOWRECEIVER))
            continue;
        const CMilNode &receiver = GetNode(pReceiver);
        if (receiver.Reference(Receiver::Visual) != &visual || receiver.UInt(Receiver::DrawOrder) != static_cast<UINT>(order))
            continue;
        for (UINT j = static_cast<UINT>(pReceiver->m_dependents.GetCount()); j--;)
        {
            CMilSlaveResource *pScene = pReceiver->m_dependents[j];
            if (!pScene->IsOfType(TYPE_SHADOWSCENE))
                continue;
            HRESULT hr = DrawScene(pContext, GetNode(pScene), receiver, visual);
            if (FAILED(hr))
                return TraceHR(hr, 44912);
        }
    }
    return S_OK;
}

CMilProjectedShadowSceneDuce::CMilProjectedShadowSceneDuce(CComposition *pComposition, const MilNodeSchema *pSchema)
    : CMilNodeDuce(pSchema), m_pComposition(pComposition), m_pNext(pComposition->m_pShadowScenes), m_state(0),
      m_fChanged(true)
{
    pComposition->m_pShadowScenes = this;
}

CMilProjectedShadowSceneDuce::~CMilProjectedShadowSceneDuce()
{
    CMilProjectedShadowSceneDuce **pp = &m_pComposition->m_pShadowScenes;
    while (*pp && *pp != this)
        pp = &(*pp)->m_pNext;
    if (*pp)
        *pp = m_pNext;
}

BOOL CMilProjectedShadowSceneDuce::OnChanged(NotificationEventArgs::Flags)
{
    m_fChanged = true;
    return TRUE;
}

void CMilProjectedShadowSceneDuce::UpdateAll(CComposition *pComposition)
{
    for (CMilProjectedShadowSceneDuce *p = pComposition->m_pShadowScenes; p; p = p->m_pNext)
        p->Update();
}

// 19041 asks for all receivers' redraw too (CProjectedShadowScene::RequestRedrawAll), from its walk of the tree.
void CMilProjectedShadowSceneDuce::Update()
{
    UINT64 state = 14695981039346656037ull;     // FNV-1a
    for (UINT i = 0; i < m_node.ArrayCount(Scene::Receivers); ++i)
    {
        const auto *pVisual =
            static_cast<const CMilVisual *>(GetNode(m_node.ArrayResource(Scene::Receivers, i)).Reference(Receiver::Visual));
        Shadow rgShadows[c_cMaxCasters];
        const UINT cShadows = pVisual ? GetShadows(m_node, *pVisual, rgShadows) : 0;
        state = (state ^ cShadows) * 1099511628211ull;
        for (UINT j = 0; j < cShadows; ++j)
        {
            const float rgValues[] = {rgShadows[j].rcCaster.left, rgShadows[j].rcCaster.top, rgShadows[j].rcCaster.right,
                                      rgShadows[j].rcCaster.bottom, rgShadows[j].color.r, rgShadows[j].color.g,
                                      rgShadows[j].color.b, rgShadows[j].color.a, rgShadows[j].rBlur};
            UINT rgBits[16 + ARRAYSIZE(rgValues)];
            memcpy(rgBits, rgShadows[j].toReceiver.m, 16 * sizeof(float));
            memcpy(rgBits + 16, rgValues, sizeof(rgValues));
            for (UINT bits : rgBits)
                state = (state ^ bits) * 1099511628211ull;
        }
    }
    if (state == m_state && !m_fChanged)
        return;
    for (UINT i = 0; i < m_node.ArrayCount(Scene::Receivers); ++i)
    {
        CMilSlaveResource *pVisual = GetNode(m_node.ArrayResource(Scene::Receivers, i)).Reference(Receiver::Visual);
        if (pVisual)
            CMilVisual::PropagateFlags(static_cast<CMilVisual *>(pVisual), TRUE, TRUE, FALSE);
    }
    m_state = state;
    m_fChanged = false;
}
