#pragma once

// docs/LayerEffects.md: OpenDWM's effects of a layer visual (19041's CLayerVisual, CTreeEffectLayer): what it and its
// children draw, as one image, cut to its size, put through its effect brush, with its shadow behind it. Drawn on the
// layer that CDrawingContext::PushEffects makes, as a visual's filter effect is. Not in the original.

#include "CFilterEffectRenderer.h"

class CContentImage;
class CDrawingContext;
class CMilVisual;

namespace LayerEffects
{
bool Has(const CMilVisual &visual);
// A change anywhere under the visual can show anywhere in it.
bool SpreadsPixels(const CMilVisual &visual);
// What shows of the visual, in its space; its content's bounds are m_rcFilterInput.
CMilRectF GetBounds(const CMilVisual &visual);
// The target's pixels the layer must hold for rcShown to be drawn, under the context's transform.
RECT GetLayerRect(CDrawingContext *pContext, const CMilVisual &visual, const RECT &rcShown);
// content, the layer, becomes what shows of the visual in rcShown. The output is created.
HRESULT Draw(CDrawingContext *pContext, const CMilVisual &visual, const FilterEffectImage &content, const RECT &rcShown,
             CContentImage *pOutput);
}
