#pragma once

// docs/LayerEffects.md: OpenDWM's drop shadows (19041's CDropShadow): a brush's alpha, blurred, in one colour. The state
// is a node (CMilNode.h). Not in the original.

#include "dwmcore.h"
#include "TMilRect.h"

class CDrawingContext;
class CMilCompositionBrushDuce;
class CMilGeometryDuce;
class CMilNode;

namespace DropShadow
{
// Where the shadow of rcCaster shows, in the visual's space.
CMilRectF GetBounds(const CMilNode &shadow, const CMilRectF &rcCaster);
// The shadow of a visual of the size: of its mask, else of the visual's rectangle, or with the policy that says so of
// pContent, the visual's own brush.
HRESULT Draw(CDrawingContext *pContext, const CMilNode &shadow, float width, float height,
             const CMilCompositionBrushDuce *pContent, float rOpacity);
// A visual of the size, or its mask, blurred and in one colour, under the context's transform: what of it is in rcCaster
// and, unless it is nullptr, in pClip.
HRESULT DrawShape(CDrawingContext *pContext, float width, float height, const CMilRectF &rcCaster, CMilGeometryDuce *pClip,
                  const CMilCompositionBrushDuce *pMask, float rBlur, const D3DCOLORVALUE &color, float rOpacity);
}
