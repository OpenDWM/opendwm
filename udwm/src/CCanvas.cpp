#include "CCanvas.h"
#include "CResource.h"
#include "Globals.h"

// 0x7FF72FB0D34 CCanvas::CCanvas
CCanvas::CCanvas()
{
}

// 0x7FF72FBB0A0 CCanvas::~CCanvas
CCanvas::~CCanvas()
{
}

// 0x7FF72FB0CA8 CCanvas::Create
HRESULT CCanvas::Create(MIL_CHANNEL__ *const pChannel, CCanvas **ppCanvas)
{
    if (!ppCanvas)
    {
        MilTrace(E_INVALIDARG, 0x14);
        return E_INVALIDARG;
    }

    CCanvas *pCanvas = HeapNew<CCanvas>();
    if (!pCanvas)
    {
        MilTrace(E_OUTOFMEMORY, 0x14);
        return E_OUTOFMEMORY;
    }

    HRESULT hr = pCanvas->Initialize(pChannel);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x14);
        pCanvas->Release();
        return hr;
    }

    *ppCanvas = pCanvas;
    return hr;
}

// 0x7FF72FB09F8 CCanvas::Initialize
HRESULT CCanvas::Initialize(MIL_CHANNEL__ *const pChannel)
{
    HRESULT hr = CVisual::Initialize(pChannel);
    if (FAILED(hr))
        MilTrace(hr, 0x27);
    return hr;
}

// 0x7FF72FAFC08 CCanvas::UpdateLayout
HRESULT CCanvas::UpdateLayout()
{
    HRESULT hr = CVisual::UpdateLayout();
    if (FAILED(hr))
    {
        MilTrace(hr, 0x36);
        return hr;
    }

    for (UINT i = 0; i < m_children.GetCount(); ++i)
        m_children.GetAt(i)->SetDirtyFlags(VISUAL_DIRTY_LAYOUT);
    return hr;
}

// 0x7FF72FBE910 CCanvas::CloneVisualTree
// *ppClone is overwritten with a new canvas (the caller passes an empty slot).
HRESULT CCanvas::CloneVisualTree(CVisual **ppClone)
{
    CCanvas *pCanvas = nullptr;
    HRESULT hr = Create(m_pVisualRes->GetChannel(), &pCanvas);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x53);
    }
    else
    {
        *ppClone = pCanvas;
        pCanvas->AddRef();
        hr = CVisual::CloneVisualTree(ppClone);
        if (FAILED(hr))
            MilTrace(hr, 0x57);
    }

    ReleaseInterface(pCanvas);
    return hr;
}
