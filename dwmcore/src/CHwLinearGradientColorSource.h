#pragma once

// docs/CHwLinearGradientColorSource.md: a linear gradient as a 1-D texture (B8G8R8A8, CGradientTextureGenerator)
// sampled along the gradient: the texture-coordinate matrix maps sample (or world) space onto the texels.

#include "CBaseMatrix.h"
#include "CGradientTextureGenerator.h"
#include "CHwTexturedColorSource.h"
#include "CHwVidMemTextureManager.h"

class CMILBrushGradient;
struct CContextState;
class CGradientColorData;

class CHwLinearGradientColorSource : public CHwTexturedColorSource
{
public:
    static HRESULT Create(CD3DDeviceLevel1 *pDevice, CHwLinearGradientColorSource **ppSource);

    // Vtable 0x7FF4E175DB0.
    bool IsOpaque() const override;
    HRESULT Realize() override;
    HRESULT SendDeviceStates(DWORD dwStage, DWORD dwSampler) override;

    HRESULT SetBrushAndContext(CMILBrushGradient *pGradient, const CBaseMatrix *pmatWorldToSample,
                               const CContextState *pContextState);
    void InvalidateRealization();

    CHwLinearGradientColorSource(CD3DDeviceLevel1 *pDevice);    // use Create

protected:
    ~CHwLinearGradientColorSource() override;

private:
    HRESULT FillGradientTexture(const CGradientColorData &colorData, MilGradientWrapMode::Enum wrapMode,
                                MilColorInterpolationMode::Enum interpolationMode);

public:
    UINT m_uRealizationWidth;                   // +0x60 the texture width the gradient needs
    UINT m_uRealizedWidth;                      // +0x64 the texture width made
    CGradientSpanInfo m_spanInfo;               // +0x68
    CHwVidMemTextureManager m_vidMemManager;    // +0x78
    CMILBrushGradient *m_pGradient;             // +0xC0 not AddRef'd
    bool m_fRealizationIsStale;                 // +0xC8 the texture must be regenerated
    CBaseMatrix m_matWorldToTexture;            // +0xCC the sample-to-world transform times the gradient mapping
};
static_assert(offsetof(CHwLinearGradientColorSource, m_vidMemManager) == 0x78, "CHwLinearGradientColorSource layout");
static_assert(offsetof(CHwLinearGradientColorSource, m_pGradient) == 0xC0, "CHwLinearGradientColorSource layout");
static_assert(offsetof(CHwLinearGradientColorSource, m_matWorldToTexture) == 0xCC, "CHwLinearGradientColorSource layout");
static_assert(sizeof(CHwLinearGradientColorSource) == 0x110, "CHwLinearGradientColorSource layout");
