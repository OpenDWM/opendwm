// docs/CMilVisualSurfaceDuce.md (OpenDWM)

#include "CMilVisualSurfaceDuce.h"
#include "CMilCachedVisualImageDuce.h"
#include "CMilVisual.h"
#include "Instrumentation.h"
#include "WPF.h"

#include <math.h>

namespace
{
const float c_rMaxSide = 8192.0f;           // a texture's, in D3D 10
}

CMilVisualSurfaceDuce::CMilVisualSurfaceDuce(CComposition *pComposition)
    : CMilNodeDuce(MilNodeSchema::Find(TYPE_VISUALSURFACE)), m_pComposition(pComposition), m_pImage(nullptr),
      m_fRendering(false)
{
}

CMilVisualSurfaceDuce::~CMilVisualSurfaceDuce()
{
    if (m_pImage)
        m_pImage->Release();
}

// 19041's CVisualSurface::GetCVIForRealizationSize (0x1801F2298) and CCachedVisualImage::UpdateFromVisualSurface
// (0x1801AB930). An image larger than a texture may be is scaled down, its shape kept. Frozen (ProcessFreeze
// 0x1801F253C: only with a realization size) it keeps the image it has; a new source visual ends that.
HRESULT CMilVisualSurfaceDuce::GetBitmap(float rScaleX, float rScaleY, IMILBitmapSource **ppBitmap)
{
    namespace Slots = MilNodeSlots::VisualSurface;
    *ppBitmap = nullptr;
    HRESULT hr = S_OK;
    CMilVisual *pVisual = static_cast<CMilVisual *>(m_node.Reference(Slots::SourceVisual));
    const float *pOffset = m_node.Floats(Slots::SourceOffset), *pSize = GetSize();
    const float *pRealization = m_node.Floats(Slots::RealizationSize);
    if (!pVisual || m_fRendering || !(pSize[0] > 0.0f) || !(pSize[1] > 0.0f))
        return S_OK;

    if (!m_pImage)
    {
        CMilCachedVisualImageDuce *pImage = HeapNewClear<CMilCachedVisualImageDuce>(m_pComposition);
        if (!pImage)
            return TraceHR(E_OUTOFMEMORY, 44730);
        pImage->AddRef();
        hr = pImage->Initialize();
        if (FAILED(hr))
        {
            pImage->Release();
            return TraceHR(hr, 44731);
        }
        pImage->m_format = DXGI_FORMAT_B8G8R8A8_UNORM;
        pImage->m_fPremultiplied = TRUE;
        pImage->m_fContentsOnly = true;     // the source visual is the root of its tree (measured: vsurf.source.*)
        m_pImage = pImage;
    }

    const bool fRealization = pRealization[0] > 0.0f && pRealization[1] > 0.0f;
    const bool fNewVisual = m_pImage->m_pVisual != pVisual;
    if (fNewVisual)
    {
        IFC(m_pImage->SetRootVisual(pVisual), 44732);
        m_pImage->m_fDirty = true;
    }
    if (!m_pImage->m_fFrozen || fNewVisual || !m_node.UInt(Slots::Frozen))
    {
        float cx = fRealization ? pRealization[0] : pSize[0] * rScaleX;
        float cy = fRealization ? pRealization[1] : pSize[1] * rScaleY;
        const float rOver = (cx > cy ? cx : cy) / c_rMaxSide;
        if (rOver > 1.0f)
        {
            cx /= rOver;
            cy /= rOver;
        }
        const MilPointAndSizeD viewBox = {pOffset[0], pOffset[1], pSize[0], pSize[1]};
        const MilSizeD size = {cx > 1.0f ? ceil(cx - 0.001) : 1.0, cy > 1.0f ? ceil(cy - 0.001) : 1.0};
        const MilStretch::Enum stretch =
            fRealization ? static_cast<MilStretch::Enum>(m_node.UInt(Slots::StretchMode)) : MilStretch::Fill;
        if (m_pImage->m_fFrozen || memcmp(&m_pImage->m_viewBox, &viewBox, sizeof(viewBox)) != 0 ||
            m_pImage->m_stretch != stretch)
            m_pImage->m_fDirty = true;
        m_pImage->m_viewBox = viewBox;
        m_pImage->m_renderSize = size;      // another size makes another image
        m_pImage->m_stretch = stretch;
        m_pImage->m_fFrozen = fRealization && !fNewVisual && m_node.UInt(Slots::Frozen) != 0;
    }

    m_fRendering = true;
    hr = m_pImage->GetBitmapSource(ppBitmap);
    m_fRendering = false;
    if (FAILED(hr))
        TraceHR(hr, 44733);
Cleanup:
    return hr;
}
