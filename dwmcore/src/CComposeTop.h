#pragma once

// docs/CComposeTop.md: content drawn over everything else on the desktop target (a screen capture's image), with the area
// it has covered so far, which later frames must not lose.

#include "dwmcore.h"
#include "CMILMatrix.h"
#include "TMilRect.h"
#include "WPF.h"

class CDrawingContext;
class CMilGeometryDuce;
class CMilImageSource;
class CShape;
class CShapeBase;

class CComposeTop
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CComposeTop();
    virtual ~CComposeTop();     // Vtable: the deleting destructor.

    HRESULT FullRender(CDrawingContext *pContext);
    HRESULT Render(CDrawingContext *pContext, CMilRectF *prcOverdraw);
    HRESULT SubtractOverdraw(const MilRectF *prc);
    void NewContentRendered();
    void AddNewContent(CMilImageSource *pSource, CMilGeometryDuce *pGeometry, const CMILMatrix &matrix);

private:
    HRESULT AddClipToLifetime();
    HRESULT RenderWorker(CDrawingContext *pContext, CShapeBase *pShape, CMilRectF *prcBounds);

    bool m_fHasNewContent;      // +0x08
    bool m_fContentRendered;    // +0x09
    CMilImageSource *m_pSource; // +0x10 a reference
    CMilGeometryDuce *m_pGeometry;  // +0x18 a reference
    CMILMatrix m_matrix;        // +0x20
    CMILMatrix m_matInverse;    // +0x60
    CShape *m_pLifetimeClip;    // +0xA0
};
static_assert(sizeof(CComposeTop) == 168, "CComposeTop layout");
