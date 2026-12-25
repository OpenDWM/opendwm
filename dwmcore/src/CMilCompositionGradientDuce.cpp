// docs/CMilCompositionGradientDuce.md (OpenDWM)

#include "CMilCompositionGradientDuce.h"
#include "CDrawingContext.h"
#include "CMILMatrix.h"
#include "CMilTransformDuce.h"
#include "ContentImage.h"
#include "Instrumentation.h"
#include "WPF.h"

#include <math.h>
#include <string.h>

namespace
{
// Windows.UI.Composition's CompositionColorSpace.
enum ColorSpaces { SpaceAuto, SpaceHsl, SpaceRgb, SpaceHslLinear, SpaceRgbLinear };

const UINT c_cHslSteps = 16;                    // straight segments that stand for one between two stops of an HSL space
const UINT c_cMaxEntries = c_cFilterEffectTableEntries / 2;

struct Stop
{
    float offset;
    float color[4];
};

float ToLinear(float c)
{
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

void ToHsl(const float *rgb, float (&hsl)[3])
{
    const float hi = rgb[0] > rgb[1] ? (rgb[0] > rgb[2] ? rgb[0] : rgb[2]) : (rgb[1] > rgb[2] ? rgb[1] : rgb[2]);
    const float lo = rgb[0] < rgb[1] ? (rgb[0] < rgb[2] ? rgb[0] : rgb[2]) : (rgb[1] < rgb[2] ? rgb[1] : rgb[2]);
    const float d = hi - lo;
    hsl[0] = hsl[1] = 0.0f;
    hsl[2] = (hi + lo) * 0.5f;
    if (!(d > 0.0f))
        return;
    hsl[1] = d / (1.0f - fabsf(2.0f * hsl[2] - 1.0f));
    if (hi == rgb[0])
        hsl[0] = (rgb[1] - rgb[2]) / d + (rgb[1] < rgb[2] ? 6.0f : 0.0f);
    else if (hi == rgb[1])
        hsl[0] = (rgb[2] - rgb[0]) / d + 2.0f;
    else
        hsl[0] = (rgb[0] - rgb[1]) / d + 4.0f;
}

void FromHsl(const float (&hsl)[3], float *rgb)
{
    const float c = (1.0f - fabsf(2.0f * hsl[2] - 1.0f)) * hsl[1];
    for (UINT i = 0; i < 3; ++i)
    {
        // Each channel is a trapezoid of the hue, a third of the circle apart.
        float h = hsl[0] + (i == 0 ? 0.0f : (i == 1 ? 4.0f : 2.0f));
        h -= 6.0f * floorf(h / 6.0f);
        const float k = fabsf(h - 3.0f) - 1.0f;
        rgb[i] = hsl[2] + c * ((k < 0.0f ? 0.0f : (k > 1.0f ? 1.0f : k)) - 0.5f);
    }
}

void AddEntry(float (*pTable)[4], UINT *pcEntries, float offset, const float (&color)[4])
{
    if (*pcEntries == c_cMaxEntries)
        return;
    pTable[*pcEntries * 2][0] = offset;
    memcpy(pTable[*pcEntries * 2 + 1], color, sizeof(color));
    ++*pcEntries;
}

// The stops in the order of their offsets (equal ones keep theirs), as the shader's table takes them.
UINT GetEntries(const CMilNode &node, UINT space, float (*pTable)[4])
{
    namespace Slots = MilNodeSlots;
    const UINT cStops = node.ArrayCount(Slots::Gradient::Stops);
    const bool fHsl = space == SpaceHsl || space == SpaceHslLinear;
    const bool fLinear = space == SpaceHslLinear || space == SpaceRgbLinear;
    UINT cEntries = 0;
    Stop previous = {};
    float rLast = -1.0f;
    UINT iLast = 0;
    for (UINT n = 0; n < cStops && n < c_cMaxEntries; ++n)
    {
        // The next one after (rLast, iLast).
        const CMilNode *pNext = nullptr;
        float rNext = 0.0f;
        UINT iNext = 0;
        for (UINT i = 0; i < cStops; ++i)
        {
            const CMilNode *pStop = node.ArrayResource(Slots::Gradient::Stops, i)->GetMilNode();
            const float r = pStop->Float(Slots::GradientStop::Offset);
            const float offset = r > 0.0f ? (r < 1.0f ? r : 1.0f) : 0.0f;
            if ((n && (offset < rLast || (offset == rLast && i <= iLast))) || (pNext && offset >= rNext))
                continue;
            pNext = pStop;
            rNext = offset;
            iNext = i;
        }
        if (!pNext)
            break;
        rLast = rNext;
        iLast = iNext;

        Stop stop = {rNext, {}};
        memcpy(stop.color, pNext->Floats(Slots::GradientStop::Color), sizeof(stop.color));
        if (fLinear)
        {
            for (UINT i = 0; i < 3; ++i)
                stop.color[i] = ToLinear(stop.color[i]);
        }
        if (fHsl && n && stop.offset > previous.offset)
        {
            // Around the hue circle's shorter side.
            float from[3], to[3];
            ToHsl(previous.color, from);
            ToHsl(stop.color, to);
            if (!(from[1] > 0.0f))
                from[0] = to[0];
            if (!(to[1] > 0.0f))
                to[0] = from[0];
            const float d = to[0] - from[0];
            to[0] += d > 3.0f ? -6.0f : (d < -3.0f ? 6.0f : 0.0f);
            for (UINT k = 1; k < c_cHslSteps; ++k)
            {
                const float t = static_cast<float>(k) / c_cHslSteps;
                const float hsl[3] = {from[0] + (to[0] - from[0]) * t, from[1] + (to[1] - from[1]) * t,
                                      from[2] + (to[2] - from[2]) * t};
                float color[4];
                FromHsl(hsl, color);
                color[3] = previous.color[3] + (stop.color[3] - previous.color[3]) * t;
                AddEntry(pTable, &cEntries, previous.offset + (stop.offset - previous.offset) * t, color);
            }
        }
        AddEntry(pTable, &cEntries, stop.offset, stop.color);
        previous = stop;
    }
    return cEntries;
}
}

// 19041's CGradientBrush::GetBrushParameters: with the relative mapping (1) the points are fractions of the area.
HRESULT CMilCompositionGradientDuce::DrawInto(CContentImage *pImage, const CMILMatrix &world, float width,
                                        float height) const
{
    namespace Slots = MilNodeSlots::Gradient;
    if (!m_node.ArrayCount(Slots::Stops))
        return S_OK;

    CMILMatrix toGradient;
    GetTransformMatrix(static_cast<CMilTransformDuce *>(m_node.Reference(Slots::Transform)), width, height, &toGradient);
    toGradient.SetToMultiplyResult(toGradient, world);
    if (!toGradient.Invert())
        return S_OK;
    float (*pTable)[4] =
        static_cast<float(*)[4]>(WPF::g_pProcessHeap->AllocClear(c_cFilterEffectTableEntries * sizeof(pTable[0])));
    if (!pTable)
        return TraceHR(E_OUTOFMEMORY, 44720);

    const UINT space = m_node.UInt(Slots::InterpolationSpace);
    const bool fRadial = m_node.GetSchema().type == TYPE_COMPOSITIONRADIALGRADIENT;
    const bool fRelative = m_node.UInt(Slots::MappingMode) == 1;
    const float sx = fRelative ? width : 1.0f, sy = fRelative ? height : 1.0f;
    const float *p = m_node.Floats(0);
    FilterEffectPass pass = pImage->NewPass(FilterEffectShader::Gradient);
    const float rgParams[5][4] = {
        {toGradient.m[0], toGradient.m[4], toGradient.m[12], 0.0f},
        {toGradient.m[1], toGradient.m[5], toGradient.m[13], 0.0f},
        {p[0] * sx, p[1] * sy, p[2] * sx, p[3] * sy},       // start and end, or center and radius
        {fRadial ? p[Slots::OriginOffset] * sx : 0.0f, fRadial ? p[Slots::OriginOffset + 1] * sy : 0.0f,
         fRadial ? 1.0f : 0.0f, static_cast<float>(m_node.UInt(Slots::ExtendMode))},
        {static_cast<float>(GetEntries(m_node, space, pTable)),
         space == SpaceHslLinear || space == SpaceRgbLinear ? 1.0f : 0.0f, 0.0f, 0.0f}};
    memcpy(pass.params, rgParams, sizeof(rgParams));
    pass.pTable = pTable;
    HRESULT hr = pImage->Draw(pass);
    WPF::g_pProcessHeap->Free(pTable);
    return TraceHR(hr, 44721);
}

HRESULT CMilCompositionGradientDuce::Draw(CDrawingContext *pContext, float width, float height) const
{
    const float rOpacity = pContext->GetContentOpacity();
    const CMilRectF rcVisual(0.0f, 0.0f, width, height);
    HRESULT hr = S_OK;
    RECT rc;
    if (!(width > 0.0f) || !(height > 0.0f) || !(rOpacity > 0.0f) || !m_node.ArrayCount(MilNodeSlots::Gradient::Stops))
        return S_OK;
    if (pContext->IsBounding())
        return FillBounds(pContext, rcVisual);
    if (!CContentImage::GetShownRect(pContext, rcVisual, &rc))
        return S_OK;
    CContentImage image(pContext);
    CMILMatrix world;
    CContentImage::GetWorld(pContext, &world);
    IFC(image.Create(rc), 44722);
    IFC(DrawInto(&image, world, width, height), 44723);
    IFC(CContentImage::ShowWithin(pContext, image.Get(), rcVisual, rOpacity), 44724);
Cleanup:
    return hr;
}
