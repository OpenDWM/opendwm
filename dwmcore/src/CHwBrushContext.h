#pragma once

// docs/CHwBrushContext.md: what a HW brush needs to know about the primitive it is realized for: the context state
// (transforms and render options), the world-to-sample transform, the target's format, alpha, colour space and
// display, and the sampling bounds. Built by the render target's draw code (layer 9) and passed by reference.

#include "CBaseMatrix.h"
#include "CDelayComputedBounds.h"
#include "DisplayId.h"
#include "MilImaging.h"
#include "milcore.h"

struct CContextState;
class CMILBrushBitmap;
struct BitmapToXSpaceTransform;
struct D2DVector2;

class CHwBrushContext
{
public:
    void GetRealizationBoundsAndTransforms(CMILBrushBitmap *pBrush,
                                           CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> &matBitmapToSample,
                                           BitmapToXSpaceTransform &matBitmapToXSpace,
                                           CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds) const;
    void GetRealizationBoundsAndTransforms(
        const CMatrix<CoordinateSpace::RealizationSampling, CoordinateSpace::BaseSampling> &matBitmapToWorld,
        CMultiOutSpaceMatrix<CoordinateSpace::RealizationSampling> &matBitmapToSample,
        BitmapToXSpaceTransform &matBitmapToXSpace,
        CDelayComputedBounds<CoordinateSpace::RealizationSampling> &rcBounds) const;

    // The context state's fields the brushes read. CContextState is a layer-9 class, so they are read by offset
    // (docs/CContextState.md): the world-space flags at +0x140/+0x141 and the render options at +0x160 (the
    // interpolation mode at +0x54, the prefilter flag at +0x58 and its threshold at +0x5C).
    bool UsesWorldSpace() const;
    MilBitmapInterpolationMode::Enum GetInterpolationMode() const;
    bool GetPrefilterEnable() const;
    float GetPrefilterThreshold() const;

    const CContextState *GetContextState() const { return m_pContextState; }
    DXGI_FORMAT GetFormat() const { return m_fmtTarget; }
    bool GetRenderTargetHasAlpha() const { return m_fTargetHasAlpha; }
    ColorSpace GetColorSpace() const { return m_targetColorSpace; }
    DisplayId GetDisplayId() const { return m_displayId; }
    int GetCanFallback() const { return m_iCanFallback; }
    const D2DVector2 *GetSuperSampleStep() const { return m_pvecSuperSampleStep; }

public:
    const CContextState *m_pContextState;                                               // +0x00
    const CMatrix<CoordinateSpace::BaseSampling, CoordinateSpace::DeviceHPC> *m_pmatWorldToSampleSpace;  // +0x08
    DXGI_FORMAT m_fmtTarget;                                                            // +0x10
    bool m_fTargetHasAlpha;                                                             // +0x14 (guess: name)
    ColorSpace m_targetColorSpace;                                                      // +0x18
    DisplayId m_displayId;                                                              // +0x1C
    int m_iCanFallback;                                                                 // +0x20 (guess: name) passed to DeriveFromBitmapAndContext
    BYTE m_reserved24[0x10];                                                            // +0x24 not read by the HW brushes
    MilRectF m_rcSamplingBoundsWorld;                                                   // +0x34 the primitive's bounds
    BYTE m_reserved44[4];                                                               // +0x44
    const D2DVector2 *m_pvecSuperSampleStep;                                            // +0x48 NULL: no super-sampling
};
static_assert(offsetof(CHwBrushContext, m_rcSamplingBoundsWorld) == 0x34, "CHwBrushContext layout");
static_assert(offsetof(CHwBrushContext, m_pvecSuperSampleStep) == 0x48, "CHwBrushContext layout");
