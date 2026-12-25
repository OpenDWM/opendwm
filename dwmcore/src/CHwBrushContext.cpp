// docs/CHwBrushContext.md

#include "CHwBrushContext.h"
#include "CHwTexturedColorSource.h"
#include "CMILBrushBitmap.h"

// The context state (layer 9) by offset: see CHwBrushContext.h.
static const BYTE *ContextStateBytes(const CContextState *pState)
{
    return reinterpret_cast<const BYTE *>(pState);
}

static const BYTE *RenderOptionsBytes(const CContextState *pState)
{
    return *reinterpret_cast<const BYTE *const *>(ContextStateBytes(pState) + 0x160);
}

bool CHwBrushContext::UsesWorldSpace() const
{
    return ContextStateBytes(m_pContextState)[0x141] || ContextStateBytes(m_pContextState)[0x140];
}

MilBitmapInterpolationMode::Enum CHwBrushContext::GetInterpolationMode() const
{
    return *reinterpret_cast<const MilBitmapInterpolationMode::Enum *>(RenderOptionsBytes(m_pContextState) + 0x54);
}

bool CHwBrushContext::GetPrefilterEnable() const
{
    return RenderOptionsBytes(m_pContextState)[0x58] != 0;
}

float CHwBrushContext::GetPrefilterThreshold() const
{
    return *reinterpret_cast<const float *>(RenderOptionsBytes(m_pContextState) + 0x5C);
}

// 0x7FF4E0BFB1C CHwBrushContext::GetRealizationBoundsAndTransforms
// For a bitmap brush: its bitmap-to-sample transform, and the bitmap-to-X-space transform (world space when the
// context draws in world space, else the sample space).
void CHwBrushContext::GetRealizationBoundsAndTransforms(
    CMILBrushBitmap *pBrush, CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> &matBitmapToSample,
    BitmapToXSpaceTransform &matBitmapToXSpace,
    CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds) const
{
    pBrush->GetBitmapToSampleSpaceTransform(
        *m_pmatWorldToSampleSpace,
        reinterpret_cast<CMatrix<CoordinateSpace::RealizationSampling, CoordinateSpace::DeviceHPC> &>(matBitmapToSample));
    if (UsesWorldSpace())
        pBrush->GetBitmapToWorldSpaceTransform(
            reinterpret_cast<CMatrix<CoordinateSpace::RealizationSampling, CoordinateSpace::BaseSampling> &>(
                matBitmapToXSpace.matBitmapSpaceToXSpace));
    else
        memcpy(&matBitmapToXSpace, &matBitmapToSample, sizeof(CBaseMatrix));
    rcBounds.Set(m_rcSamplingBoundsWorld, &matBitmapToXSpace);
}

// 0x7FF4E15B890 CHwBrushContext::GetRealizationBoundsAndTransforms
// For a bitmap given with its bitmap-to-world transform (the alpha-mask effect).
void CHwBrushContext::GetRealizationBoundsAndTransforms(
    const CMatrix<CoordinateSpace::RealizationSampling, CoordinateSpace::BaseSampling> &matBitmapToWorld,
    CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> &matBitmapToSample,
    BitmapToXSpaceTransform &matBitmapToXSpace,
    CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds) const
{
    matBitmapToSample.SetToMultiplyResult(matBitmapToWorld, *m_pmatWorldToSampleSpace);
    const CBaseMatrix *pSource = &matBitmapToSample;
    if (UsesWorldSpace())
        pSource = &matBitmapToWorld;
    memcpy(&matBitmapToXSpace, pSource, sizeof(CBaseMatrix));
    rcBounds.Set(m_rcSamplingBoundsWorld, &matBitmapToXSpace);
}
