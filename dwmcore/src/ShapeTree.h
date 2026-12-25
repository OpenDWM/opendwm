#pragma once

// docs/ShapeTree.md: OpenDWM's drawing of a shape visual (19041's CShapeVisual, CShapeTree, CSpriteVectorShape,
// CContainerVectorShape): its tree of vector shapes, each a geometry filled and stroked with a colour or a gradient, in
// its view box. The state is nodes (CMilNode.h). Not in the original.

#include "dwmcore.h"

class CDrawingContext;
class CMilNode;
class CMILMatrix;

namespace ShapeTree
{
// A view box's space to a visual of the size (19041's CViewBox); without one, or an empty one, the identity.
void GetViewBoxMatrix(const CMilNode *pViewBox, float width, float height, CMILMatrix *pMatrix);
// A shape visual's shapes, cut to its size.
HRESULT Draw(CDrawingContext *pContext, const CMilNode &visual, float width, float height);
}
