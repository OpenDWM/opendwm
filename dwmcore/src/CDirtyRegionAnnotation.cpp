// docs/CDirtyRegionAnnotation.md: a cluster list node.

#include "CDirtyRegionAnnotation.h"

// CMilVisual (layer 5) is reference counted through the IUnknown slots at the start of its vtable.
static IUnknown *AsUnknown(CMilVisual *pVisual)
{
    return reinterpret_cast<IUnknown *>(pVisual);
}

// 0x7FF4E0B7390 CDirtyRegionAnnotation::CDirtyRegionAnnotation
CDirtyRegionAnnotation::CDirtyRegionAnnotation(CMilVisual *pVisual, const CMilRectF *prc) : m_pVisual(pVisual)
{
    AsUnknown(pVisual)->AddRef();
    m_link.Blink = nullptr;
    m_link.Flink = nullptr;
    m_rc = *prc;
}

// 0x7FF4E0B7338 CDirtyRegionAnnotation::~CDirtyRegionAnnotation
CDirtyRegionAnnotation::~CDirtyRegionAnnotation()
{
    AsUnknown(m_pVisual)->Release();
}
