#pragma once

// docs/CHwLinearGradientBrush.md: a pooled, cacheable linear-gradient brush: a CHwLinearGradientColorSource kept for
// the MIL gradient brush it was last set to (its texture is regenerated when the gradient's uniqueness changes).

#include "CHwCacheablePoolBrush.h"

class CHwLinearGradientColorSource;

class CHwLinearGradientBrush : public CHwCacheablePoolBrush
{
public:
    CHwLinearGradientBrush(IMILPoolManager *pManager, CD3DDeviceLevel1 *pDevice);
    ~CHwLinearGradientBrush() override;

    // IMILCacheableResource (vtable 0x7FF4E17E720)
    bool IsValid() override;
    HRESULT SetBrushAndContext(CMILBrush *pBrush, const CHwBrushContext &context) override;

    // IHwPrimaryColorSource (vtable 0x7FF4E1834D0)
    HRESULT SendOperations(CHwPipelineBuilder *pBuilder) override;

protected:
    HRESULT SetBrushAndContextInternal(CMILBrush *pBrush, const CHwBrushContext &context);

public:
    UINT m_uGradientUniqueness;                     // +0x68 the gradient's token the texture was made for
    CHwLinearGradientColorSource *m_pColorSource;   // +0x70
    void *m_pReserved78;                            // +0x78
};
static_assert(offsetof(CHwLinearGradientBrush, m_uGradientUniqueness) == 0x68, "CHwLinearGradientBrush layout");
static_assert(offsetof(CHwLinearGradientBrush, m_pColorSource) == 0x70, "CHwLinearGradientBrush layout");
static_assert(sizeof(CHwLinearGradientBrush) == 0x80, "CHwLinearGradientBrush layout");
