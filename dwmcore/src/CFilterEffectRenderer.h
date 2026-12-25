#pragma once

// docs/CFilterEffectRenderer.md: OpenDWM's filter effects drawn (docs/FilterEffects.md; not in the original). A visual's
// effect graph is evaluated as 10240 evaluates its D2D graph (CFilterEffect::GetD2DEffectNoRef 0x180011C44): each
// effect's inputs first, then the effect's passes (FilterEffectPass) into a new intermediate over the part of its
// output that is needed, in effect space (device pixels).

#include <dxgiformat.h>
#include "FilterEffectPass.h"
#include "TMilRect.h"

class CDrawingContext;
class CMilFilterEffectDuce;
struct IMILBitmapSource;
struct IRenderTargetInternal;

// An image in effect space: its bitmap's texel (0, 0) at ptOrigin, transparent outside rcBounds.
struct FilterEffectImage
{
    IMILBitmapSource *pBitmap;      // a reference; nullptr: transparent everywhere
    POINT ptOrigin;
    RECT rcBounds;
};

void ReleaseFilterEffectImage(FilterEffectImage *pImage);

// An image being drawn: its target, whose pixel (0, 0) is the corner of its bounds.
struct FilterEffectOutput
{
    IRenderTargetInternal *pTarget;     // a reference
    FilterEffectImage image;
};

// A pass over the whole of output, and its input slot: an image where it lies.
FilterEffectPass NewFilterEffectPass(FilterEffectShader::Enum shader, const FilterEffectImage &output);
void SetFilterEffectInput(FilterEffectPass *pPass, UINT slot, const FilterEffectImage &image, UINT flags = 0);

class CFilterEffectRenderer
{
public:
    // The intermediates are pContext's (CDrawingContext::CreateIntermediate, on its current target).
    explicit CFilterEffectRenderer(CDrawingContext *pContext);
    ~CFilterEffectRenderer();

    // The effect's output over rcNeeded, the visual's drawing being content. A graph that cannot be drawn fails (counted:
    // CMilFilterEffectDuce::GetUndrawableCount), and 10240 then draws nothing.
    HRESULT Render(const CMilFilterEffectDuce *pEffect, const FilterEffectImage &content, const RECT &rcNeeded,
                   FilterEffectImage *pOutput);

    // A cleared intermediate for rc.
    static HRESULT CreateOutput(CDrawingContext *pContext, const RECT &rc, FilterEffectOutput *pOutput,
                                DXGI_FORMAT format = DXGI_FORMAT_UNKNOWN);
    static HRESULT DrawBlur(CDrawingContext *pContext, float rDeviationX, float rDeviationY, bool fHard,
                            const float *prgShadowColor, const FilterEffectImage &input,
                            const FilterEffectOutput &output);

private:
    HRESULT Evaluate(const CMilFilterEffectDuce *pEffect, const RECT &rcNeeded, UINT depth, FilterEffectImage *pOutput);
    HRESULT GetInput(const CMilFilterEffectDuce *pEffect, UINT slot, const RECT &rcOutputNeeded, UINT depth,
                     FilterEffectImage *pInput);
    HRESULT DrawEffect(const CMilFilterEffectDuce *pEffect, const FilterEffectImage (&rgInputs)[2],
                       const FilterEffectOutput &output);
    HRESULT EnsureTable();

    CDrawingContext *m_pContext;
    FilterEffectImage m_content;    // no reference
    float (*m_pTable)[4];           // a pass's table (c_cFilterEffectTableEntries), made on first use
};
