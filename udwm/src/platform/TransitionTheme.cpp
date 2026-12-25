#include "TransitionTheme.h"
#include "Platform.h"
#include <string.h>

// PORT10: not in the original (10240 udwm CAnimationEngine reads the same values). docs/CTransitionScheduler.md.

namespace
{
// uxtheme's TA_PROPERTY.
enum
{
    TAP_FLAGS = 0,
    TAP_TRANSFORMCOUNT = 1,
    TAP_STAGGERDELAY = 2,
    TAP_STAGGERDELAYCAP = 3,
};

// uxtheme's TA_TRANSFORM and its kinds (uxtheme.h, Windows 8 and later).
struct TA_TRANSFORM_RAW
{
    DWORD eTransformType;
    DWORD dwTimingFunctionId;
    DWORD dwStartTime;
    DWORD dwDurationTime;
    DWORD eFlags;
};

struct TA_TRANSFORM_2D_RAW
{
    TA_TRANSFORM_RAW header;
    float rX, rY;
    float rInitialX, rInitialY;
    float rOriginX, rOriginY;
};

struct TA_TRANSFORM_OPACITY_RAW
{
    TA_TRANSFORM_RAW header;
    float rOpacity;
    float rInitialOpacity;
};

const DWORD TTFT_CUBIC_BEZIER = 1;

struct TA_CUBIC_BEZIER_RAW
{
    DWORD eTimingFunctionType;
    float rX0, rY0, rX1, rY1;
};

typedef HRESULT(WINAPI *PFN_GetThemeAnimationProperty)(HTHEME hTheme, int iStoryboardId, int iTargetId, int eProperty,
                                                       void *pvProperty, DWORD cbSize, DWORD *pcbSizeOut);
typedef HRESULT(WINAPI *PFN_GetThemeAnimationTransform)(HTHEME hTheme, int iStoryboardId, int iTargetId,
                                                        DWORD dwTransformIndex, void *pTransform, DWORD cbSize,
                                                        DWORD *pcbSizeOut);
typedef HRESULT(WINAPI *PFN_GetThemeTimingFunction)(HTHEME hTheme, int iTimingFunctionId, void *pTimingFunction,
                                                    DWORD cbSize, DWORD *pcbSizeOut);

DWORD GetDword(PFN_GetThemeAnimationProperty pfn, HTHEME hTheme, int iStoryboard, int iTarget, int property)
{
    DWORD value = 0;
    DWORD cb = 0;
    if (FAILED(pfn(hTheme, iStoryboard, iTarget, property, &value, sizeof(value), &cb)))
        return 0;
    return value;
}

HTHEME s_hAnimationsForTests;
HTHEME s_hTimingForTests;

void SetLinear(TransitionTheme::Transform *pTransform)
{
    pTransform->bezier[0] = 0.0f;
    pTransform->bezier[1] = 0.0f;
    pTransform->bezier[2] = 1.0f;
    pTransform->bezier[3] = 1.0f;
}
}

namespace TransitionTheme
{
bool IsSupported()
{
    return PLATFORM_CALL(GetThemeAnimationProperty, PFN_GetThemeAnimationProperty) &&
           PLATFORM_CALL(GetThemeAnimationTransform, PFN_GetThemeAnimationTransform) &&
           PLATFORM_CALL(GetThemeTimingFunction, PFN_GetThemeTimingFunction);
}

HTHEME OpenAnimations()
{
    if (!IsSupported())
        return nullptr;
    return s_hAnimationsForTests ? s_hAnimationsForTests : OpenThemeData(nullptr, L"Animations");
}

HTHEME OpenTimingFunctions()
{
    if (!IsSupported())
        return nullptr;
    return s_hAnimationsForTests ? s_hTimingForTests : OpenThemeData(nullptr, L"TimingFunction");
}

void Close(HTHEME hTheme)
{
    if (hTheme && !s_hAnimationsForTests)
        CloseThemeData(hTheme);
}

void SetThemeForTests(HTHEME hAnimations, HTHEME hTiming)
{
    s_hAnimationsForTests = hAnimations;
    s_hTimingForTests = hTiming;
}

bool GetGroup(HTHEME hAnimations, HTHEME hTiming, int iStoryboard, int iTarget, Group *pGroup)
{
    memset(pGroup, 0, sizeof(*pGroup));
    PFN_GetThemeAnimationProperty pfnProperty =
        PLATFORM_CALL(GetThemeAnimationProperty, PFN_GetThemeAnimationProperty);
    PFN_GetThemeAnimationTransform pfnTransform =
        PLATFORM_CALL(GetThemeAnimationTransform, PFN_GetThemeAnimationTransform);
    PFN_GetThemeTimingFunction pfnTiming = PLATFORM_CALL(GetThemeTimingFunction, PFN_GetThemeTimingFunction);
    if (!hAnimations || !pfnProperty || !pfnTransform || !pfnTiming)
        return false;

    DWORD cTransforms = 0;
    DWORD cb = 0;
    if (FAILED(pfnProperty(hAnimations, iStoryboard, iTarget, TAP_TRANSFORMCOUNT, &cTransforms, sizeof(cTransforms),
                           &cb)) || !cTransforms)
        return false;
    pGroup->flags = GetDword(pfnProperty, hAnimations, iStoryboard, iTarget, TAP_FLAGS);
    pGroup->staggerMs = GetDword(pfnProperty, hAnimations, iStoryboard, iTarget, TAP_STAGGERDELAY);
    pGroup->staggerCapMs = GetDword(pfnProperty, hAnimations, iStoryboard, iTarget, TAP_STAGGERDELAYCAP);

    for (DWORD i = 0; i < cTransforms && pGroup->cTransforms < c_cMaxTransforms; i++)
    {
        // The largest kind is 56 bytes (10240's 258 and 260).
        union
        {
            TA_TRANSFORM_RAW header;
            TA_TRANSFORM_2D_RAW transform2D;
            TA_TRANSFORM_OPACITY_RAW opacity;
            BYTE bytes[64];
        } raw;
        memset(&raw, 0, sizeof(raw));
        if (FAILED(pfnTransform(hAnimations, iStoryboard, iTarget, i, &raw, sizeof(raw), &cb)))
            continue;
        Transform *pTransform = &pGroup->transforms[pGroup->cTransforms++];
        pTransform->type = raw.header.eTransformType;
        pTransform->flags = raw.header.eFlags;
        pTransform->startMs = raw.header.dwStartTime;
        pTransform->durationMs = raw.header.dwDurationTime;
        switch (raw.header.eTransformType)
        {
        case TransformTranslate:
        case TransformScale:
            pTransform->x = raw.transform2D.rX;
            pTransform->y = raw.transform2D.rY;
            pTransform->initialX = raw.transform2D.rInitialX;
            pTransform->initialY = raw.transform2D.rInitialY;
            pTransform->originX = raw.transform2D.rOriginX;
            pTransform->originY = raw.transform2D.rOriginY;
            break;
        case TransformOpacity:
            pTransform->x = raw.opacity.rOpacity;
            pTransform->initialX = raw.opacity.rInitialOpacity;
            break;
        default:
            break;
        }

        TA_CUBIC_BEZIER_RAW bezier;
        memset(&bezier, 0, sizeof(bezier));
        if (hTiming && SUCCEEDED(pfnTiming(hTiming, (int)raw.header.dwTimingFunctionId, &bezier, sizeof(bezier), &cb)) &&
            bezier.eTimingFunctionType == TTFT_CUBIC_BEZIER)
        {
            pTransform->bezier[0] = bezier.rX0;
            pTransform->bezier[1] = bezier.rY0;
            pTransform->bezier[2] = bezier.rX1;
            pTransform->bezier[3] = bezier.rY1;
        }
        else
        {
            SetLinear(pTransform);
        }
    }
    return pGroup->cTransforms != 0;
}
}
